import io
import unittest

from fsrun_summary import RECORD, summarize


def sample(t, active):
    data = [t, t + 10] + [0] * 512
    data[34] = active
    return RECORD.pack(*data)


def log(label, start, end, digest="abc", us=10):
    return (f"{label} FSRUN_WINDOW start_ns={start} end_ns={end}\n"
            f"FSRUN_RESULT rt=0 frames=2 passes=3 frame_us={us} hash={digest}\n")


class FsrunSummaryTest(unittest.TestCase):
    def test_warmup_midpoints_and_per_dispatch_median(self):
        lines = (log("warm 0", 0, 5) + log("blur 0", 15, 35) +
                 log("blur 0", 36, 53, us=14) + log("gi 0", 53, 60, "def"))
        stream = io.BytesIO(b"".join(sample(t, t * 6) for t in range(10, 60, 10)))
        result = summarize(lines.splitlines(), stream, skip=1)
        blur, gi = result["medians"]
        self.assertEqual(result["samples"], 5)
        self.assertEqual(blur["runs"], 2)
        self.assertEqual(blur["submit_us"], 12)
        self.assertEqual(blur["per_dispatch"]["ITER_COMP_ACTIVE"], 30)
        self.assertEqual(gi["hash"], "def")
        self.assertEqual(gi["per_dispatch"]["ITER_COMP_ACTIVE"], 50)

    def test_incomplete_counters(self):
        for data in [b"", sample(0, 1), sample(10, 1), sample(0, 1) + sample(20, 1),
                     sample(0, 1) + sample(10, 1) + b"x"]:
            with self.subTest(size=len(data)), self.assertRaises(ValueError):
                summarize(log("0", 0, 20).splitlines(), io.BytesIO(data))

    def test_interleaved_pairs_with_reversal_and_short_tail(self):
        lines = (log("a 0", 0, 10) + log("b 0", 10, 20) +
                 log("a 1", 20, 30, us=15) + log("b 2", 30, 40, us=8) +
                 log("a 1", 40, 50, us=6) + log("b 2", 50, 60, us=90) +
                 log("a 0", 60, 70) + log("b 0", 70, 90)).splitlines()
        data = b"".join(sample(t, 6) for t in range(0, 80, 10))
        with self.assertRaisesRegex(ValueError, "ended too early"):
            summarize(lines, io.BytesIO(data))
        result = summarize(lines, io.BytesIO(data), paired_baseline="0")
        a, b = result["pairs"]
        self.assertEqual(a["delta_us"], [5, -4])
        self.assertEqual(a["median_delta_us"], 0.5)
        self.assertEqual(b["variant"], "2")
        self.assertEqual(b["delta_us"], [-2])
        self.assertEqual(b["dropped_pairs"], 1)
        self.assertEqual([r["runs"] for r in result["medians"]], [2, 2, 1, 1])
        self.assertEqual(result["medians"][-1]["submit_us"], 8)

    def test_pairing_rejects_invalid_or_unusable_runs(self):
        a, b = log("0", 0, 10), log("1", 10, 20)
        data = sample(0, 1) + sample(10, 1)
        for text in [a, a + b.replace("frames=2 passes=3", "frames=3 passes=2"),
                     a + b + log("0", 20, 30) + log("2", 30, 40),
                     a + b + log("1", 20, 30) + log("1", 30, 40),
                     a + b + log("0", 20, 30) + log("1", 30, 40, "bad"),
                     a + log("1", 10, 30), log("0", 1, 2) + b]:
            with self.subTest(text=text), self.assertRaises(ValueError):
                summarize(text.splitlines(), io.BytesIO(data), paired_baseline="0")
        with self.assertRaisesRegex(ValueError, "Discontinuous"):
            summarize((a + b).splitlines(), io.BytesIO(sample(0, 1) + sample(20, 1)),
                      paired_baseline="0")

    def test_invalid_log_or_empty_window(self):
        run = log("0", 0, 10)
        for text in [run + log("1", 10, 20, "def"), run + log("1", 9, 18),
                     run.splitlines()[0], run.splitlines()[1], log("0", 1, 2)]:
            with self.subTest(log=text), self.assertRaises(ValueError):
                summarize(text.splitlines(), io.BytesIO(sample(0, 1) + sample(10, 1)))
