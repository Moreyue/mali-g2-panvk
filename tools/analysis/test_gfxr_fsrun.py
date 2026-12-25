import json
from pathlib import Path
import tempfile
import unittest

from gfxr_fsrun import prepare


class DispatchDump(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.manifest = root / "sample_dr.json"
        self.dest = root / "case"
        for name, value in (("after", b"ab"), ("before", b"cd"), ("ubo", b"ef")):
            (root / (name + ".bin")).write_bytes(value)
        self.output = dict(type="VK_DESCRIPTOR_TYPE_STORAGE_IMAGE", set=0, binding=1,
                           imageId=4, arrayIndex=0, extent=[2, 1, 1], layers=1, sampleCount=1,
                           imageType="VK_IMAGE_TYPE_2D", format="VK_FORMAT_R8_UNORM",
                           subresources=[dict(aspect="COLOR", mipLevel=0, depth=0, arrayLayer=0,
                                              dimensions=[2, 1, 1], size=2, beforeSize=2,
                                              file="/old/after.bin", beforeFile="/old/before.bin")])
        self.ubo = dict(type="VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER", set=1, binding=1,
                        arrayIndex=0, offset=16, size=2, file="ubo.bin")
        self.cmd = dict(dispatchIndex=20, descriptors=dict(compute=[self.output, self.ubo]),
                        parameters=dict(dispatchType="vkCmdDispatch", groupCountX=1,
                                        groupCountY=1, groupCountZ=1))

    def stage(self, *others, buffer_output=None):
        opts = dict(DumpBeforeCommand=True, DumpAllDescriptors=True, DumpRawImages=True,
                    BinaryFileCompressionType="None")
        data = [dict(header=dict(DumpResourcesOptions=opts)), dict(dispatchCommands=[self.cmd, *others])]
        self.manifest.write_text(json.dumps(data))
        prepare(self.manifest, 20, self.dest, buffer_output=buffer_output)

    def test_buffer_results_and_reset(self):
        self.ubo.update(type="VK_DESCRIPTOR_TYPE_STORAGE_BUFFER", beforeFile="before.bin", bufferId=7)
        second = dict(self.ubo, binding=4, bufferId=8, file="before.bin")
        self.cmd["descriptors"]["compute"] = [self.ubo, second]
        self.stage(buffer_output="s1b1")
        self.assertEqual((self.dest / "reference.bin").read_bytes(), b"ef")
        self.assertEqual((self.dest / "reference-s1b4.bin").read_bytes(), b"cd")
        self.assertEqual((self.dest / "s1b1.bin").read_bytes(), b"cd")
        env = (self.dest / "env.sh").read_text()
        self.assertIn("FSRUN_RESET_s1b1=1", env)
        self.assertNotIn("FSRUN_RESET_s1b4", env)
        self.assertIn("FSRUN_OUTPUT=s1b1", env)

    def test_buffer_selection_guards(self):
        self.ubo.update(type="VK_DESCRIPTOR_TYPE_STORAGE_BUFFER", beforeFile="before.bin", bufferId=7)
        with self.assertRaisesRegex(ValueError, "Mixed"):
            self.stage(buffer_output="s1b1")
        self.cmd["descriptors"]["compute"] = [self.ubo]
        with self.assertRaisesRegex(ValueError, "Missing storage buffer"):
            self.stage(buffer_output="s0b1")
        self.cmd["descriptors"]["compute"].append(dict(self.ubo, binding=3))
        with self.assertRaisesRegex(ValueError, "aliased"):
            self.stage(buffer_output="s1b1")
        self.assertFalse(self.dest.exists())

    def test_storage_and_sliced_ubo(self):
        self.stage()
        self.assertEqual((self.dest / "reference.bin").read_bytes(), b"ab")
        self.assertEqual((self.dest / "s0b1.bin").read_bytes(), b"cd")
        self.assertEqual((self.dest / "s1b1.bin").read_bytes(), b"ef")
        env = (self.dest / "env.sh").read_text()
        self.assertIn("FSRUN_GROUPS=1x1", env)
        self.assertIn("TARGET_W=2", env)

    def test_reject_short_input(self):
        self.ubo["size"] = 3
        with self.assertRaises(ValueError):
            self.stage()
        self.assertFalse(self.dest.exists())

    def test_indirect_with_unchanged_storage_buffer(self):
        self.cmd["parameters"].update(dispatchType="vkCmdDispatchIndirect", groupCountX=1220)
        self.ubo.update(type="VK_DESCRIPTOR_TYPE_STORAGE_BUFFER", beforeFile="before.bin")
        (self.manifest.parent / "ubo.bin").write_bytes(b"cd")
        self.stage()
        env = (self.dest / "env.sh").read_text()
        self.assertIn("FSRUN_GROUPS=1220x1", env)
        self.assertIn("FSRUN_SSBO_s1b1=s1b1.bin", env)
        self.assertEqual((self.dest / "s1b1.bin").read_bytes(), b"cd")

    def test_reject_modified_storage_buffer(self):
        self.ubo.update(type="VK_DESCRIPTOR_TYPE_STORAGE_BUFFER", beforeFile="before.bin")
        with self.assertRaisesRegex(ValueError, "modified storage buffer"):
            self.stage()
        self.assertFalse(self.dest.exists())

    def test_reject_reused_buffer_dump(self):
        with self.assertRaisesRegex(ValueError, "export this dispatch separately"):
            self.stage(dict(self.cmd, dispatchIndex=21))
        self.assertFalse(self.dest.exists())

    def test_two_storage_extents(self):
        second = dict(self.output, binding=2, imageId=5, extent=[1, 2, 1],
                      subresources=[dict(self.output["subresources"][0], dimensions=[1, 2, 1])])
        self.cmd["descriptors"]["compute"].append(second)
        self.stage()
        self.assertEqual((self.dest / "reference-s0b2.bin").read_bytes(), b"ab")
        env = (self.dest / "env.sh").read_text()
        self.assertIn("FSRUN_OUTPUT=s0b1", env)
        self.assertIn("FSRUN_TEX_SIZE_s0b2=1x2", env)

    def test_reject_partial_subresource(self):
        self.output["subresources"][0]["mipLevel"] = 1
        with self.assertRaises(ValueError):
            self.stage()
        self.assertFalse(self.dest.exists())


if __name__ == "__main__":
    unittest.main()
