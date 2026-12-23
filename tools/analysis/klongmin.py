"""One line a minute of klong.sh output, several runs in one file: frames a second and uneven frames of the 120 Hz part (sticks moving), clocks, the
busiest threads; then the mean of the runs of each kind (the last letter of the label).   usage: klongmin.py <file>..."""
import re, sys
from collections import defaultdict

kinds = defaultdict(list)
for f in sys.argv[1:]:
    label = ''
    for l in open(f, encoding='utf-8', errors='replace'):
        if l.startswith('####'):
            label = l.split()[1]
        m = re.match(r'min (\d+):.*?120Hz fps \S+ (.*?)\(dropped', l)
        if not m:
            continue
        h = [(int(a), int(b)) for a, b in re.findall(r'(\d+)ms=(\d+)', m[2])]
        n = sum(b for a, b in h)
        # The histogram rounds down to ms; a frame is a whole number of refreshes.
        t = sum(b * round((a + 0.5) * 0.12) / 120 for a, b in h)
        gpu, _, c4, _ = re.search(r'gpu (\d+) cpu (\d+) (\d+) (\d+)', l).groups()
        th = {a: int(b) for a, b in re.findall(r'(\S+) (\d+)%', l)}
        row = (n / t, 60 * sum(b for a, b in h if a > 20) / t, 60 * sum(b for a, b in h if a < 12) / t, 60 * sum(b for a, b in h if a > 30) / t,
               int(gpu), int(c4), th.get('GPU', 0), th.get('VulkanWorker', 0), th.get('CPUCore_0', 0))
        print('%-12s min %s  %6.2f/s  a minute: long %5.1f short %5.1f over 30 ms %4.1f  gpu %d cpu4-7 %d MHz  GPU %d%% VulkanWorker %d%% CPUCore_0 %d%%' % ((label, m[1]) + row))
        kinds[label[-1:]].append(row)
for k, r in kinds.items():
    print('%-12s %d min %6.2f/s  a minute: long %5.1f short %5.1f over 30 ms %4.1f  gpu %.0f cpu4-7 %.0f MHz  GPU %.1f%% VulkanWorker %.1f%% CPUCore_0 %.1f%%' % ((k, len(r)) + tuple(sum(x) / len(r) for x in zip(*r))))
