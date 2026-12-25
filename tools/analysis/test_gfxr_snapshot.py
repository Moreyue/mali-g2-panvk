import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from gfxr_snapshot import extract


def block(kind, payload):
    return struct.pack("<QI", len(payload), kind) + payload


HEADER = struct.pack("<4sIIIII", b"GFXR", 0, 1, 1, 1, 1)
START = block(2, struct.pack("<IQ", 1, 42))
END = block(2, struct.pack("<IQ", 2, 42))
BUFFER = struct.pack("<IQQQQ", 0x10007, 3, 2, 11, 4)
IMAGE = struct.pack("<IQQQQIIIQQ", 0x10008, 3, 2, 12, 5, 1, 5, 2, 4, 1)


class SnapshotTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.trace = Path(temp.name) / "trace"
        self.out = Path(temp.name) / "out"

    def test_first_snapshot_and_only_mip_zero(self):
        before = block(3, BUFFER + b"skip")
        data = block(3, IMAGE + b"12345") + block(3, BUFFER + b"data")
        self.trace.write_bytes(HEADER + before + START + data + END + START + before + END)
        report = extract(self.trace, self.out, [11], [12])
        self.assertEqual(report["frame"], 42)
        self.assertEqual(report["resources"]["buffer-11.bin"]["device"], 2)
        self.assertEqual((self.out / "buffer-11.bin").read_bytes(), b"data")
        self.assertEqual((self.out / "image-12.bin").read_bytes(), b"1234")
        with self.assertRaises(FileExistsError):
            extract(self.trace, self.out, [11], [])

    def test_selected_compressed_payload(self):
        payload = block(0x80000003, BUFFER + b"encoded")
        self.trace.write_bytes(HEADER + START + payload + END)
        with patch("gfxr_snapshot.decode", return_value=b"test") as decode:
            extract(self.trace, self.out, [11], [])
        decode.assert_called_once_with(b"encoded", 4, 1)

    def test_reject_invalid_state(self):
        good = block(3, BUFFER + b"data")
        for tail in (good, good + END[:-1], good + good + END, END,
                     good + block(2, struct.pack("<IQ", 2, 43))):
            self.trace.write_bytes(HEADER + START + tail)
            with self.subTest(tail=tail), self.assertRaises(ValueError):
                extract(self.trace, self.out, [11], [])
            self.assertFalse(self.out.exists())

    def test_reject_invalid_image(self):
        for data in (IMAGE[:-1], IMAGE[:-8] + bytes(8) + b"12345", IMAGE + b"123"):
            self.trace.write_bytes(HEADER + START + block(3, data) + END)
            with self.subTest(data=data), self.assertRaises(ValueError):
                extract(self.trace, self.out, [], [12])
