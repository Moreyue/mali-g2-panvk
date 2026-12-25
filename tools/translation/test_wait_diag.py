import contextlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import wait_diag


STDOUT = (
    "bench api=d3d12 abi=wine mode=split groups=1 dispatches=128 samples=2 warmup=3\n"
    "adapter=1234567890abcdef\nverified words=8192 hash=12345678\n"
    "process_ns=10000000 caller_ns=0\n"
    "ns 0 1000 2000 7000 6000\nns 1 1500 3000 9000 8000\n")
LOG = (
    "vkd3d-proton: unrelated logging\n"
    "dx_wait_diag v=1 mode=split groups=1 dispatches=128 samples=2 warmup=3 shared=0 "
    "fast_iterations=4096 fast_warmup=16\n"
    "dx_wait_diag sample=0 execute_enqueue_ns=1250 signal_enqueue_ns=750 null_wait_ns=7000\n"
    "dx_wait_diag sample=1 execute_enqueue_ns=1800 signal_enqueue_ns=1200 null_wait_ns=9000\n"
    "dx_wait_diag fast_iterations=4096 fast_elapsed_ns=409600\n")


class WaitDiagnosticTests(unittest.TestCase):
    def test_parse_and_summary(self):
        run = wait_diag.parse(LOG.replace("\n", "\r\n"), STDOUT)
        self.assertEqual(run["rows"], [(1250, 750, 7000), (1800, 1200, 9000)])
        result = wait_diag.summarize(run)
        self.assertEqual(result["execute_enqueue"], dict(median_us=1.525, p95_us=1.8, mean_us=1.525))
        self.assertEqual(result["null_wait"]["median_us"], 8.0)
        self.assertEqual(result["completed_null_mean_us"], 0.1)
        self.assertEqual(result["fast_warmup"], 16)

    def test_reject_missing_partial_or_duplicate(self):
        for log in ("", LOG.rsplit("dx_wait_diag fast_", 1)[0], LOG + LOG,
                    LOG.replace("sample=1", "sample=2"),
                    LOG.replace("v=1", "v=2"),
                    LOG.replace("fast_elapsed_ns=409600", "fast_elapsed_ns=0"),
                    LOG.replace("fast_iterations=4096 fast_elapsed", "fast_iterations=1 fast_elapsed")):
            with self.subTest(log=log), self.assertRaises(ValueError):
                wait_diag.parse(log, STDOUT)

    def test_reject_workload_and_timing_mismatch(self):
        for change in ("groups=2", "samples=3", "shared=1", "mode=chain"):
            old = change.split("=")[0] + "="
            import re
            log = re.sub(old + r"\w+", change, LOG, count=1)
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, "workload"):
                wait_diag.parse(log, STDOUT)
        for old, new in (("execute_enqueue_ns=1250", "execute_enqueue_ns=1251"),
                         ("null_wait_ns=7000", "null_wait_ns=7001")):
            with self.assertRaisesRegex(ValueError, "timing"):
                wait_diag.parse(LOG.replace(old, new), STDOUT)
        with self.assertRaisesRegex(ValueError, "D3D12"):
            wait_diag.parse(LOG, STDOUT.replace("api=d3d12", "api=vulkan"))

    def test_directory_replay_and_missing_diagnostic(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "split-1-0-vk.txt").write_text(STDOUT.replace("api=d3d12", "api=vulkan"))
            (root / "split-1-0-vk.log").write_text("normal Vulkan log\n")
            for i in (1, 2):
                (root / f"split-1-{i}-dx.txt").write_text(STDOUT)
                (root / f"split-1-{i}-dx.log").write_text(LOG)
            def invoke():
                with patch("sys.argv", ["wait_diag.py", str(root)]), contextlib.redirect_stdout(io.StringIO()) as out:
                    wait_diag.main()
                    return json.loads(out.getvalue())
            result = invoke()
            self.assertEqual(len(result["runs"]), 2)
            self.assertEqual(result["runs"][0]["log"], (root / "split-1-1-dx.log").as_posix())
            self.assertEqual(result["runs"][0]["completed_null_mean_us"], 0.1)
            for suffix, contents in [("txt", STDOUT), ("log", LOG)]:
                path = root / f"split-1-2-dx.{suffix}"
                path.unlink()
                with self.assertRaisesRegex(ValueError, "incomplete D3D12 probe pair"):
                    invoke()
                path.write_text(contents)
            (root / "split-1-2-dx.log").write_text("no diagnostic\n")
            with self.assertRaisesRegex(ValueError, "split-1-2-dx.log"):
                invoke()


if __name__ == "__main__":
    unittest.main()
