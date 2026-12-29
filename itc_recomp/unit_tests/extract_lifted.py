#!/usr/bin/env python3
"""Copies functions of a lifted batch (src/lifted/batch_*.cpp) into a file of
their own, for unit tests: a whole batch reaches too much of the game to link.

  extract_lifted.py <batch.cpp> <out.cpp> <function>...

The functions are copied as they are, but their 32-bit loads and stores go
through unit_tests/traced_memory.h, so a test can act between any two of them.
Run by CMakeLists.txt at every build where the batch changed.
"""

import re
import sys


def main():
    batch, out, names = sys.argv[1], sys.argv[2], sys.argv[3:]
    text = open(batch, encoding="utf-8").read()
    args = re.search(r"^#define LIFTED_ARGS\(.*?[^\\]\n", text, re.S | re.M)
    if not args:
        sys.exit(f"extract_lifted.py: no LIFTED_ARGS in {batch}")
    parts = []
    for name in names:
        found = re.findall(rf"^[\w:]+ {name}\([^;{{]*\) \{{\n.*?^\}}\n", text, re.S | re.M)
        if len(found) != 1:
            sys.exit(f"extract_lifted.py: {len(found)} definitions of {name} in {batch}")
        parts.append(found[0])
    includes = "\n".join(re.findall(r'^#include "(?:lifted|schema)/.*$', text, re.M))
    with open(out, "w", encoding="utf-8") as f:
        f.write("// Written by unit_tests/extract_lifted.py. Don't edit it.\n\n"
                f"{includes}\n\n#include \"base/log.h\"\n#include \"unit_tests/traced_memory.h\"\n\n"
                "#define LoadU32 TracedLoadU32\n#define StoreU32 TracedStoreU32\n\n"
                f"{args.group(0)}\nnamespace lifted {{\n\n" + "\n".join(parts) +
                "\n}  // namespace lifted\n")


main()
