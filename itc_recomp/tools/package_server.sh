#!/bin/bash
# The zip of itc-server, the multiplayer server: the program, stripped, the guide to
# hosting one, and the licenses. For CI (build-server.yml) and test builds.
#
#   itc_recomp/tools/package_server.sh <build dir> <output folder> <name>
#
# Makes <output folder>/<name>/ and <name>.zip beside it. Run from the repo root,
# with the Monocypher submodule.
set -euo pipefail
B=${1:?usage: package_server.sh <build dir> <output folder> <name>}
OUT=${2:?an output folder}/${3:?a name}

rm -rf "$OUT" "$OUT.zip"
mkdir -p "$OUT/licenses"
strip --strip-all -o "$OUT/itc-server" "$B/itc-server"
# Without the part on building it, whose links lead into the repo.
sed '/^## Building it/,$d' docs/multiplayer-server.md > "$OUT/multiplayer-server.md"

cp itc_recomp/thirdparty/Monocypher/LICENCE.md "$OUT/licenses/Monocypher.txt"
cat > "$OUT/licenses/README.txt" <<'END'
The libraries built into itc-server.

Monocypher
  Its license is in Monocypher.txt.

SQLite
  In the public domain: https://sqlite.org/copyright.html

The GNU C++ library (libstdc++ and libgcc)
  Under the GPL version 3 with the GCC Runtime Library Exception, which lets
  programs built with them have any license.
END

# Only what every Linux has: the C library and what comes with it.
if ldd "$OUT/itc-server" | grep -vE 'linux-vdso|ld-linux|lib(c|m|pthread|dl|rt)\.so'; then
  echo "package_server.sh: itc-server needs the libraries above" >&2
  exit 1
fi
(cd "$OUT" && python3 -I -m zipfile -c "../$(basename "$OUT").zip" itc-server multiplayer-server.md licenses)
