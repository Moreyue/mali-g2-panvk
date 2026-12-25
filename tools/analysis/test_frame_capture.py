"""Offline checks for the compact compute summary. Run with python -m unittest discover."""
import struct
import unittest

from frame_capture import analyze, summarize


def event(stamp, message):
    return f"PANVK_G2_V1 pid=7 tid=9 t={stamp} {message}\n"


def record(idx, start, end, grid="16x4x1", flags="sd"):
    return f" pprofcs {idx} abcdef01 512 8x8x1 {grid} {flags} {start} {end}\n"


class ComputeSummaryTests(unittest.TestCase):
    def fragments(self, suffixes, extra=""):
        log = event(0, "pprof begin freq=1000000000") + event(1, "frame_boundary 1")
        for slot, suffix in enumerate(suffixes, 2):
            log += event(1, f"draw slot={slot} vs=01234567 bytes=128 {suffix}")
            log += event(1, f"pprofjob slot={slot} why=0 passes=1 draws=1")
            log += f" pprof {32768+slot} 32x16 t256 rt1 d1 p1 1000000 2100000 0 0\n"
        log += event(1, "dispatch_id 1 precomp=0") + record(1, 1, 900000)
        log += event(2, "frame_boundary 2") + extra
        counters = bytearray()
        for i in range(24):
            data = [100000*i, 100000*(i+1)] + [0]*512
            data[34], data[50] = int(i < 9), int(10 <= i < 21)
            data[412], data[498] = 500, 35
            counters.extend(struct.pack("<514Q", *data))
        profile = {}
        frames = analyze(log, counters=counters, profile=profile)
        return frames[0], profile

    def test_overlapping_fragment_jobs_share_samples(self):
        tag = "fs=deadbeef fbytes=128 fregs=32 ftls=0 finstrs=12 ftex=3"
        frame, profile = self.fragments([tag, tag])
        self.assertEqual(frame["fragment_draws"][2][0]["texture"], 3)
        group, = profile["fragment_groups"]
        self.assertEqual([job["position"] for job in group["jobs"]], [1, 2])
        self.assertEqual(group["jobs"][0]["shaders"], ("deadbeef",))
        self.assertEqual((group["samples"], group["tex_per_kcycle"]), (9, 70))

    def test_legacy_and_incomplete_fragment_identities(self):
        frame, profile = self.fragments([""])
        self.assertNotIn("fragment_draws", frame)
        self.assertIsNone(profile["fragment_groups"][0]["jobs"][0]["shaders"])
        _, profile = self.fragments(["fs=truncated"])
        self.assertNotIn("fragment_groups", profile)

    def test_fragment_samples_exclude_other_stages_and_partial_overlaps(self):
        for extra in (record(9, 1300000, 1400000),
                      " pprof 7 32x16 t256 rt1 d1 p1 0 0 1300000 1400000\n",
                      " pprof 7 32x16 t256 rt1 d1 p1 1300000 1400000 0 0\n"):
            _, profile = self.fragments([""], extra)
            self.assertFalse(profile.get("fragment_groups"))

    def test_stalls_count_each_sample_once_even_across_stages(self):
        def row(t, active, tex, lsc):
            data = [t, t+1] + [0]*512
            for idx in active:
                data[idx] = 1
            data[498], data[502] = tex, lsc
            return struct.pack("<514Q", *data)
        counters = (row(0, [34], 7, 9) + row(1, [34, 134], 4, 6) +
                    row(2, [], 3, 0) + row(3, [34], 5, 4))
        log = event(0, "frame_boundary 1") + event(1, "frame_boundary 2")
        result = summarize(analyze(log), counters)
        groups = result["stalls_by_sample_activity"]
        self.assertEqual(groups["compute"], {"samples": 2, "tex": 12, "lsc": 13})
        self.assertEqual(groups["compute+tiler"]["tex"], 4)
        self.assertEqual(groups["none"]["tex"], 3)
        self.assertEqual(sum(g["tex"] for g in groups.values()), result["counter_totals"]["EXEC_MSG_STALLED_TEX"])

    def summary(self, log):
        return summarize(analyze(log), struct.pack("<514Q", 0, 1, *([0]*512)))

    def test_only_complete_present_intervals_and_complete_timings(self):
        log = event(0, "pprofcs begin freq=1000")
        log += event(0, "dispatch_id 99 precomp=0")
        log += event(1, "frame_boundary 1")
        log += event(1, "dispatch_id 1 precomp=0")
        log += event(1, "dispatch_id 2 precomp=0")
        log += event(2, "frame_boundary 2")
        log += event(2, "dispatch_id 3 precomp=0")  # Missing, excluded from tails.
        log += event(3, "frame_boundary 3")  # No shader dispatch, contributes zero.
        log += event(4, "frame_boundary 4")
        log += event(4, "dispatch_id 4 precomp=0")
        log += event(5, "frame_boundary 5")
        log += event(5, "dispatch_id 98 precomp=0")  # Incomplete final interval.
        log += record(99, 1, 900) + record(98, 1, 999)
        log += record(1, 10, 12) + record(2, 11, 13) + record(4, 30, 31, "8x2x1", "si")
        summary = self.summary(log)
        self.assertEqual(summary["intervals"], 4)
        self.assertEqual(summary["missing_gpu"], 1)
        details = summary["top_compute_details"]["abcdef01"]
        self.assertEqual((details["timed_intervals"], details["excluded_intervals"]), (3, 1))
        self.assertEqual((details["median_ms"], details["p95_ms"], details["max_ms"]), (1, 3, 3))
        self.assertEqual(details["shapes"][0]["dispatches"], 2)
        self.assertEqual(details["shapes"][0]["local"], (8, 8, 1))
        self.assertFalse(details["shapes"][0]["indirect"])
        self.assertTrue(details["shapes"][1]["indirect"])

    def test_shape_limit_and_precompiled_flags(self):
        log = event(0, "pprofcs begin freq=1000") + event(1, "frame_boundary 1")
        for i in range(1, 6):
            log += event(1, f"dispatch_id {i} precomp=1") + record(i, 10*i, 10*i+1, f"{i}x1x1", "pi")
        log += event(2, "frame_boundary 2")
        shapes = self.summary(log)["top_compute_details"]["abcdef01"]["shapes"]
        self.assertEqual(len(shapes), 3)
        self.assertTrue(all(s["precompiled"] and s["indirect"] for s in shapes))
        detail = self.summary(log)["top_compute_details"]["abcdef01"]
        self.assertEqual((detail["matched_dispatches"], detail["shape_variants"]), (5, 5))

    def test_unknown_clock_keeps_existing_behavior(self):
        log = event(1, "frame_boundary 1") + event(1, "dispatch_id 1 precomp=0")
        log += event(2, "frame_boundary 2") + record(1, 10, 20)
        self.assertEqual(self.summary(log)["top_compute_details"], {})

    def test_wls_waits_only_in_complete_intervals(self):
        start = event(1, "frame_boundary 1")
        end = event(2, "frame_boundary 2")
        self.assertNotIn("wls_waits", self.summary(start + end))
        log = event(0, "wls_wait bytes=999999999") + start
        log += event(1, "wls_wait bytes=113246208") * 2 + end
        log += event(3, "frame_boundary 3") + event(3, "wls_wait bytes=226492416")
        log += event(4, "frame_boundary 4") + event(4, "wls_wait bytes=999999999")
        self.assertEqual(self.summary(log)["wls_waits"], {
            "intervals": 2, "count": 3, "max_per_interval": 2, "max_active_bytes": 226492416})
        with self.assertRaisesRegex(ValueError, "Malformed WLS"):
            self.summary(start + event(1, "wls_wait bytes=") + end)


if __name__ == "__main__":
    unittest.main()
