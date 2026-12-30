#!/bin/bash
# The licenses folder of a release's zip: the texts of the libraries built into the
# game, and README.txt, which names them and says where FFmpeg's source is (LGPL).
#
#   itc_recomp/tools/package_licenses.sh <zip's folder> [--basic] [--crlf]
#
# A library added to the game goes in here too. Run from the repo root, with the submodules. --basic: the compat and XP builds, which
# don't have FidelityFX, Dear ImGui and OpenXR. --crlf: Windows line endings.
set -euo pipefail
OUT=${1:?usage: package_licenses.sh <zip folder> [--basic] [--crlf]}/licenses
shift
BASIC= CRLF=
for option in "$@"; do
  case "$option" in
    --basic) BASIC=1 ;;
    --crlf) CRLF=1 ;;
    *) echo "package_licenses.sh: unknown option $option" >&2; exit 1 ;;
  esac
done
T=itc_recomp/thirdparty
FFMPEG=$(git rev-parse HEAD:$T/FFmpeg)
SOURCE=$(git rev-parse HEAD)

mkdir -p "$OUT"
cp $T/FFmpeg/COPYING.LGPLv2.1 "$OUT/FFmpeg.txt"
cp itc_recomp/licenses/ReXGlue.txt "$OUT/ReXGlue.txt"
cp $T/SDL/LICENSE.txt "$OUT/SDL.txt"
cp $T/simde/COPYING "$OUT/SIMDe.txt"
cp $T/xxHash/LICENSE "$OUT/xxHash.txt"
cp $T/Monocypher/LICENCE.md "$OUT/Monocypher.txt"
sed -n '/^This software is available under 2 licenses/,/^\*\//p' $T/stb/stb_dxt.h | sed '/^\*\//d' > "$OUT/stb.txt"
grep -q "MIT License" "$OUT/stb.txt"
if [[ -z "$BASIC" ]]; then
  cp $T/FidelityFX-SDK/LICENSE.txt "$OUT/FidelityFX.txt"
  cp $T/imgui/LICENSE.txt "$OUT/Dear ImGui.txt"
  cp $T/OpenXR-SDK/LICENSES/Apache-2.0.txt "$OUT/OpenXR.txt"
  cp $T/OpenXR-SDK/src/external/jsoncpp/LICENSE "$OUT/JsonCpp.txt"
fi

cat > "$OUT/README.txt" <<END
The licenses of the libraries this program uses.

FFmpeg
  This program uses libraries from the FFmpeg project under the LGPLv2.1
  (FFmpeg.txt). Their source, unchanged:
    https://github.com/FFmpeg/FFmpeg/tree/$FFMPEG
  This program's own source, with the FFmpeg configuration it's built with
  and how to build it (docs/building.md), so it can be built with another FFmpeg:
    https://github.com/Spooky098529/ITC-Recomp/tree/$SOURCE

ReXGlue: some of its vector math (portions derived from the Xenia project)
SDL: windows, input and sound
SIMDe, stb, xxHash
Monocypher: multiplayer's encryption
END
if [[ -z "$BASIC" ]]; then
  cat >> "$OUT/README.txt" <<END
AMD FidelityFX: FSR and other effects
Dear ImGui: the settings windows in the game
OpenXR (its loader uses JsonCpp): VR
END
fi
if [[ -n "$CRLF" ]]; then
  sed -i 's/\r*$/\r/' "$OUT"/*.txt
fi
