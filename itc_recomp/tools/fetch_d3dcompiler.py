#!/usr/bin/env python3
"""Fetch the D3D shader compiler (d3dcompiler_47.dll) the Windows zip ships.

The D3D11 backend compiles its HLSL at run time with D3DCompile. Windows 10
and later have d3dcompiler_47.dll; Windows 7 has it only with an update
(KB4019990), so the zip carries the Windows SDK's 64-bit copy (Microsoft's
license allows shipping it with the program). It imports only Windows 7's
own functions (its C runtime is linked in).

It's taken from the same Visual Studio manifest xwin reads: the Windows SDK
package's CAB holding it, checked against the manifest's SHA-256, unpacked
with 7z, and the DLL checked against the SHA-256 pinned here (10.0.26100.9457,
x64). If Microsoft moves or replaces it, this stops and says so: find the
new CAB with the package's MSIs (the one naming d3dcompiler_47.dll is
"Windows SDK for Windows Store Apps Tools"), and pin the new copy.

Usage: fetch_d3dcompiler.py <output dir>
"""

import hashlib
import json
import os
import subprocess
import sys
import tempfile
import urllib.request

CHANNEL = 'https://aka.ms/vs/17/release/channel'
PACKAGE = 'Win11SDK_10.0.26100'
CAB = '61d57a7a82309cd161a854a6f4619e52.cab'
MEMBER = 'fil3585cb2ea5db13cc0838f8d06b5c9679'  # its x64 d3dcompiler_47.dll
SHA256 = '1da540a0ddbc54de4142570c8ec4a4566ef610fce72c181efb55a9332c480790'


def fetch(url):
    with urllib.request.urlopen(url) as response:
        return response.read()


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = sys.argv[1]

    channel = json.loads(fetch(CHANNEL))
    manifest_item = next(i for i in channel['channelItems']
                         if i['id'] == 'Microsoft.VisualStudio.Manifests.VisualStudio')
    manifest = json.loads(fetch(manifest_item['payloads'][0]['url']))
    package = next((p for p in manifest['packages'] if p['id'] == PACKAGE), None)
    if package is None:
        sys.exit(f'no package {PACKAGE} in the Visual Studio manifest')
    payload = next((p for p in package['payloads']
                    if p['fileName'].replace('\\', '/').split('/')[-1] == CAB), None)
    if payload is None:
        sys.exit(f'{PACKAGE} has no {CAB}: the compiler moved (see this script\'s notes)')

    data = fetch(payload['url'])
    if hashlib.sha256(data).hexdigest().lower() != payload['sha256'].lower():
        sys.exit(f'{CAB}: SHA-256 mismatch with the manifest')
    with tempfile.TemporaryDirectory() as tmp:
        cab = os.path.join(tmp, CAB)
        with open(cab, 'wb') as f:
            f.write(data)
        subprocess.run(['7z', 'e', '-y', f'-o{tmp}', cab, MEMBER], check=True,
                       stdout=subprocess.DEVNULL)
        with open(os.path.join(tmp, MEMBER), 'rb') as f:
            dll = f.read()
    if hashlib.sha256(dll).hexdigest() != SHA256:
        sys.exit(f'{MEMBER} in {CAB} isn\'t the pinned d3dcompiler_47.dll')
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'd3dcompiler_47.dll'), 'wb') as f:
        f.write(dll)
    print(f'd3dcompiler_47.dll (10.0.26100.9457, {PACKAGE})')


if __name__ == '__main__':
    main()
