#!/usr/bin/env python3
"""Where a thread spends its time inside the driver, from simpleperf samples (chain378's <label>-samples.txt.gz).

usage (in WSL): python3 tools/cpuprof_syms.py <samples.txt.gz> [-l] [-n 40] [--so <unstripped driver>] [--only <function>]
Self time per function, inlined frames credited to the function they were inlined from; -l lists source lines instead,
--only keeps the samples whose outer function matches."""
import argparse
import collections
import gzip
import re
import subprocess

ap = argparse.ArgumentParser()
ap.add_argument('samples')
ap.add_argument('-l', action='store_true')
ap.add_argument('-o', '--outer', action='store_true', help='by the function in the binary, not the inlined one')
ap.add_argument('-n', type=int, default=40)
ap.add_argument('--only')
ap.add_argument('-e', '--entry', action='store_true', help='with --only: by the frame just inside the outer function')
ap.add_argument('--so', default='/root/mali-g2-project/driver/build-android/src/panfrost/vulkan/libvulkan_panfrost.so')
ap.add_argument('--symbolizer', default='/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-symbolizer')
a = ap.parse_args()

count, total, addr = collections.Counter(), 0, None
for line in gzip.open(a.samples, 'rt'):
    m = re.match(r'\s+vaddr_in_file: (\w+)', line)
    if m:
        addr = int(m[1], 16)
        continue
    if 'file:' in line and addr is not None:
        total += 1
        if 'libvulkan_panfrost' in line:
            count[addr] += 1
        addr = None

addrs = sorted(count)
out = subprocess.run([a.symbolizer, '--obj=' + a.so, '--inlines', '--functions=linkage'],
                     input='\n'.join(hex(x) for x in addrs) + '\n', capture_output=True, text=True, check=True).stdout
res = collections.Counter()
for x, block in zip(addrs, out.strip().split('\n\n')):
    rows = block.split('\n')
    frames = [(rows[i], rows[i + 1]) for i in range(0, len(rows) - 1, 2)]
    if a.only and not re.search(a.only, frames[-1][0]):
        continue
    f, where = frames[-1] if a.outer else frames[max(len(frames) - 2, 0)] if a.entry else frames[0]
    where = re.sub(r':\d+$', '', where.split('/')[-1])
    res[f'{f}  {where}' if a.l else f] += count[x]
n = sum(count.values())
print(f'{total} samples, {n} ({100 * n / total:.1f}%) in the driver, {sum(res.values())} kept')
for k, v in res.most_common(a.n):
    print(f'{100 * v / total:6.2f}%  {k}')
