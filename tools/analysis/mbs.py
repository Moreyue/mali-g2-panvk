"""Cut the shader code out of a vendor pipeline cache (VkPipelineCache data, MBS2 containers) and
disassemble it, or out of one of ours when the file holds no MBS2 (longest run of decodable words).
usage: python tools/analysis/mbs.py <cache.bin> [out.bin]   (prints the disassembly)"""
import struct, sys
args = sys.argv[1:]; sys.path.insert(0, 'tools/analysis'); sys.argv = ['x']
import vshader as V, v15_disasm as D
def code(data):
    out = []; i = data.find(b'OBJC')
    while i >= 0:
        n = struct.unpack_from('<I', data, i + 4)[0]; out.append(data[i + 8:i + 8 + n]); i = data.find(b'OBJC', i + 8 + n)
    if out: return out
    best = b''
    for off in range(8):
        run = []
        for j in range(off, len(data) - 7, 8):
            d = D.dec(struct.unpack_from('<Q', data, j)[0])
            run = run + [data[j:j + 8]] if d and data[j:j + 8] != b'\0' * 8 else []
            if len(run) * 8 > len(best): best = b''.join(run)
    return [best]
if __name__ == '__main__':
    for k, c in enumerate(code(open(args[0], 'rb').read())):
        w = struct.unpack('<%dQ' % (len(c) // 8), c[:len(c) // 8 * 8])
        print('== code %d: %d words' % (k, len(w)))
        if len(args) > 1: open(args[1], 'wb').write(c)
        D.show(list(w), args[0])
