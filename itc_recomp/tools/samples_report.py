#!/usr/bin/env python3
"""Reads a --profile_samples file (src/debug/profile_samples.cpp): where each
busy thread's time went, by module, by our functions (named with the build's
map) and by the other modules' exports.

Usage (from the repo root):
  python3 -I itc_recomp/tools/samples_report.py <samples> <map> [options]
    --seconds A-B   only the samples of seconds A to B of the run (inclusive)
    --log <log>     the run's log: lists its fps lines by the samples' second,
                    to find the race's seconds
    --threads N     the N threads with the most samples (default 6)
    --top N         our functions listed a thread (default 40)

The map must be the same build's as the executable that wrote the samples
(itc.map for itc.exe, itc-compat.map for itc-compat.exe): see
docs/windows.md, "Sampling on the player's machine".
"""

import argparse
import bisect
import collections
import datetime
import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import crash_names  # noqa: E402

# ntdll's (and win32u's) calls a thread sits in while it waits: a sample on
# their return is a thread waiting in the kernel, not running.
WAIT = re.compile(r'Wait|Delay|Yield|RemoveIoCompletion|AlertByThreadId|KeyedEvent|'
                  r'ReplyWaitReceive|SignalAndWait|NtGdiDdDDI.*Wait', re.I)
WAIT_MODULES = ('ntdll.dll', 'win32u.dll', 'gdi32.dll')


class Samples:
    def __init__(self, path):
        self.start = None
        self.rate = 0
        self.exe = 0
        self.modules = {}  # base -> (size, name)
        self.exports = collections.defaultdict(list)  # base -> [(rva, name)]
        self.threads = {}  # tid -> name
        self.ticks = collections.Counter()  # second -> sampling rounds
        self.cpu = collections.defaultdict(collections.Counter)  # tid -> second -> us
        self.samples = []  # (second, tid, address, count)
        with open(path, errors='replace') as f:
            for line in f:
                p = line.split()
                if not p or p[0].startswith('#'):
                    continue
                kind = p[0]
                if kind == 's':
                    self.samples.append((int(p[1]), int(p[2]), int(p[3], 16), int(p[4])))
                elif kind == 'cpu':
                    self.cpu[int(p[2])][int(p[1])] += int(p[3])
                elif kind == 'second':
                    self.ticks[int(p[1])] += int(p[3])
                elif kind == 'export':
                    self.exports[int(p[1], 16)].append((int(p[2], 16), ' '.join(p[3:])))
                elif kind == 'module':
                    self.modules[int(p[1], 16)] = (int(p[2], 16), ' '.join(p[3:]))
                elif kind == 'thread':
                    tid = int(p[1])
                    if len(p) > 2 or tid not in self.threads:
                        self.threads[tid] = ' '.join(p[2:])
                elif kind == 'start':
                    self.start = datetime.datetime.strptime(' '.join(p[1:3]),
                                                            '%Y-%m-%d %H:%M:%S.%f')
                elif kind == 'rate':
                    self.rate = int(p[1])
                elif kind == 'exe':
                    self.exe = int(p[1], 16)
        for base in self.exports:
            self.exports[base].sort()
        self.bases = sorted(self.modules)

    def module_of(self, address):
        i = bisect.bisect_right(self.bases, address) - 1
        if i >= 0:
            base = self.bases[i]
            size, name = self.modules[base]
            if address < base + size:
                return base, name
        return None, None

    def export_of(self, base, rva):
        exports = self.exports.get(base)
        if not exports:
            return None
        i = bisect.bisect_right(exports, (rva, '\uffff')) - 1
        if i < 0 or rva - exports[i][0] > 0x10000:
            return None
        return f'{exports[i][1]}+0x{rva - exports[i][0]:x}'


def demangle(names):
    """MSVC names made readable by llvm-undname where there is one, the
    parameter lists left out."""
    tool = shutil.which('llvm-undname')
    if not tool or not names:
        return {n: n for n in names}
    out = subprocess.run([tool, '--no-calling-convention', '--no-return-type',
                          '--no-access-specifier', '--no-member-type', '--no-variable-type'],
                         input='\n'.join(names) + '\n', capture_output=True, text=True).stdout
    # For each name: the name, its demangled form (empty where it isn't a
    # mangled name) and a blank line.
    result = {}
    lines = out.splitlines()
    at = 0
    for name in names:
        while at < len(lines) and lines[at] != name:
            at += 1
        if at + 1 >= len(lines):
            break
        readable = lines[at + 1].strip() or name
        at += 2
        cut = readable.find('(')
        if cut > 0 and 'operator()' not in readable[:cut + 2]:
            readable = readable[:cut]
        result[name] = readable
    for n in names:
        result.setdefault(n, n)
    return result


def list_fps(samples, log_path):
    line_time = re.compile(r'^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3})\].*?\] (fps \d+ ticks/s \d+.*)$')
    print('the log\'s fps lines by second of the samples:')
    with open(log_path, errors='replace') as f:
        for line in f:
            m = line_time.match(line.rstrip())
            if not m or not samples.start:
                continue
            t = datetime.datetime.strptime(m.group(1), '%Y-%m-%d %H:%M:%S.%f')
            second = (t - samples.start).total_seconds()
            if second >= 0:
                print(f'  second {second:6.1f}: {m.group(2)}')
    print()


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('samples')
    parser.add_argument('map')
    parser.add_argument('--seconds')
    parser.add_argument('--log')
    parser.add_argument('--threads', type=int, default=6)
    parser.add_argument('--top', type=int, default=40)
    args = parser.parse_args()

    samples = Samples(args.samples)
    if args.log:
        list_fps(samples, args.log)
    first, last = 0, 1 << 30
    if args.seconds:
        a, _, b = args.seconds.partition('-')
        first, last = int(a), int(b or a)
    in_range = lambda s: first <= s <= last  # noqa: E731
    seconds = [s for s in samples.ticks if in_range(s)]
    rounds = sum(samples.ticks[s] for s in seconds)
    if not seconds:
        sys.exit('no samples in those seconds')
    span = f'seconds {min(seconds)}-{max(seconds)}'
    print(f'{span} ({len(seconds)} s), {rounds} sampling rounds '
          f'({rounds / len(seconds):.0f} a second, {samples.rate} asked for)')

    symbols = crash_names.load(args.map)
    starts = [s[0] for s in symbols]
    exe_size = samples.modules.get(samples.exe, (1 << 32, ''))[0]

    by_thread = collections.Counter()
    ours = collections.defaultdict(collections.Counter)  # tid -> symbol -> count
    modules = collections.defaultdict(collections.Counter)  # tid -> module -> count
    offsets = collections.defaultdict(collections.Counter)  # (tid, module) -> where -> count
    waits = collections.Counter()
    for second, tid, address, count in samples.samples:
        if not in_range(second):
            continue
        by_thread[tid] += count
        if samples.exe <= address < samples.exe + exe_size:
            modules[tid]['(our executable)'] += count
            i = bisect.bisect_right(starts, address - samples.exe) - 1
            ours[tid][symbols[i][1] if i >= 0 else '?'] += count
            continue
        base, name = samples.module_of(address)
        if base is None:
            modules[tid]['(no module)'] += count
            offsets[(tid, '(no module)')][f'0x{address:x}'] += count
            continue
        where = samples.export_of(base, address - base) or f'+0x{address - base:x}'
        modules[tid][name] += count
        offsets[(tid, name)][where] += count
        if name.lower() in WAIT_MODULES and WAIT.search(where):
            waits[tid] += count

    top = by_thread.most_common(args.threads)
    names = demangle(sorted({n for tid, _ in top for n, _ in ours[tid].most_common(args.top)}))
    print(f'samples, all threads: {sum(by_thread.values())}')
    for tid, n in top:
        cpu = sum(us for s, us in samples.cpu[tid].items() if in_range(s))
        name = samples.threads.get(tid) or '(no name)'
        print(f'\n== thread {tid} [t{tid}] {name}: {n} samples, sampled in '
              f'{100 * n / rounds:.0f}% of rounds, CPU {100 * cpu / 1e6 / len(seconds):.0f}% '
              f'of a core, waiting in {100 * waits[tid] / n:.1f}% of its samples')
        for module, c in modules[tid].most_common():
            if c / n >= 0.005:
                print(f'  {100 * c / n:5.1f}%  {module}')
        print('  our functions:')
        for symbol, c in ours[tid].most_common(args.top):
            print(f'  {100 * c / n:5.1f}%  {names.get(symbol, symbol)[:105]}')
        for module, c in modules[tid].most_common():
            if module == '(our executable)' or c / n < 0.02:
                continue
            print(f'  in {module}:')
            for where, k in offsets[(tid, module)].most_common(8):
                print(f'  {100 * k / n:5.1f}%  {where[:105]}')


if __name__ == '__main__':
    main()
