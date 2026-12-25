import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import live_frames as live


class LiveFramesTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.d = Path(tmp.name)
        self.win = self.d / "win"
        self.win.mkdir()
        for i, start in enumerate((1, 401)):
            rows = [f"0 {t} 0" for t in range(start, start+501, 10)]
            (self.win / f"{i}.sf").write_text("\n".join(["8333333", *rows, "1 9223372036854775807 0"]))
        (self.win / "list").write_text("game#1\ngame#1\n")
        windows = [[mode, [a, a+1000, 10, 20], [a+90, a+1090, 10, 20]]
                   for mode, a in zip(live.ORDER, range(10, 810, 100))]
        (self.d / "windows.json").write_text(json.dumps(windows))
        with (self.d / "perf.bin").open("wb") as f:
            for t in range(1000, 1900, 10):
                row = [t, t+10] + [0]*512
                row[6], row[34], row[35], row[51] = 100, 50, 10, 2
                f.write(live.RECORD.pack(*row))
        (self.d / "perf.log").write_text("90 samples, 0 lost")

    def test_actual_present_deduplication_and_raw_clock_offset(self):
        result = live.summarize(self.d)
        self.assertEqual(result["slot"], 6)
        self.assertEqual(len(live.presents(self.win)), 91)
        self.assertEqual([r["intervals"] for r in result["runs"]], [8]*8)
        self.assertEqual(result["medians"][0]["gpu_per_frame"], 100)
        self.assertEqual(result["medians"][1]["compute_per_frame"], 50)

    def test_switched_layer(self):
        (self.win / "list").write_text("game#1\ngame#2\n")
        with self.assertRaisesRegex(ValueError, "layer"):
            live.summarize(self.d)

    def test_refresh_rounding_and_mixed_rates(self):
        path = self.win / "0.sf"
        path.write_text(path.read_text().replace("8333333", "16666667"))
        default = live.summarize(self.d)
        self.assertNotIn("refresh", default)
        result = live.summarize(self.d, target_fps=60)
        check = result.pop("refresh")
        self.assertEqual(result, default)
        self.assertEqual(check["period_ns_counts"], {"16666667": 1, "8333333": 1})
        self.assertEqual(check["below_target"], [])
        self.assertEqual(live.summarize(self.d, target_fps=60.01)["refresh"]["below_target"],
                         ["0.sf"])

    def test_cli_reports_slow_dump_without_dropping_counters(self):
        path = self.win / "1.sf"
        path.write_text(path.read_text().replace("8333333", "20000000"))
        cmd = [sys.executable, "-B", live.__file__, "read", self.d, "--fixed-view", "--target-fps"]
        slow = subprocess.run([*cmd, "60"], capture_output=True, text=True)
        self.assertEqual(slow.returncode, 1)
        self.assertIn("1.sf", slow.stderr)
        result = json.loads(slow.stdout)
        self.assertEqual(result["refresh"]["below_target"], ["1.sf"])
        self.assertEqual(result["refresh"]["min_hz"], 50)
        self.assertEqual(result["medians"][0]["gpu_per_frame"], 100)
        ok = subprocess.run([*cmd, "50"], capture_output=True, text=True, check=True)
        self.assertEqual(json.loads(ok.stdout)["refresh"]["below_target"], [])

    def test_invalid_refresh_inputs(self):
        for target in (0, -1, float("inf"), float("nan")):
            with self.subTest(target=target), self.assertRaisesRegex(ValueError, "target FPS"):
                live.summarize(self.d, target_fps=target)
        path = self.win / "0.sf"
        original = path.read_text()
        for header in ("", "0", "-1", "not-a-period", "1 2 3"):
            path.write_text(original.replace("8333333", header))
            with self.subTest(header=header), self.assertRaisesRegex(ValueError, "period.*0.sf"):
                live.summarize(self.d, target_fps=60)

    def test_fixed_view_rejects_inconsistent_work_per_present(self):
        self.assertEqual(live.summarize(self.d, fixed_view=True)["medians"][0]["compute_jobs_per_present"], 10)
        perf = self.d / "perf.bin"
        rows = [list(r) for r in live.RECORD.iter_unpack(perf.read_bytes())]
        for row in rows[:10]:
            row[35] = 2
        perf.write_bytes(b"".join(live.RECORD.pack(*r) for r in rows))
        self.assertEqual(live.summarize(self.d)["runs"][0]["compute_jobs_per_present"], 2)
        with self.assertRaisesRegex(ValueError, "compute_jobs_per_present"):
            live.summarize(self.d, fixed_view=True)

    def test_missing_history(self):
        (self.win / "1.sf").write_text("8333333\n1 800 0\n")
        with self.assertRaisesRegex(ValueError, "non-overlapping"):
            live.summarize(self.d)

    def test_counter_loss(self):
        (self.d / "perf.log").write_text("90 samples, 1 lost")
        with self.assertRaisesRegex(ValueError, "lost"):
            live.summarize(self.d)

    def test_idvs_counters_per_present(self):
        path = self.d / "perf.bin"
        rows = [list(row) for row in live.RECORD.iter_unpack(path.read_bytes())]
        for row in rows:
            row[151], row[166], row[194], row[201], row[492] = 50, 2, 12, 70, 31
        path.write_bytes(b"".join(live.RECORD.pack(*row) for row in rows))
        m = live.summarize(self.d)["medians"][0]
        self.assertEqual(m["position_warps_per_frame"], 50)
        self.assertEqual(m["varying_warps_per_frame"], 2)
        self.assertEqual(m["position_wait_per_frame"], 12)
        self.assertEqual(m["visible_dvs_per_frame"], 70)
        self.assertEqual(m["dvs_warps_per_frame"], 31)

    def test_live_slot_isolated_and_restored(self):
        for index in (7, 8):
            with self.subTest(index=index):
                self.check_live_slot(index)

    def check_live_slot(self, index):
        slot = self.d / "live"
        original = b"\xff"*256
        slot.write_bytes(original)
        out = self.d / f"sample{index}"
        out.mkdir()
        seen = []
        def read_slots():
            seen.append(live.struct.unpack_from("<iii", slot.read_bytes(), 4 * (index - 1)))
        with patch.object(live, "check_mapping"), patch.object(live, "mark", side_effect=read_slots), \
                patch.object(live.time, "sleep"), patch.object(live.subprocess, "Popen") as proc:
            proc.return_value.poll.return_value = None
            proc.return_value.wait.return_value = 0
            live.sample(out, slot, 1, "counter_timeline", index)
        self.assertEqual(seen, [(-1, m, -1) for m in live.ORDER for _ in range(2)])
        self.assertEqual(slot.read_bytes(), original)
        self.assertEqual(json.loads((out / "slot.json").read_text()), index)

    def test_sampler_failure_restores_slot(self):
        data = b"\xff"*256
        slot = self.d / "live"
        slot.write_bytes(data)
        out = self.d / "failed"
        out.mkdir()
        with patch.object(live, "check_mapping"), patch.object(live, "mark"), \
                patch.object(live.time, "sleep"), patch.object(live.subprocess, "Popen"):
            with self.assertRaisesRegex(RuntimeError, "stopped"):
                live.sample(out, slot, 1, "counter_timeline")
        self.assertEqual(slot.read_bytes(), data)
        self.assertFalse((out / "windows.json").exists())
