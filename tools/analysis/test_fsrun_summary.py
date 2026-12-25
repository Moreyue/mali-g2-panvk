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

    def test_invalid_log_or_empty_window(self):
        run = log("0", 0, 10)
        for text in [run + log("1", 10, 20, "def"), run + log("1", 9, 18),
                     run.splitlines()[0], run.splitlines()[1], log("0", 1, 2)]:
            with self.subTest(log=text), self.assertRaises(ValueError):
                summarize(text.splitlines(), io.BytesIO(sample(0, 1) + sample(10, 1)))
