import unittest

from measure import parse, summarize


def probe(api, *, abi="linux-arm64", digest="12345678", gpu=6000):
    return (f"bench api={api} abi={abi} mode=chain groups=2 dispatches=8 samples=2 warmup=3\n"
            "adapter=1234567890abcdef1234567890abcdef\n"
            f"verified words=128 hash={digest}\nprocess_ns=8000\n"
            f"ns 0 1000 2000 7000 {gpu}\nns 1 2000 1000 9000 {gpu}\n")


class MeasureTests(unittest.TestCase):
    def test_wide_barrier_control(self):
        vk = parse(probe("vulkan"))
        wide = parse(probe("vulkan-uav", gpu=9000))
        dx = parse(probe("d3d12", gpu=8000))
        result = summarize([vk, wide, dx, dx, wide, vk])
        self.assertEqual(result["uav_minus_vk_median_us"]["gpu"], 3)
        self.assertEqual(result["dx_minus_uav_median_us"]["gpu"], -1)

    def test_paired_time_and_unavailable_clock(self):
        vk = parse(probe("vulkan", gpu=0))
        dx = parse(probe("d3d12"))
        result = summarize([vk, dx, dx, vk])
        self.assertEqual(result["d3d12"]["batch"], [11.0, 12.0])
        self.assertEqual(result["d3d12"]["process_mean"], 4.0)
        self.assertEqual(result["d3d12"]["gpu"], [6.0, 6.0])
        self.assertIsNone(result["dx_minus_vk_median_us"]["gpu"])

    def test_reject_incomparable_runs(self):
        vk = parse(probe("vulkan"))
        dx = parse(probe("d3d12"))
        for other in (vk, parse(probe("d3d12", abi="wine")),
                      parse(probe("d3d12").replace("adapter=1", "adapter=2")),
                      parse(probe("d3d12", digest="87654321"))):
            with self.assertRaises(ValueError):
                summarize([vk, dx, other, vk])

    def test_reject_partial_output(self):
        log = probe("d3d12")
        for bad in (log.split("ns 1")[0], log.replace("ns 1 ", "ns 0 "),
                    log.replace("words=128", "words=16"), log.replace("verified", "failed")):
            with self.assertRaises(ValueError):
                parse(bad)


if __name__ == "__main__":
    unittest.main()
