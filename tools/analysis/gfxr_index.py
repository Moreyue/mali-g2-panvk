"""Index GFXReconstruct Vulkan calls without decompressing resource payloads.

Counts recorded API calls between presents, not GPU executions. For decoded
parameters use gfxrecon-convert. This checks framing only, not replayability.
"""
import collections
import json
import os
import struct
import sys


# framework/format/{format,api_call_id}.h, Vulkan SDK 1.4.370.0.
CALLS = {
    0x1012: "submit", 0x1032: "create_buffer", 0x1036: "create_image",
    0x103b: "shader_module", 0x106a: "draw", 0x106b: "draw_indexed",
    0x106c: "draw_indirect", 0x106d: "draw_indexed_indirect",
    0x106e: "dispatch", 0x106f: "dispatch_indirect", 0x1076: "fill",
    0x107e: "barrier", 0x108e: "dispatch_base", 0x10ae: "present",
    0x10cf: "dispatch_base", 0x122e: "barrier2", 0x1230: "submit2",
    0x1255: "barrier2", 0x1257: "submit2",
    **dict.fromkeys((0x10f9, 0x10fa, 0x1103, 0x1104, 0x117c, 0x117d),
                    "draw_indirect_count"),
}


def index(stream):
    size = os.fstat(stream.fileno()).st_size
    magic, major, minor, options = struct.unpack("<4sIII", stream.read(16))
    if magic != b"GFXR" or major != 0 or 16 + options * 8 > size:
        raise ValueError("Invalid or unsupported GFXR header")
    stream.seek(options * 8, 1)
    initial = collections.Counter()
    pending = collections.Counter()
    frames = []
    state = False
    markers = []
    blocks = 0
    while stream.tell() < size:
        offset = stream.tell()
        if size - offset < 12:
            raise ValueError(f"Partial block header at {offset}")
        length, kind = struct.unpack("<QI", stream.read(12))
        end = stream.tell() + length
        if end > size:
            raise ValueError(f"Partial block at {offset}")
        blocks += 1
        kind &= 0x7fffffff
        if kind == 2:
            if length < 12:
                raise ValueError(f"Short state marker at {offset}")
            marker, number = struct.unpack("<IQ", stream.read(12))
            if marker != (2 if state else 1):
                raise ValueError(f"Unexpected state marker at {offset}")
            state = marker == 1
            markers.append([marker, number])
        elif kind == 4:
            if length < 12:
                raise ValueError(f"Short function block at {offset}")
            call, = struct.unpack("<I", stream.read(4))
            if call >> 16 == 1:
                counts = initial if state else pending
                counts["vk_calls"] += 1
                name = CALLS.get(call & 0xffff)
                if name:
                    counts[name] += 1
                if name == "present" and not state:
                    frames.append(pending)
                    pending = collections.Counter()
        elif kind == 3:
            (initial if state else pending)["metadata_bytes"] += length
        stream.seek(end)
    if state:
        raise ValueError("Unterminated state snapshot")
    return dict(version=[major, minor], bytes=size, blocks=blocks, state_markers=markers,
                initial=initial, frames=frames, trailing=pending)


if __name__ == "__main__":
    with open(sys.argv[1], "rb") as trace:
        print(json.dumps(index(trace), indent=2))
