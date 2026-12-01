#!/usr/bin/env python3
"""Summarize an `xperf -a dumper` text dump of a CPU profile with stacks for one process.

usage: etw_stack_tree.py dump.txt PROCESS_NAME START_S END_S [--min PCT] [--thread TID]
START_S/END_S are seconds since the process started. Prints the busiest threads in the window and,
for each, a call tree from the thread's root down, frames as module+0xRVA (no symbols needed).
"""
import sys, re, collections

path, pname, t_from, t_to = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
min_pct = float(sys.argv[sys.argv.index('--min') + 1]) if '--min' in sys.argv else 3.0
only = int(sys.argv[sys.argv.index('--thread') + 1]) if '--thread' in sys.argv else None

pid = None; pstart = None; images = []  # (base, end, name)
samples = {}  # (ts, tid) -> list of frames leaf-first
cur = None
with open(path, errors='replace') as f:
    for line in f:
        kind, _, rest = line.partition(',')
        kind = kind.strip()
        if kind == 'P-Start' and pname in rest and pid is None:
            p = [x.strip() for x in rest.split(',')]
            pstart = int(p[0]); pid = int(re.search(r'\((\s*\d+)\)', p[1]).group(1))
        elif kind in ('I-Start', 'I-DCStart') and pid is not None and '(%d)' % pid in rest.replace(' ', ''):
            p = [x.strip() for x in rest.split(',')]
            images.append((int(p[2], 16), int(p[3], 16), p[7].strip('"').split('\\')[-1]))
        elif kind == 'SampledProfile' and pid is not None:
            p = [x.strip() for x in rest.split(',')]
            if p[1].endswith('(%d)' % pid) or p[1].replace(' ', '').endswith('(%d)' % pid):
                ts = int(p[0]); sec = (ts - pstart) / 1e6
                cur = (ts, int(p[2])) if t_from <= sec <= t_to else None
                if cur: samples[cur] = [int(p[3], 16)]
            else:
                cur = None
        elif kind == 'Stack' and cur is not None:
            p = [x.strip() for x in rest.split(',')]
            try:
                key = (int(p[0]), int(p[1]))
            except ValueError:
                continue
            if key in samples:
                if p[2] == '1': samples[key] = []
                samples[key].append(int(p[3], 16))
images.sort()

def name(addr):
    if addr >= 0xffff000000000000: return 'kernel'
    for base, end, n in images:
        if base <= addr < end: return '%s+0x%x' % (n, addr - base)
    return '?+0x%x' % addr

def module(addr): return name(addr).split('+')[0]

by_thread = collections.defaultdict(list)
for (ts, tid), frames in samples.items(): by_thread[tid].append(frames)
total = sum(len(v) for v in by_thread.values())
print('process %s pid %s, window %.1f-%.1f s after its start: %d samples (1 ms each)' % (pname, pid, t_from, t_to, total))
for tid, stacks in sorted(by_thread.items(), key=lambda kv: -len(kv[1]))[:6]:
    if only and tid != only: continue
    n = len(stacks)
    print('\n== thread %d: %d samples = %.1f s of CPU' % (tid, n, n / 1000))
    leafmods = collections.Counter(module(s[0]) for s in stacks if s)
    print('   time by module on top of the stack: ' + ', '.join('%s %.0f%%' % (m, 100 * c / n) for m, c in leafmods.most_common(6)))
    leaves = collections.Counter(name(s[0]) for s in stacks if s and module(s[0]) != 'kernel')
    print('   hottest single addresses: ' + ', '.join('%s %.1f%%' % (a, 100 * c / n) for a, c in leaves.most_common(8)))
    # call tree, root first; kernel frames folded into one
    def fold(s):
        out = []
        for a in reversed(s):
            nm = 'kernel' if a >= 0xffff000000000000 else a
            if out and out[-1] == 'kernel' and nm == 'kernel': continue
            out.append(nm)
        return out
    folded = [fold(s) for s in stacks]
    def walk(group, depth, indent):
        while True:
            c = collections.Counter(s[depth] for s in group if len(s) > depth)
            if not c: return
            big = [(a, k) for a, k in c.most_common() if 100 * k / n >= min_pct]
            if not big: return
            if len(big) == 1 and big[0][1] >= 0.97 * len(group):
                depth += 1; continue   # straight chain: skip to the next branch point
            for a, k in big:
                print('   %s%5.1f%%  %s  (depth %d)' % ('  ' * indent, 100 * k / n, a if a == 'kernel' else name(a), depth))
                walk([s for s in group if len(s) > depth and s[depth] == a], depth + 1, indent + 1)
            return
    walk(folded, 0, 0)
