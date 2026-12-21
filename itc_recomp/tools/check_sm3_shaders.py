#!/usr/bin/env python3
"""Compiles every shader in src/native/d3d9_shaders/ as shader model 3 (vs_3_0
or ps_3_0) with D3DCompile under Wine, through tools/hlsl_check (build it
first with its build.sh; Microsoft's d3dcompiler_47.dll goes in the prefix,
see tools/fetch_d3dcompiler.py).

A shader's stage comes from its name: "_ps" or "_frag" is a pixel shader,
anything else a vertex shader. Prints the failures with the compiler's
messages and a count; exits 1 if any failed.

  itc_recomp/tools/check_sm3_shaders.py [name-substring...]

Run from anywhere; WINEPREFIX defaults to itc_recomp/out/wineprefix.
"""

import glob
import os
import re
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SHADERS = os.path.join(REPO, "itc_recomp", "src", "native", "d3d9_shaders")
EXE = os.path.join(REPO, "itc_recomp", "out", "tools", "hlsl_check.exe")


def shaders():
    """(name, text) for every shader literal in the headers."""
    for path in sorted(glob.glob(os.path.join(SHADERS, "*.h"))):
        text = open(path).read()
        for name, body in re.findall(r'inline constexpr char (\w+)\[\] = R"hlsl\((.*?)\)hlsl"',
                                     text, re.S):
            yield name, body


def profile(name):
    return "ps_3_0" if re.search(r"_ps(_|$)|_frag", name) else "vs_3_0"


def main():
    if not os.path.exists(EXE):
        raise SystemExit("build tools/hlsl_check first (its build.sh)")
    wanted = sys.argv[1:]
    env = dict(os.environ, WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=")
    env.setdefault("WINEPREFIX", os.path.join(REPO, "itc_recomp", "out", "wineprefix"))
    with tempfile.TemporaryDirectory() as folder:
        jobs = []
        for name, body in shaders():
            if wanted and not any(w in name for w in wanted):
                continue
            path = os.path.join(folder, name + ".hlsl")
            with open(path, "w") as out:
                out.write(body)
            jobs.append("%s:Z:%s" % (profile(name), path.replace("/", "\\")))
        if not jobs:
            raise SystemExit("no shaders matched")
        result = subprocess.run(["wine", EXE] + jobs, env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True)
    output = result.stdout.replace(folder.replace("/", "\\"), "").replace("Z:\\", "")
    print(output.strip())
    return result.returncode


if __name__ == "__main__":
    sys.exit(main())
