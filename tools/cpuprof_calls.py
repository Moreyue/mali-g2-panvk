#!/usr/bin/env python3
"""Time per Vulkan command: simpleperf samples with call stacks (kprof.sh with CG=1), charged to the driver
function the application called.

usage (in WSL): python3 tools/cpuprof_calls.py <calls.txt.gz> [-n 30] [-k 6] [--so <unstripped driver>] [--under <function>]
For each entry point: share of the thread, and the k functions below it that use most (self time).
--under counts what is called directly by that function instead."""
import argparse
import collections
import gzip
import re
import subprocess

ap = argparse.ArgumentParser()
ap.add_argument('calls')
ap.add_argument('-n', type=int, default=30)
ap.add_argument('-k', type=int, default=6)
ap.add_argument('--under')
ap.add_argument('--so', default='/root/mali-g2-project/driver/build-android/src/panfrost/vulkan/libvulkan_panfrost.so')
ap.add_argument('--symbolizer', default='/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-symbolizer')
a = ap.parse_args()

stacks, cur, addr = [], None, 0
for line in gzip.open(a.calls, 'rt'):
    if line.startswith('sample'):
        cur = []
        stacks.append(cur)
    elif cur is not None and (m := re.match(r'\s+vaddr_in_file: (\w+)', line)):
        addr = int(m[1], 16)
    elif cur is not None and 'file:' in line:
        cur.append((addr, line.split('file:')[1].strip().rsplit('/', 1)[-1]))

DRV = 'libvulkan_panfrost.so'
addrs = sorted({ad for s in stacks for ad, f in s if f == DRV})
out = subprocess.run([a.symbolizer, '--obj=' + a.so, '--no-inlines', '-f', '--output-style=GNU'],
                     input='\n'.join(hex(x) for x in addrs) + '\n', capture_output=True, text=True).stdout.split('\n')
name = {ad: out[2 * i] for i, ad in enumerate(addrs)}

total, entry, self_ = len(stacks), collections.Counter(), collections.defaultdict(collections.Counter)
for s in stacks:
    f = [name[ad] if lib == DRV else '[' + lib + ']' for ad, lib in s]
    k = max((i for i, (_, lib) in enumerate(s) if lib == DRV), default=-1)
    if k < 0:
        e = f[0] if f else '?'
    elif a.under:
        w = next((i for i in range(k, -1, -1) if f[i] == a.under), -1)
        if w < 0:
            continue
        e = f[w - 1] if w else '(itself)'
    else:
        e = f[k]
    entry[e] += 1
    self_[e][f[0]] += 1
print(f'{total} samples')
for e, n in entry.most_common(a.n):
    print(f'{100 * n / total:6.2f}%  {e}')
    if a.k and not e.startswith('['):
        print('           ' + ', '.join(f'{x} {100 * c / total:.2f}' for x, c in self_[e].most_common(a.k)))
