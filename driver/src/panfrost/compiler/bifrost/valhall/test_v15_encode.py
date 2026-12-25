import ctypes
import itertools
from pathlib import Path
import subprocess
import tempfile
import unittest

from va_v15_encode import Generator
from va_v15_isa import ISA


class EncoderTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory()
        root = Path(cls.directory.name)
        code, _ = Generator().generate()
        (root / 'encoder.c').write_text(code)
        subprocess.run(['cc', '-std=c99', '-O0', '-shared', '-fPIC',
                        str(root / 'encoder.c'), '-o', str(root / 'encoder.so')], check=True)
        cls.library = ctypes.CDLL(str(root / 'encoder.so'))
        cls.encode = cls.library.va_v15_encode_from_valhall
        cls.encode.argtypes = [ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint64)]
        cls.encode.restype = ctypes.c_bool
        cls.old = ISA(14)
        cls.new = ISA(15)

    @classmethod
    def tearDownClass(cls):
        cls.directory.cleanup()

    def test_v15_minmax3_and_mkvec_sources(self):
        for word, name, sources in [
                (0x01fc0401802f8584, 'FMAX3', (132, 133, 303)),
                (0x01f8130000999693, 'FMIN3', (147, 150, 153)),
                (0x017e0780c0c0c004, 'MKVEC', (4, 448, 448)),
                (0x017b0700c087c0c0, 'MKVEC', (448, 448, 135))]:
            entry, fields = self.new.decode(word)
            self.assertEqual(entry.get('name'), name)
            self.assertEqual(tuple(fields[f'src{i}'] for i in range(3)), sources)
            if name == 'MKVEC':
                self.assertEqual(fields['lanes2'], self.new.enums['swiz8_2_full_m']['b01'])
            self.assertEqual(self.new.encode(name, entry.get('variant'), **fields), word)

    def test_saturated_add_with_negative_zero(self):
        old = self.old.encode('FADD', 'f32', src0=101, src1=192,
                              dest_register_index=37, dest_width_narrow='none',
                              clamp='clamp_0_1', neg1='neg', flow='none', fau_page_index=0)
        result = ctypes.c_uint64()
        self.assertTrue(self.encode(old, ctypes.byref(result)))
        expected = self.new.encode('FADD', 'f32', src0=165, src1=448,
                                   dest_register_index=37, dest_width_narrow='none',
                                   clamp='clamp_0_1', neg1='neg', flow='none', fau_page_index=0)
        self.assertEqual(result.value, expected)

    def test_add_modifiers_and_destination_widths(self):
        for variant in ['f32', 'v2f16']:
            width = 'dest_width_narrow' if variant == 'f32' else 'dest_width'
            widths = self.old.enums['dest_width_narrow_m' if variant == 'f32' else 'dest_width_m']
            for clamp, rounding, destination, source, negate in itertools.product(
                    ['none', 'clamp_0_inf', 'clamp_m1_1', 'clamp_0_1'],
                    ['none', 'round_up', 'round_down', 'round_zero'],
                    widths, [0, 37, 101, 128, 192], [False, True]):
                fields = {'src0': source, 'src1': 192, 'dest_register_index': 37,
                          width: destination, 'clamp': clamp, 'round': rounding,
                          'neg1': 'neg' if negate else 'none',
                          'flow': 'none', 'fau_page_index': 0}
                old = self.old.encode('FADD', variant, **fields)
                result = ctypes.c_uint64()
                with self.subTest(variant=variant, fields=fields):
                    self.assertTrue(self.encode(old, ctypes.byref(result)))
                    fields['src0'] = (0, 128, 256, 448)[source >> 6] + (source & 63)
                    fields['src1'] = 448
                    self.assertEqual(result.value, self.new.encode('FADD', variant, **fields))

    def test_conditional_select_compares(self):
        # CSEL doing the comparison itself (PAN_G2_FUSE_CSEL): every data type and condition
        # keeps its condition code and its four sources.
        def moved(source):
            return (0, 128, 256, 448)[source >> 6] + (source & 63)

        for variant, cmpf, sources in itertools.product(
                ['f32', 's32', 'u32'], ['eq', 'gt', 'ge', 'ne', 'lt', 'le'],
                [(1, 2, 3, 4), (101, 192, 37, 5), (9, 133, 132, 70), (192, 8, 192, 9)]):
            fields = {'cmpf': cmpf, 'dest_register_index': 37, 'dest_width': 'none',
                      'flow': 'none', 'fau_page_index': 0}
            fields.update({f'src{i}': source for i, source in enumerate(sources)})
            old = self.old.encode('CSEL', variant, **fields)
            result = ctypes.c_uint64()
            with self.subTest(variant=variant, cmpf=cmpf, sources=sources):
                self.assertTrue(self.encode(old, ctypes.byref(result)))
                fields.update({f'src{i}': moved(source) for i, source in enumerate(sources)})
                self.assertEqual(result.value, self.new.encode('CSEL', variant, **fields))
                entry, decoded = self.new.decode(result.value)
                self.assertEqual((entry.get('name'), entry.get('variant')), ('CSEL', variant))
                self.assertEqual(decoded['cmpf'], self.new.enums['cmpf_m'][cmpf])
                self.assertEqual([decoded[f'src{i}'] for i in range(4)],
                                 [moved(source) for source in sources])

    def test_uniform_sources_past_first_page(self):
        for index in [0, 1, 31, 32, 63, 64, 65, 84, 91, 127]:
            for name, variant in [('MOV', 'i32'), ('FADD', 'f32')]:
                fields = {'src0': 128 + (index & 63), 'dest_register_index': 12,
                          'flow': 'none', 'fau_page_index': index // 64}
                if name == 'FADD':
                    fields.update(src1=192, dest_width_narrow='none')
                else:
                    fields.update(dest_width='none')
                old = self.old.encode(name, variant, **fields)
                result = ctypes.c_uint64()
                with self.subTest(index=index, instruction=name):
                    self.assertTrue(self.encode(old, ctypes.byref(result)))
                    fields['src0'] = 256 + index
                    fields['fau_page_index'] = 0
                    if name == 'FADD':
                        fields['src1'] = 448
                    self.assertEqual(result.value, self.new.encode(name, variant, **fields))

    def test_special_sources_keep_their_page(self):
        for page, source in itertools.product([0, 1, 3], [224, 225, 230, 231]):
            old = self.old.encode('MOV', 'i32', src0=source, dest_register_index=12,
                                  dest_width='none', flow='none', fau_page_index=page)
            result = ctypes.c_uint64()
            self.assertTrue(self.encode(old, ctypes.byref(result)))
            expected = self.new.encode('MOV', 'i32', src0=480 + (source & 31),
                                       dest_register_index=12, dest_width='none',
                                       flow='none', fau_page_index=page)
            self.assertEqual(result.value, expected)

    def test_lane_permute_keeps_its_byte(self):
        # The lane number is one byte of src1. Arm calls the selector lanes1 up to v14 and
        # lane1 in v15; losing it makes every quad swap and derivative read lane 0.
        for byte, lane_op, subgroup, source in itertools.product(
                ['b0', 'b1', 'b2', 'b3'], self.old.enums['clper_lane_op_m'],
                self.old.enums['clper_subgroup_size_m'], [7, 130, 196]):
            old = self.old.encode('CLPER', '', src0=5, src1=source, lanes1=byte,
                                  lane_op=lane_op, subgroup=subgroup, dest_width='none',
                                  dest_register_index=12, flow='none', fau_page_index=0)
            result = ctypes.c_uint64()
            with self.subTest(byte=byte, lane_op=lane_op, subgroup=subgroup, source=source):
                self.assertTrue(self.encode(old, ctypes.byref(result)))
                entry, decoded = self.new.decode(result.value)
                self.assertEqual(entry.get('name'), 'CLPER')
                self.assertEqual(decoded['lane1'], self.new.enums['lane8_m'][byte])
                self.assertEqual(decoded['src1'],
                                 (0, 128, 256, 448)[source >> 6] + (source & 63))

    def test_modifiers_v15_lost_are_refused(self):
        # These exist up to v14 only. The word must be rejected, not changed in silence.
        add = dict(src0=1, src1=2, dest_register_index=3, dest_width_narrow='none',
                   flow='none', fau_page_index=0)
        scale = dict(src0=1, src1=2, src2=3, src3=4, dest_register_index=3,
                     dest_width='none', special='none', round='none', flow='none',
                     fau_page_index=0)
        for name, variant, fields, field, value in [
                ('FADD', 'f32', add, 'sticky', 'sticky'),
                ('FMA_RSCALE', 'f32', scale, 'abs2', 'abs')]:
            result = ctypes.c_uint64()
            with self.subTest(name=name, field=field):
                self.assertTrue(self.encode(self.old.encode(name, variant, **fields),
                                            ctypes.byref(result)))
                old = self.old.encode(name, variant, **dict(fields, **{field: value}))
                self.assertFalse(self.encode(old, ctypes.byref(result)))


if __name__ == '__main__':
    unittest.main()
