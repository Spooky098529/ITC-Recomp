#!/bin/bash
# The mods folder of a release's zip (docs/logic-mods.md):
#
#   mods/       the example mods as built, but engine_torque (only code to read)
#   mods/sdk/   what making one takes: the guide as README.md, the headers, their license, the examples' code
#
#   itc_recomp/tools/package_mods.sh <build folder> <zip's folder> [--crlf]
#
# Run from the repo root. --crlf: Windows line endings for the text files. Only the
# files named here go in, so a build folder's own mods and their .cfg files don't.
set -euo pipefail
BUILD=${1:?usage: package_mods.sh <build folder> <zip folder> [--crlf]}
OUT=${2:?usage: package_mods.sh <build folder> <zip folder> [--crlf]}/mods
CRLF=${3:-}
SDK=itc_recomp/mod_sdk
PAGES=https://github.com/Spooky098529/ITC-Recomp/blob/main/docs

mkdir -p "$OUT/sdk"
cp "$SDK/itc_mod.h" "$SDK/itc_mod_structs.h" "$SDK/LICENSE.txt" "$OUT/sdk/"
cp -r "$SDK/examples" "$OUT/sdk/"
# (The guide's links to the other docs, which aren't in the zip.)
sed -E "s#\]\(([a-z_/-]+\.md)#](${PAGES}/\1#g" docs/logic-mods.md > "$OUT/sdk/README.md"

for source in "$SDK"/examples/*/; do
  mod=$(basename "$source")
  [[ "$mod" == engine_torque ]] && continue
  library=$(ls "$BUILD/mods/$mod".{so,dll} 2>/dev/null || true)
  if [[ -z "$library" ]]; then
    echo "package_mods.sh: $mod isn't built in $BUILD/mods" >&2
    exit 1
  fi
  cp "$library" "$source/$mod.toml" "$OUT/"
done

if [[ "$CRLF" == --crlf ]]; then
  find "$OUT" -type f \( -name '*.toml' -o -name '*.md' -o -name '*.txt' -o -name '*.h' -o -name '*.c' \) \
    -exec sed -i 's/$/\r/' {} +
fi
