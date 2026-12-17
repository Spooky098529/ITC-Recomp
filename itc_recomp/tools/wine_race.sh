#!/bin/bash
# Runs an attract race under Wine on D3D11's Windows 7 paths (no constant
# buffer offsets, no flip model) with itc-compat.exe from the compat build,
# then prints the log's path, errors, seconds at 30 ticks/s and the last
# tick replay line. The prefix is itc_recomp/out/wineprefix (DXVK in it:
# docs/windows.md, "Testing under Wine").
#
#   itc_recomp/tools/wine_race.sh <seconds> [extra flags]
#
# Run from the repo root. ITC_EXE picks another executable in the compat
# build folder (default itc-compat.exe). Extra flags go last, so they win,
# e.g. --max_fps=0, --d3d11_as_windows_7=false, --native_renderer_dump=<dir>.
set -u
SECS=${1:?usage: wine_race.sh <seconds> [extra flags]}; shift
export WINEPREFIX=$PWD/itc_recomp/out/wineprefix WINEDLLOVERRIDES="mscoree,mshtml=" \
  XDG_DATA_DIRS=/usr/local/share:/usr/share
B=itc_recomp/out/build/win-amd64-cross-release-compat
G="Z:$(pwd | tr / '\\')\\itc\\Import Tuner Challenge (USA)"
timeout "$SECS" wine "$B/${ITC_EXE:-itc-compat.exe}" --native_audio=true --game_data_root="$G" \
  --fullscreen=false --log_fps=true --interpolate_draw_state=true --log_level=info --skip_intro \
  --attract_after_s=1 --replay_filters=false --renderer=d3d11 --d3d11_as_windows_7=true "$@" >/dev/null 2>&1
sleep 2; wineserver -k 2>/dev/null
L=$(ls -t "$B"/logs/itc_*.log | head -1); echo "log: $L"
echo "errors: $(grep -ciE '\berror\b' "$L")  seconds at 30 ticks/s: $(grep -cE 'ticks/s 3[01]\b' "$L")"
grep -E "tick replay:" "$L" | tail -1 | cut -c1-200
