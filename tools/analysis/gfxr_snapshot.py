"""Extract selected Vulkan resources from the first GFXR state snapshot.

Only InitBuffer and single-aspect, mip-zero InitImage data are read. This is
state at capture start, not the contents before a later recorded dispatch.
"""
import argparse
import ctypes
import hashlib
import json
import struct
from pathlib import Path


def unpack(stream, fmt):
    fmt = struct.Struct("<" + fmt)
    data = stream.read(fmt.size)
    if len(data) != fmt.size:
        raise ValueError("Incomplete GFXR header")
    return fmt.unpack(data)


def decode(data, size, compression):
    if compression == 1:
        lib = ctypes.CDLL("liblz4.so.1")
        fn = lib.LZ4_decompress_safe
        fn.argtypes = [ctypes.c_char_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
        out = ctypes.create_string_buffer(size)
        if fn(data, out, len(data), size) != size:
            raise ValueError("Invalid LZ4 block")
        return out.raw
    if compression or len(data) != size:
        raise ValueError("Unsupported compression or invalid resource size")
    return data


def extract(trace, dest, buffers, images):
    wanted = {("buffer", n) for n in buffers} | {("image", n) for n in images}
    if not wanted:
        raise ValueError("Select at least one buffer or image")
    limit = 256 * 1024 * 1024
    size = trace.stat().st_size
    found = {}
    with trace.open("rb") as stream:
        magic, major, minor, count = unpack(stream, "4sIII")
        if (magic, major, minor) != (b"GFXR", 0, 1) or count > 1024:
            raise ValueError("Unsupported GFXR header")
        compression = dict(unpack(stream, "II") for _ in range(count)).get(1, 0)
        frame = None
        while stream.tell() < size:
            length, kind = unpack(stream, "QI")
            end = stream.tell() + length
            if end > size:
                raise ValueError("Truncated GFXR block")
            if kind == 2:
                if length < 12:
                    raise ValueError("Short state marker")
                marker, number = unpack(stream, "IQ")
                if marker == 2 and frame is not None and number == frame:
                    break
                if marker != 1 or frame is not None:
                    raise ValueError("Unexpected state marker")
                frame = number
            elif frame is not None and kind & 0x7fffffff == 3 and length >= 36:
                command, _, device, handle, total = unpack(stream, "IQQQQ")
                name = {0x10007: "buffer", 0x10008: "image"}.get(command)
                key = (name, handle)
                if key in wanted:
                    if key in found or not 0 < total <= limit:
                        raise ValueError(f"Duplicate or oversized resource {key}")
                    if kind >> 31 and compression != 1:
                        raise ValueError("Expected LZ4 compression for compressed block")
                    first = total
                    if name == "image":
                        aspect, _, levels = unpack(stream, "III")
                        if aspect != 1 or not 1 <= levels <= 32:
                            raise ValueError(f"Expected a color image {handle}")
                        sizes = unpack(stream, "Q" * levels)
                        if sum(sizes) != total or not all(sizes):
                            raise ValueError("Invalid mip sizes")
                        first = sizes[0]
                    encoded = end - stream.tell()
                    if not 0 < encoded <= limit:
                        raise ValueError("Invalid payload size")
                    found[key] = (stream.tell(), encoded, total, first, device,
                                  compression if kind >> 31 else 0)
            stream.seek(end)
        else:
            raise ValueError("Missing complete state snapshot")
        if wanted - found.keys():
            raise ValueError(f"Missing snapshot resources: {sorted(wanted - found.keys())}")

        dest.mkdir()
        result = {"frame": frame, "resources": {}}
        for (name, handle), (pos, n, total, first, device, codec) in found.items():
            stream.seek(pos)
            data = decode(stream.read(n), total, codec)[:first]
            path = dest / f"{name}-{handle}.bin"
            path.write_bytes(data)
            result["resources"][path.name] = dict(device=device, size=first,
                                                   sha256=hashlib.sha256(data).hexdigest())
        return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("new_directory", type=Path)
    parser.add_argument("--buffers", nargs="+", type=int, default=[])
    parser.add_argument("--images", nargs="+", type=int, default=[])
    args = parser.parse_args()
    try:
        print(json.dumps(extract(args.trace, args.new_directory, args.buffers, args.images)))
    except (ValueError, OSError) as exc:
        parser.error(str(exc))
