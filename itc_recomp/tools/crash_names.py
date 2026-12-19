#!/usr/bin/env python3
"""Names the offsets in a Windows crash log's lines with the build's map.

The Windows build's crash logger (src/base/crash_log_win.cpp) writes
"crash: ... at itc.exe+0x470f925" lines; Event Viewer gives "Fault offset:
0x...". The link writes the map beside the executable (itc.map, or
itc-compat.map), which must be the same build's (docs/archived_docs/windows.md, "Crash
logs").

Usage: crash_names.py <map> <log or crash.log, or offsets like 0x470f925>...
"""

import bisect
import re
import sys

LINE = re.compile(r'^ *([0-9a-f]{4}):([0-9a-f]{8}) +(\S+) +([0-9a-f]{16}) +(.*)$')


def load(map_path):
    base = 0x140000000
    symbols = []
    with open(map_path, errors='replace') as f:
        for line in f:
            if 'Preferred load address is' in line:
                base = int(line.split()[-1], 16)
            m = LINE.match(line)
            if m:
                symbols.append((int(m.group(4), 16) - base, m.group(3), m.group(5).strip()))
    symbols.sort()
    return symbols


def name(symbols, offset):
    i = bisect.bisect_right([s[0] for s in symbols], offset) - 1
    if i < 0:
        return '?'
    start, symbol, source = symbols[i]
    return f'{symbol}+0x{offset - start:x} ({source.split(chr(92))[-1][-60:]})'


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    symbols = load(sys.argv[1])
    module = re.compile(r'(itc(?:-compat)?\.exe)\+0x([0-9a-f]+)', re.I)
    for arg in sys.argv[2:]:
        if re.fullmatch(r'(0x)?[0-9a-fA-F]+', arg):
            print(f'{arg}: {name(symbols, int(arg, 16))}')
            continue
        with open(arg, errors='replace') as f:
            for line in f:
                if 'crash:' not in line:
                    continue
                print(module.sub(lambda m: f'{m.group(0)} [{name(symbols, int(m.group(2), 16))}]',
                                 line.rstrip()))


if __name__ == '__main__':
    main()
