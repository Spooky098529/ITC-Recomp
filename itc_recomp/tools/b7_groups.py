#!/usr/bin/env python3
"""B7's groups: which recompiled functions can be made native together
next (docs/archived_docs/loops/b7-loop.md, "Groups"). Reports only; changes nothing.

usage: b7_groups.py [--static] [--cap <lines>] [root ...]
       b7_groups.py --removable [function ...]
  root   a function (sub_XXXXXXXX or its address): the groups in its subtree
         (what it calls, followed down, seen in play and not ours). With no
         root, the whole game: the count of ready groups and the blockers.
  --cap  the size (generated lines) above which a group's migration is
         best split into parts, a hint, not a limit (default 1500)
  --static  the static graph instead of the coverage list
         (static_map.py, docs/archived_docs/loops/static-map.md): every function
         reachable from main counts as running, never seen in play or
         not, and the callees include the indirect ones (address
         constants, vtables and tables read from the image); an ours
         function's callees are what its C++ still reaches in the guest
         (src_edges.py), so a recompiled function only the original of a
         native one called is no longer a callee; the replaced libraries
         count as ours; jump-table cases split off as functions are
         folded into their parents
  --removable  which overridden functions' adapters may go (they become
         Native): every direct caller seen in play is ours. Of the given
         functions, or of every overridden one. Candidates only: the
         callers must also reach the plain C++ directly (not through a
         fallback to the original in play), and nothing may call the
         function indirectly (a vtable or a function pointer: direct calls
         are all this graph has); see "Removing an adapter" in
         docs/archived_docs/loops/b7-loop.md.

Native code is plain C++ without ctx, so it can only call what's already
ours: functions become native from the bottom of the call graph up. For a
function F, its group is F plus the callees only the group calls (seen in
play, not ours), followed down. Callees outside the group that run in play
and aren't ours are its blockers; with none, the group is ready.

  ours      an override in src/ (not Wrapped), or status Native, Merged, Dropped or Lifted;
            the register save and restore helpers count as ours
  callers   only callers seen in play count (a caller that never runs
            doesn't need the callee)
  unseen    callees that never ran in play: native code replaces the whole
            function, so their branches need a decision (port them, or keep
            the recompiled path); listed, not counted as blockers
  indirect  calls through a register (vtables, callbacks): their targets
            aren't in the static graph; the survey reads which run
  imports   kernel imports the group calls directly (mostly the core's
            locks and memory); listed, not counted as blockers

Uses itc_recomp/coverage/seen_in_play.txt (docs/archived_docs/coverage.md), the statuses
in docs/functions/ (check_function_statuses.py's code) and the overrides in
itc_recomp/src. Direct calls only, as in the generated code.
"""

import collections
import importlib.util
import os
import re
import sys

sys.dont_write_bytecode = True  # no __pycache__ from importing the status check

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GENERATED = os.path.join(ROOT, "itc_recomp", "generated", "default")
SEEN = os.path.join(ROOT, "itc_recomp", "coverage", "seen_in_play.txt")
HELPER = re.compile(r"__(save|rest)(gpr|fpr|vmx)")


def load():
    spec = importlib.util.spec_from_file_location(
        "statuses", os.path.join(os.path.dirname(__file__), "check_function_statuses.py"))
    statuses = importlib.util.module_from_spec(spec)
    saved, sys.argv = sys.argv, [sys.argv[0], ROOT]
    spec.loader.exec_module(statuses)
    sys.argv = saved
    overrides = statuses.overrides()
    status = {}
    for _, subs, st in statuses.rows():
        for sub in subs:
            status.setdefault(sub, st)

    calls, lines, indirect, imports = {}, {}, {}, {}
    define = re.compile(r"^DEFINE_REX_FUNC\((\w+)\)")
    ident = re.compile(r"\b([A-Za-z_]\w*)\(")
    imp = re.compile(r"__imp__([A-Za-z]\w+)")
    for name in sorted(os.listdir(GENERATED)):
        if not re.match(r"itc_recomp\.\d+\.cpp$", name):
            continue
        cur = None
        with open(os.path.join(GENERATED, name)) as f:
            for line in f:
                m = define.match(line)
                if m:
                    cur = m.group(1)
                    calls[cur], lines[cur], indirect[cur], imports[cur] = set(), 0, 0, set()
                    continue
                if cur is None or line.lstrip().startswith("//"):
                    continue
                lines[cur] += 1
                if "REX_CALL_INDIRECT_FUNC" in line:
                    indirect[cur] += 1
                for c in ident.findall(line):
                    if c != cur and (c.startswith("sub_") or HELPER.match(c) or c == "xstart"):
                        calls[cur].add(c)
                for m in imp.finditer(line):
                    if not m.group(1).startswith("sub_"):
                        imports[cur].add(m.group(1))
    for f in calls:
        calls[f] &= calls.keys()

    with open(SEEN) as f:
        seen = {f"sub_{int(l, 16):08X}" for l in f if l.strip()} & calls.keys()

    def ours(f):
        if HELPER.match(f):
            return True
        return (f in overrides and status.get(f) != "Wrapped") or \
            status.get(f) in ("Native", "Merged", "Dropped", "Lifted")

    return calls, lines, indirect, imports, seen, ours


def load_static():
    """The same, from static_map.py's graph: what's reachable runs."""
    spec = importlib.util.spec_from_file_location(
        "static_map", os.path.join(os.path.dirname(__file__), "static_map.py"))
    static_map = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(static_map)
    m = static_map.build()
    calls = {f: set(m["callees"][f]) for f in m["nodes"]}
    state = m["state"]

    def ours(f):
        return state.get(f, "ours" if m["ours"](f) else "unported") != "unported"

    return (calls, m["lines"], m["indirect"], m["imports"], set(m["reachable"]), ours,
            m["folded"])


def removable(names):
    calls, lines, indirect, imports, seen, ours = load()
    spec = importlib.util.spec_from_file_location(
        "statuses", os.path.join(os.path.dirname(__file__), "check_function_statuses.py"))
    statuses = importlib.util.module_from_spec(spec)
    saved, sys.argv = sys.argv, [sys.argv[0], ROOT]
    spec.loader.exec_module(statuses)
    sys.argv = saved
    overrides = statuses.overrides()
    status = {}
    for _, subs, st in statuses.rows():
        for sub in subs:
            status.setdefault(sub, st)
    callers = collections.defaultdict(set)
    for f in calls:
        for c in calls[f]:
            callers[c].add(f)

    if not names:
        names = sorted(f for f in overrides if status.get(f) == "Overridden")
    ready, waiting, indirect_only = [], [], []
    for f in names:
        if f not in calls:
            print(f"{f}: not a recompiled function")
            continue
        if f not in overrides or status.get(f) != "Overridden":
            print(f"{f}: not Overridden (status {status.get(f) or 'blank'}"
                  f"{', no override' if f not in overrides else ''})")
            continue
        live = callers[f] & seen
        left = sorted(c for c in live if not ours(c))
        if not live:
            indirect_only.append(f)
        elif left:
            waiting.append((f, left))
        else:
            ready.append((f, sorted(live)))
    print(f"adapters that may go (every direct caller seen in play is ours): {len(ready)}")
    for f, live in ready:
        print(f"  {f}: callers in play {', '.join(live)}")
    print(f"adapters kept: no direct caller seen in play, so reached indirectly "
          f"(a vtable or a function pointer): {len(indirect_only)}")
    if indirect_only:
        print("  " + ", ".join(indirect_only))
    print(f"adapters still needed (a caller in play is recompiled): {len(waiting)}")
    for f, left in waiting[:40]:
        print(f"  {f}: {', '.join(left[:6])}{' ...' if len(left) > 6 else ''}")
    if len(waiting) > 40:
        print(f"  ... and {len(waiting) - 40} more")


def main():
    args = sys.argv[1:]
    if "--removable" in args:
        args.remove("--removable")
        removable([f"sub_{a.upper().removeprefix('SUB_').removeprefix('0X')}" for a in args])
        return
    cap = 1500
    if "--cap" in args:
        i = args.index("--cap")
        cap = int(args[i + 1])
        del args[i:i + 2]
    static = "--static" in args
    if static:
        args.remove("--static")
    roots = []
    for a in args:
        a = a.upper().removeprefix("SUB_").removeprefix("0X")
        roots.append(f"sub_{a}")

    if static:
        calls, lines, indirect, imports, seen, ours, folded = load_static()
        for i, r in enumerate(roots):
            if r in folded:
                print(f"{r}: a jump-table case folded into {folded[r]}")
                roots[i] = folded[r]
        left_label = "reachable from main or the extra roots, not ours or excluded"
        not_run = "not reachable from main or the extra roots"
    else:
        calls, lines, indirect, imports, seen, ours = load()
        left_label = "seen in play, not ours"
        not_run = "never ran in play"
    open_ = {f for f in seen if not ours(f)}  # what's left: ran, not ours
    callers = collections.defaultdict(set)
    for f in seen:
        for c in calls[f]:
            callers[c].add(f)

    group_of = {}

    def group(f):
        if f in group_of:
            return group_of[f]
        g = {f}
        changed = True
        while changed:
            changed = False
            for m in list(g):
                for c in calls[m]:
                    if c in open_ and c not in g and callers[c] <= g:
                        g.add(c)
                        changed = True
        outside = {c for m in g for c in calls[m] if c in open_ and c not in g}
        unseen = {c for m in g for c in calls[m]
                  if c not in seen and not ours(c) and c not in g}
        info = {
            "members": g,
            "blockers": outside,
            "unseen": unseen,
            "lines": sum(lines[m] for m in g),
            "indirect": sum(indirect[m] for m in g),
            "imports": set().union(*(imports[m] for m in g)),
        }
        group_of[f] = info
        return info

    def describe(f, info):
        flags = []
        if info["lines"] > cap:
            flags.append(f"over {cap} lines: split the migration")
        if info["indirect"]:
            flags.append(f"{info['indirect']} indirect calls")
        if info["unseen"]:
            flags.append(f"{len(info['unseen'])} unseen callees")
        if info["imports"]:
            flags.append("imports " + ", ".join(sorted(info["imports"])))
        others = sorted(info["members"] - {f})
        return (f"{f}: {len(info['members'])} functions, {info['lines']} lines"
                + (f" ({', '.join(others)})" if others else "")
                + (f"; {'; '.join(flags)}" if flags else ""))

    if not roots:
        ready = [f for f in open_ if not group(f)["blockers"]]
        blocking = collections.Counter(c for f in open_ for c in group(f)["blockers"])
        print(f"functions left ({left_label}): {len(open_)}")
        print(f"ready groups (no blockers): {len(ready)}, "
              f"{sum(1 for f in ready if group(f)['lines'] <= cap)} of {cap} lines or fewer")
        print("\nblockers holding the most groups back:")
        for c, n in blocking.most_common(15):
            print(f"  {c}: {n} groups wait on it; its own group: "
                  + describe(c, group(c)).split(": ", 1)[1])
        return

    for r in roots:
        if r not in calls:
            print(f"{r}: not a recompiled function")
            continue
        if r not in seen:
            print(f"{r}: {not_run}")
            continue
        if ours(r):
            print(f"{r}: already ours")
            continue
        subtree, stack = set(), [r]
        while stack:
            f = stack.pop()
            if f in subtree:
                continue
            subtree.add(f)
            stack.extend(c for c in calls[f] if c in open_ and c not in subtree)
        info = group(r)
        print(f"root {describe(r, info)}")
        print(f"  {'ready' if not info['blockers'] else 'blocked by ' + str(len(info['blockers']))}; "
              f"its subtree: {len(subtree)} functions left, "
              f"{sum(lines[f] for f in subtree)} lines")
        # The ready groups under it, largest first, not counting a group
        # inside another ready one.
        ready = [f for f in subtree if not group(f)["blockers"]]
        inside = set()
        for f in ready:
            inside |= group(f)["members"] - {f}
        top = sorted((f for f in ready if f not in inside),
                     key=lambda f: -group(f)["lines"])
        print(f"  ready groups under it: {len(top)}")
        for f in top[:20]:
            print(f"    {describe(f, group(f))}")
        if len(top) > 20:
            print(f"    ... and {len(top) - 20} more")
        blocking = collections.Counter(c for f in subtree for c in group(f)["blockers"])
        if blocking:
            print("  blockers under it, by groups waiting:")
            for c, n in blocking.most_common(10):
                print(f"    {c}: {n}")


if __name__ == "__main__":
    main()
