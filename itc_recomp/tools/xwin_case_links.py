#!/usr/bin/env python3
"""Add symlinks to xwin's Windows SDK for names used with another case.

Windows' filesystem ignores case, so code includes e.g. <ObjBase.h> while the
SDK ships objbase.h. xwin adds links for the spellings it knows; this adds
the ones the SDK and our code use that it missed: headers our code includes,
and libraries the CRT's and the SDK's own libraries name (the static C++
runtime asks for "Advapi32", the SDK has advapi32.lib).

Usage: xwin_case_links.py <xwin output dir> <source dir>...
"""

import os
import re
import sys

INCLUDE = re.compile(rb'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)
SOURCE_EXTS = ('.h', '.hpp', '.hh', '.inl', '.c', '.cc', '.cpp', '.cxx', '.m', '.rc')


def include_dirs(xwin):
    """Every directory under the CRT's and the SDK's include directories."""
    dirs = []
    for root, subdirs, _ in os.walk(xwin):
        if os.path.basename(root).lower() == 'include':
            for inner, _, _ in os.walk(root):
                dirs.append(inner)
            subdirs[:] = []
    return dirs


def wanted_includes(source_dirs):
    """Flat names included by the sources, less the sources' own headers."""
    names = set()
    own = set()
    for top in source_dirs:
        for root, _, files in os.walk(top):
            own.update(files)
            for name in files:
                if not name.endswith(SOURCE_EXTS):
                    continue
                try:
                    with open(os.path.join(root, name), 'rb') as f:
                        text = f.read()
                except OSError:
                    continue
                for m in INCLUDE.finditer(text):
                    names.add(m.group(1).decode('utf-8', 'replace').replace('\\', '/'))
    return {n for n in names if '/' not in n and n not in own}


DEFAULTLIB = re.compile(rb'[/-]DEFAULTLIB:"?([A-Za-z0-9_.]+)', re.I)


def library_links(xwin):
    """Links for the libraries the .lib files name with another case."""
    lib_dirs = []
    for root, _, files in os.walk(xwin):
        if any(f.lower().endswith('.lib') for f in files):
            lib_dirs.append(root)
    listings = {d: {n.lower(): n for n in os.listdir(d)} for d in lib_dirs}
    wanted = set()
    for d in lib_dirs:
        for name in os.listdir(d):
            path = os.path.join(d, name)
            if not name.lower().endswith('.lib') or os.path.islink(path):
                continue
            with open(path, 'rb') as f:
                for m in DEFAULTLIB.finditer(f.read()):
                    lib = m.group(1).decode()
                    wanted.add(lib if lib.lower().endswith('.lib') else lib + '.lib')
    added = 0
    for lib in sorted(wanted):
        for d in lib_dirs:
            real = listings[d].get(lib.lower())
            if real and not os.path.lexists(os.path.join(d, lib)):
                os.symlink(real, os.path.join(d, lib))
                print(f'{d}/{lib} -> {real}')
                added += 1
    return added


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    dirs = include_dirs(sys.argv[1])
    # Lower-cased file name -> real file name, per include directory.
    listings = {d: {n.lower(): n for n in os.listdir(d)} for d in dirs}
    added = 0
    for include in sorted(wanted_includes(sys.argv[2:])):
        for d in dirs:
            if os.path.lexists(os.path.join(d, include)):
                break
        else:
            for d in dirs:
                real = listings[d].get(include.lower())
                if real:
                    os.symlink(real, os.path.join(d, include))
                    print(f'{d}/{include} -> {real}')
                    added += 1
                    break
    added += library_links(sys.argv[1])
    print(f'{added} links added')


if __name__ == '__main__':
    main()
