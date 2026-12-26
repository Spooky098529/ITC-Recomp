#!/bin/bash
# The mods folder of a release's zip (docs/logic-mods.md):
#
#   mods/       the example mods as built, but engine_torque (only code to read)
#   mods/sdk/   what making one takes: the guides (README.md for code, file-mods.md), the headers, the textures' script, their license, the examples' code
#
#   itc_recomp/tools/package_mods.sh <build folder> <zip's folder> [--crlf]
#
# Run from the repo root. --crlf: Windows line endings for the text files. Only the
# files named here go in, so a build folder's own mods and the options files don't.
set -euo pipefail
BUILD=${1:?usage: package_mods.sh <build folder> <zip folder> [--crlf]}
OUT=${2:?usage: package_mods.sh <build folder> <zip folder> [--crlf]}/mods
CRLF=${3:-}
SDK=itc_recomp/mod_sdk
PAGES=https://github.com/Spooky098529/ITC-Recomp/blob/main/docs

mkdir -p "$OUT/sdk"
cp "$SDK/itc_mod.h" "$SDK/itc_mod_structs.h" "$SDK/LICENSE.txt" "$SDK/textures.py" "$OUT/sdk/"
cp -r "$SDK/examples" "$OUT/sdk/"
# (The guide's links to the other docs, which aren't in the zip.)
guide() {
  sed -E -e "s#\]\(([a-z_/-]+\.md)#](${PAGES}/\1#g" -e "s#${PAGES}/logic-mods\.md#README.md#g" \
    -e "s#${PAGES}/file-mods\.md#file-mods.md#g" "docs/$1"
}
guide logic-mods.md > "$OUT/sdk/README.md"
guide file-mods.md > "$OUT/sdk/file-mods.md"

for source in "$SDK"/examples/*/; do
  mod=$(basename "$source")
  [[ "$mod" == engine_torque ]] && continue
  library=$(ls "$BUILD/mods/$mod/$mod".{so,dll} 2>/dev/null || true)
  if [[ -z "$library" ]]; then
    echo "package_mods.sh: $mod isn't built in $BUILD/mods" >&2
    exit 1
  fi
  mkdir -p "$OUT/$mod"
  cp "$library" "$source/MOD.xml" "$OUT/$mod/"
done

if [[ "$CRLF" == --crlf ]]; then
  find "$OUT" -type f \( -name '*.xml' -o -name '*.md' -o -name '*.txt' -o -name '*.h' -o -name '*.c' \) \
    -exec sed -i 's/$/\r/' {} +
fi
