#!/bin/bash
# The render thread's hardware counts a frame in a 60 fps attract race:
# cycles, instructions, L2 misses and L1 fills (perf stat on the thread
# named "render thread", 10 s from 14 s in), with --log_render_phases'
# cycles a draw, a constant upload, a texture set and a bind. For changes
# aimed at the Athlon, whose render thread waits on memory (no L3): this
# PC's L2 misses stand in for its trips to memory (docs/windows.md, round
# sixteen). Alternate two builds and compare.
#
#   itc_recomp/tools/render_thread_stat.sh <executable in the build folder> <name>
#
# Run from the repo root; the counts go to itc_recomp/out/profiles/<name>.stat.
# ITC_ARGS adds flags (to compare one build with an option on and off).
set -u
EXE=${1:?usage: render_thread_stat.sh <executable> <name>}; NAME=${2:?name}
B=itc_recomp/out/build/linux-amd64-release; G="$PWD/itc/Import Tuner Challenge (USA)"
mkdir -p itc_recomp/out/profiles; O=itc_recomp/out/profiles/$NAME
XDG_DATA_DIRS=/usr/local/share:/usr/share timeout 32 "$B/$EXE" --native_audio=true \
  --game_data_root="$G" --max_fps=60 --log_fps=true --log_level=info --interpolate_draw_state=true \
  --skip_intro --attract_after_s=1 --fullscreen=false --log_render_phases=true ${ITC_ARGS:-} >/dev/null 2>&1 &
sleep 14
P=$(pgrep -n -x "$EXE")
# The render thread, by the name we give it (debug::NameCurrentThread).
T=$(ps -L -o tid=,comm= -p "$P" | grep "render thread" | awk '{print $1}')
perf stat -x, -e cycles:u,instructions:u,l2_cache_req_stat.ic_dc_miss_in_l2:u,ls_any_fills_from_sys.all:u \
  -t "$T" -o "$O.stat" -- sleep 10 2>/dev/null
wait
find /dev/shm -maxdepth 1 -user "$USER" -name 'xenia_memory_*' -delete 2>/dev/null
L=$(ls -t "$B"/logs/*.log | head -1)
python3 -I - "$O.stat" "$L" "$NAME" <<'PY'
import re, sys
stat = {l.split(",")[2]: float(l.split(",")[0])
        for l in open(sys.argv[1]) if l.count(",") > 3 and l[0].isdigit()}
rows = [l for l in open(sys.argv[2]) if "render phases: render thread" in l][12:24]
tot = {}
for l in rows:
    body = l.split("entries a frame): ")[1]
    for k, v, n in re.findall(r"([a-z][a-z \-]+?) ([\d.]+)(?: \((\d+)\))?(?:,|$)", body):
        a = tot.setdefault(k.strip(), [0, 0]); a[0] += float(v); a[1] += int(n or 0)
frames = 600
each = lambda k: tot[k][0] * 1e6 / max(tot[k][1], 1)
print("%s a frame: %.1f M cycles, %.1f M instructions, %.0fk L2 misses, %.0fk L1 fills | "
      "cycles a draw %.0f, a constant upload %.0f, a texture set %.0f, a bind %.0f; %.0f draws a frame"
      % (sys.argv[3], stat["cycles:u"] / frames / 1e6, stat["instructions:u"] / frames / 1e6,
         stat["l2_cache_req_stat.ic_dc_miss_in_l2:u"] / frames / 1e3,
         stat["ls_any_fills_from_sys.all:u"] / frames / 1e3, each("draws"), each("constants"),
         each("texture sets"), each("backend resources"), tot["draws"][1] / len(rows)))
PY
