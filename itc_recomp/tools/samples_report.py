#!/usr/bin/env python3
"""Reads a --profile_samples file (src/debug/profile_samples.cpp): where each
busy thread's time went, by module, by our functions (named with the build's
map) and by the other modules' exports.

Usage (from the repo root):
  python3 -I itc_recomp/tools/samples_report.py <samples> <map or executable> [options]
    --seconds A-B   only the samples of seconds A to B of the run (inclusive)
    --log <log>     the run's log: lists its fps lines by the samples' second,
                    to find the race's seconds
    --threads N     the N threads with the most samples (default 6)
    --top N         our functions listed a thread (default 40)
    --callers N     with call stacks (version 2 files): the places outside our
                    executable listed with their callers of ours (default 12)

Version 2 files have each sample's call stack: the report adds, per thread,
our functions' inclusive costs (the function and what it called, with the
share of that time spent in each other module) and, for the time spent
outside our executable (the driver, the D3D runtime, ntdll's waits), the
nearest functions of ours that led there.

The map must be the same build's as the executable that wrote the samples
(itc.map for itc.exe, itc-compat.map for itc-compat.exe): see
docs/archived_docs/windows.md, "Sampling on the player's machine". For a Linux run (x86-64
or ARM64), give the executable itself, unstripped (named with llvm-nm).
"""

import argparse
import bisect
import collections
import datetime
import os
import re
import shutil
import struct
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
        self.samples = []  # (second, tid, stack, count); stack: (address, return addresses...)
        self.version = 1
        stacks = {}
        pending = []  # version 2's samples before their stacks are all read
        with open(path, errors='replace') as f:
            for line in f:
                p = line.split()
                if not p or p[0].startswith('#'):
                    continue
                kind = p[0]
                if kind == 's':
                    self.samples.append((int(p[1]), int(p[2]), (int(p[3], 16),), int(p[4])))
                elif kind == 'k':
                    pending.append((int(p[1]), int(p[2]), int(p[3]), int(p[4])))
                elif kind == 'stack':
                    stacks[int(p[1])] = tuple(int(a, 16) for a in p[2:])
                    self.version = 2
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
        for second, tid, stack, count in pending:
            self.samples.append((second, tid, stacks.get(stack, (0,)), count))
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


def load_elf(path):
    """An ELF executable's functions as crash_names.load's (offset from the
    first loaded segment, name, source), named by llvm-nm, demangled."""
    with open(path, 'rb') as f:
        data = f.read(1 << 20)
    phoff, = struct.unpack_from('<Q', data, 0x20)
    phentsize, phnum = struct.unpack_from('<HH', data, 0x36)
    low = min((struct.unpack_from('<Q', data, phoff + i * phentsize + 0x10)[0]
               for i in range(phnum)
               if struct.unpack_from('<I', data, phoff + i * phentsize)[0] == 1), default=0)
    out = subprocess.run(['llvm-nm', '-C', '--defined-only', path],
                         capture_output=True, text=True).stdout
    symbols = []
    for line in out.splitlines():
        p = line.split(' ', 2)
        if len(p) == 3 and p[1] in 'tTwW':
            symbols.append((int(p[0], 16) - low, p[2], ''))
    symbols.sort()
    return symbols


def is_elf(path):
    with open(path, 'rb') as f:
        return f.read(4) == b'\x7fELF'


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
    parser.add_argument('--callers', type=int, default=12)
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

    elf = is_elf(args.map)
    symbols = load_elf(args.map) if elf else crash_names.load(args.map)
    starts = [s[0] for s in symbols]
    exe_size = samples.modules.get(samples.exe, (1 << 32, ''))[0]

    by_thread = collections.Counter()
    ours = collections.defaultdict(collections.Counter)  # tid -> symbol -> count
    modules = collections.defaultdict(collections.Counter)  # tid -> module -> count
    offsets = collections.defaultdict(collections.Counter)  # (tid, module) -> where -> count
    waits = collections.Counter()
    # With stacks: our functions' inclusive counts (each counted once a
    # sample), split by the module the sample was in, and the places outside
    # our executable by the nearest two functions of ours above them.
    inclusive = collections.defaultdict(collections.Counter)  # tid -> symbol -> count
    inclusive_in = collections.defaultdict(collections.Counter)  # (tid, symbol) -> module -> count
    outside = collections.defaultdict(collections.Counter)  # tid -> (module, export) -> count
    outside_by = collections.defaultdict(collections.Counter)  # (tid, (module, export)) -> callers
    depth = collections.Counter()  # tid -> frames, summed
    reached = collections.Counter()  # tid -> samples outside our exe with a frame of ours above

    def ours_at(address):
        if samples.exe <= address < samples.exe + exe_size:
            i = bisect.bisect_right(starts, address - samples.exe) - 1
            return symbols[i][1] if i >= 0 else '?'
        return None

    def module_name(address):
        if samples.exe <= address < samples.exe + exe_size:
            return '(our executable)'
        base, name = samples.module_of(address)
        return name or '(no module)'

    for second, tid, stack, count in samples.samples:
        if not in_range(second):
            continue
        address = stack[0]
        if samples.version >= 2:
            depth[tid] += len(stack) * count
            leaf_module = module_name(address)
            # Return addresses less one: the call, not the instruction after it.
            frames = [ours_at(a if i == 0 else a - 1) for i, a in enumerate(stack)]
            for symbol in set(f for f in frames if f):
                inclusive[tid][symbol] += count
                inclusive_in[(tid, symbol)][leaf_module] += count
            if frames[0] is None:
                base, name = samples.module_of(address)
                where = (samples.export_of(base, address - base) or '?').split('+')[0] if base else '?'
                key = (name or '(no module)', where)
                outside[tid][key] += count
                callers = [f for f in frames if f][:2]
                if callers:
                    reached[tid] += count
                outside_by[(tid, key)][' < '.join(callers) or '(none of ours)'] += count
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
    wanted = {n for tid, _ in top for n, _ in ours[tid].most_common(args.top)}
    wanted |= {n for tid, _ in top for n, _ in inclusive[tid].most_common(args.top)}
    for tid, _ in top:
        for key, _ in outside[tid].most_common(args.callers):
            for chain, _ in outside_by[(tid, key)].most_common(4):
                wanted |= set(chain.split(' < '))
    names = {n: n for n in wanted} if elf else demangle(sorted(wanted))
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
            print(f'  {100 * c / n:5.1f}%  {names.get(symbol, symbol)[:220]}')
        for module, c in modules[tid].most_common():
            if module == '(our executable)' or c / n < 0.02:
                continue
            print(f'  in {module}:')
            for where, k in offsets[(tid, module)].most_common(8):
                print(f'  {100 * k / n:5.1f}%  {where[:220]}')
        if samples.version < 2:
            continue
        print(f'  call stacks: {depth[tid] / n:.1f} frames a sample on average; of the samples '
              f'outside our executable, {100 * reached[tid] / max(1, n - modules[tid]["(our executable)"]):.0f}% '
              f'reach a function of ours')
        print('  our functions, inclusive (with what they called; where that time was spent):')
        for symbol, c in inclusive[tid].most_common(args.top):
            split = inclusive_in[(tid, symbol)]
            parts = ', '.join(f'{m if m != "(our executable)" else "ours"} {100 * k / c:.0f}%'
                              for m, k in split.most_common(4) if k / c >= 0.01)
            print(f'  {100 * c / n:5.1f}%  {names.get(symbol, symbol)[:80]}  [{parts}]')
        print('  outside our executable, by the nearest functions of ours (callee < caller):')
        for key, c in outside[tid].most_common(args.callers):
            print(f'  {100 * c / n:5.1f}%  {key[0]} {key[1]}')
            for chain, k in outside_by[(tid, key)].most_common(4):
                readable = ' < '.join(names.get(x, x)[:60] for x in chain.split(' < '))
                print(f'         {100 * k / c:3.0f}%  {readable[:220]}')


if __name__ == '__main__':
    main()
