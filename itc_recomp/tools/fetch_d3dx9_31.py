#!/usr/bin/env python3
"""Fetch d3dx9_31.dll (October 2006), the last HLSL compiler that targets
ps_1_1, for tools/ff_shaders.py. A build-time tool only, run under Wine: nothing
ships it.

It's in Microsoft's June 2010 DirectX redistributable (100 MB), checked against
the SHA-256 pinned here and unpacked with cabextract; so is the DLL (x64).

Usage: fetch_d3dx9_31.py [redistributable already downloaded]
Writes itc_recomp/out/tools/d3dx9_31.dll.
"""

import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import urllib.request

URL = ("https://download.microsoft.com/download/8/4/A/84A35BF1-DAFE-4AE8-82AF-AD2AE20B6B14/"
       "directx_Jun2010_redist.exe")
REDIST_SHA256 = "053f76dcbb28802e23341b6a787e3b0791c0fa5c8d4d011b1044172dbf89c73b"
DLL_SHA256 = "84167b7df7e97c63f0cc15c1d272cdc7bba942f6f36a8801aec9840825891d0d"
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "out", "tools")


def sha256(path):
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def main():
    with tempfile.TemporaryDirectory() as tmp:
        redist = sys.argv[1] if len(sys.argv) > 1 else os.path.join(tmp, "redist.exe")
        if len(sys.argv) <= 1:
            with urllib.request.urlopen(URL) as response, open(redist, "wb") as out:
                shutil.copyfileobj(response, out)
        if sha256(redist) != REDIST_SHA256:
            sys.exit("the redistributable isn't the pinned one")
        subprocess.run(["cabextract", "-q", "-d", tmp, "-F", "OCT2006_d3dx9_31_x64.cab", redist],
                       check=True)
        subprocess.run(["cabextract", "-q", "-d", tmp, "-F", "d3dx9_31.dll",
                        os.path.join(tmp, "OCT2006_d3dx9_31_x64.cab")], check=True)
        dll = os.path.join(tmp, "d3dx9_31.dll")
        if sha256(dll) != DLL_SHA256:
            sys.exit("d3dx9_31.dll isn't the pinned one")
        os.makedirs(OUT, exist_ok=True)
        shutil.copyfile(dll, os.path.join(OUT, "d3dx9_31.dll"))
    print("out/tools/d3dx9_31.dll")


if __name__ == "__main__":
    main()
