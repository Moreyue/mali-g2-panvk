#!/usr/bin/env python3
"""Write a copy of a TOTK progress.sav with Link somewhere else, so the driver can be measured outside the one save we have.

usage: totk_savepos.py <progress.sav> <out> <x> <y> <z> [map] [field=true|enum value]...
           (y is up; map defaults to MainField. The story flags matter: before Link leaves the first sky island the game
            carries him back from anywhere else, over and over.)
       totk_savepos.py <progress.sav>                             (print the position and the map)
The save has no checksum: a table of (murmur3 hash of the field's name, value or offset) from 0x28 to the offset at 8."""
import struct
import sys


def murmur3(name):
    d = name.encode()
    m = 0xffffffff
    h = 0

    def mix(k):
        k = k * 0xcc9e2d51 & m
        return ((k << 15 | k >> 17) & m) * 0x1b873593 & m

    for i in range(0, len(d) // 4 * 4, 4):
        h ^= mix(int.from_bytes(d[i:i + 4], 'little'))
        h = ((h << 13 | h >> 19) & m) * 5 + 0xe6546b64 & m
    if len(d) % 4:
        h ^= mix(int.from_bytes(d[len(d) // 4 * 4:], 'little'))
    h ^= len(d)
    h = (h ^ h >> 16) * 0x85ebca6b & m
    h = (h ^ h >> 13) * 0xc2b2ae35 & m
    return h ^ h >> 16


def field(d, name):
    """The offset of the field's value in the table."""
    want = murmur3(name)
    for o in range(0x28, struct.unpack_from('<I', d, 8)[0], 8):
        if struct.unpack_from('<I', d, o)[0] == want:
            return o + 4
    raise SystemExit(f'{name} is not in this save')


def main():
    d = bytearray(open(sys.argv[1], 'rb').read())
    if struct.unpack_from('<I', d)[0] != 0x01020304:
        raise SystemExit('not a TOTK save')
    pos = struct.unpack_from('<I', d, field(d, 'PlayerStatus.SavePos'))[0]
    banc = struct.unpack_from('<I', d, field(d, 'Sequence_CurrentBanc'))[0]
    print('was', [round(v, 2) for v in struct.unpack_from('<3f', d, pos)], bytes(d[banc:banc + 64]).split(b'\0')[0].decode())
    if len(sys.argv) < 6:
        return
    sets = [a for a in sys.argv[6:] if '=' in a]
    rest = [a for a in sys.argv[6:] if '=' not in a]
    name = (rest[0] if rest else 'MainField').encode()
    for a in sets:
        n, v = a.split('=', 1)
        struct.pack_into('<I', d, field(d, n), 1 if v == 'true' else murmur3(v))
    struct.pack_into('<3f', d, pos, *map(float, sys.argv[3:6]))
    d[banc:banc + 64] = name.ljust(64, b'\0')
    open(sys.argv[2], 'wb').write(d)


main()
