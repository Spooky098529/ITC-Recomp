#!/usr/bin/env python3
"""Adds what's new in mod_sdk/itc_mod.h to src/mods/api_lock.inc.

    itc_recomp/tools/mod_api_lock.py

The lock is a static_assert for every part of the mod API that a compiled mod relies on:
where each of the api's functions and each struct's fields are, and the replaceable
functions' types. The game includes it, so a change that would break mods built for an
earlier version doesn't compile (docs/logic-mods.md, "Keeping old mods working").

It only adds lines: one that no longer holds stays, and the header is what needs fixing.
Lines are removed by hand, with ITC_MOD_API_OLDEST raised. Needs clang++.
"""

import pathlib
import re
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
SDK = ROOT / "mod_sdk"
LOCK = ROOT / "src" / "mods" / "api_lock.inc"
HEAD = """// The mod API as compiled mods know it: written by itc_recomp/tools/mod_api_lock.py,
// which only adds to it. A line that fails means a change to mod_sdk/ that breaks mods
// already built: put the header back, and add what's new under another name or at the
// end (docs/logic-mods.md, "Keeping old mods working").
"""


def without_comments(text):
    return re.sub(r"/\*.*?\*/", " ", text, flags=re.S).replace("\\\n", " ")


def main():
    text = without_comments((SDK / "itc_mod_structs.h").read_text())
    text += without_comments((SDK / "itc_mod.h").read_text())
    lines = []

    functions = re.search(r"#define ITC_MOD_FUNCTIONS\(X\)(.*?)\n", text, re.S).group(1)
    for returns, name, parameters in re.findall(r"X\((\w+), (\w+),\s*(\([^)]*\)),", functions):
        lines.append(f"static_assert(std::is_same_v<ItcFn_{name}, {returns} (*){parameters}>);")

    # The api's members with their types.
    api = re.search(r"struct ItcModApi \{(.*?)\n\};", text, re.S).group(1)
    members = [" ".join(m.split()) for m in api.split(";") if m.strip()]
    fields = []  # (struct, member)
    for member in members:
        pointer = re.match(r"(.*?)\(\*(\w+)\)(\(.*\))$", member)
        if pointer:
            returns, name, parameters = pointer.groups()
            lines.append(f"static_assert(std::is_same_v<decltype(ItcModApi::{name}), "
                         f"{returns.strip()} (*){parameters}>);")
        else:
            name = member.split()[-1]
        fields.append(("ItcModApi", name))

    sizes = []
    for body, name in re.findall(r"typedef struct \w+ \{(.*?)\}\s*(\w+);", text, re.S):
        sizes.append(name)
        for member in body.split(";"):
            if not member.strip():
                continue
            field = re.search(r"(\w+)\s*(\[[^\]]*\]\s*)*$", member.strip()).group(1)
            # (One not worked out yet can still get a name: its place is held by the others.)
            if not field.startswith(("pad_", "unknown_")):
                fields.append((name, field))
    values = re.findall(r"\b(ITC_PAD_\w+) =", text)
    values += re.findall(r"#define (ITC_MOST_\w+|ITC_CAR_SPEC_\w+) ", text)

    # The compiler's own numbers.
    with tempfile.TemporaryDirectory() as folder:
        source = pathlib.Path(folder) / "lock.cpp"
        program = pathlib.Path(folder) / "lock"
        prints = [f'  std::printf("static_assert(offsetof({s}, {f}) == %zu && sizeof({s}::{f}) == %zu);\\n", '
                  f"offsetof({s}, {f}), sizeof({s}::{f}));" for s, f in fields]
        prints += [f'  std::printf("static_assert(sizeof({s}) == %zu);\\n", sizeof({s}));' for s in sizes]
        prints += [f'  std::printf("static_assert({v} == %d);\\n", int({v}));' for v in values]
        source.write_text('#include <cstddef>\n#include <cstdio>\n#include "itc_mod.h"\nint main() {\n'
                          + "\n".join(prints) + "\n}\n")
        subprocess.run(["clang++", "-std=c++20", f"-I{SDK}", str(source), "-o", str(program)], check=True)
        lines += subprocess.run([str(program)], check=True, capture_output=True, text=True).stdout.splitlines()

    kept = LOCK.read_text().splitlines() if LOCK.exists() else HEAD.splitlines()
    known = set(kept)
    # What a line is about: one about the same thing that says otherwise isn't added.
    about = lambda line: re.split(r" == |, (?=[\w ]+\(\*\))", line)[0]
    subjects = {about(line) for line in kept}
    added = [line for line in lines if line not in known and about(line) not in subjects]
    changed = [line for line in lines if line not in known and about(line) in subjects]
    LOCK.write_text("\n".join(kept + added) + "\n")
    print(f"{len(added)} added, {len(kept) + len(added)} lines")
    for line in changed:
        print(f"changed, and so broken: {line}")
    raise SystemExit(1 if changed else 0)


if __name__ == "__main__":
    main()
