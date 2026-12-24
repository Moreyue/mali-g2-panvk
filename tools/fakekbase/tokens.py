#!/usr/bin/env python3
"""Runs the waits between the three command streams of decoded submissions (PANVK_DEBUG=trace) and says whether they
can hang: tokens.py <dump>... Each file is one submission. A source puts a token in an entry (SHARED_SB_INC), a waiter
takes one (SHARED_SB_DEC). One stream after the other runs as far as it gets, in every order of preference, which is
where the most tokens pile up. Tokens left over would let a later wait through, so entries have to end empty.
"""
import itertools
import re
import sys


def walk(chunks, name, out):
    """The chunks are printed in no particular order: follow the calls and jumps."""
    for what, a, b in chunks[name]:
        if what == "go":
            walk(chunks, a, out)
        else:
            out.append((a, b))


def streams(path):
    out, chunks, q, chunk = {0: [], 1: [], 2: []}, {}, None, None
    for line in open(path, errors="replace"):
        if m := re.match(r"CS of cmdbuf \d+ on subqueue (\d)|CS traces", line):
            if chunks:
                walk(chunks, "main", out[q])
            chunks, chunk, q = {}, None, int(m[1]) if m[1] else None
        elif m := re.match(r"\s*(main_)?cs@(\w+)\{", line):
            chunk = chunks.setdefault("main" if m[1] else m[2], [])
        elif chunk is not None and (m := re.match(r"\s+(?:CALL|JUMP) .*// cs@(\w+)", line)):
            chunk.append(("go", m[1], None))
        elif chunk is not None and (m := re.match(r"\s+SHARED_SB_(INC|DEC)\S* (?:#\w+, )?#(\d+)", line)):
            chunk.append(("token", 1 if m[1] == "INC" else -1, int(m[2])))
    if chunks and q is not None:
        walk(chunks, "main", out[q])
    return out


def run(ops, order):
    pos, count, peak = [0, 0, 0], [0] * 16, [0] * 16
    moved = True
    while moved:
        moved = False
        for q in order:
            start = pos[q]
            while pos[q] < len(ops[q]):
                d, e = ops[q][pos[q]]
                if d < 0 and not count[e]:
                    break
                count[e] += d
                peak[e] = max(peak[e], count[e])
                pos[q] += 1
            if pos[q] > start:
                moved = True
                break
    stuck = [q for q in range(3) if pos[q] < len(ops[q])]
    return stuck, [e for e in range(16) if count[e]], peak


bad = 0
for path in sys.argv[1:]:
    ops, peak = streams(path), [0] * 16
    for order in itertools.permutations(range(3)):
        stuck, left, p = run(ops, order)
        peak = [max(a, b) for a, b in zip(peak, p)]
        if stuck or left:
            print(f"FAIL {path} order {order}: stuck {stuck}, not empty {left}")
            bad += 1
    print(f"{path}: {sum(map(len, ops.values()))} tokens put and taken, most at once "
          + " ".join(f"{e}:{n}" for e, n in enumerate(peak) if n))
    bad += max(peak) > 8
print("bad =", bad)
sys.exit(bool(bad))
