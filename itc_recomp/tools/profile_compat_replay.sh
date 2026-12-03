#!/bin/bash
# Profiles itc-compat.exe under Wine on the pad replay by tick
# (tick_replay.sh with ITC_WINE=compat): the same game tick for tick every
# run, so two builds compare on the same work, unlike the attract race (whose
# cars and sounds vary enough between runs to hide changes of 10%). Prints
# the samples over 100 s of the replay (cycles:u): all threads, XAudio's two
# mixing threads and the main thread, each also in the executable alone, and
# the replay's digest check.
#
#   itc_recomp/tools/profile_compat_replay.sh [dir holding itc-compat.exe and .map] [out dir]
#
# The default is the build (win-amd64-cross-release-compat); another dir's
# executable is copied over the build's first (keep a copy of the build's if
# it matters). Alternate the builds compared, two runs each: runs drift by a
# few percent over a session. Run from the repo root; needs perf and the test
# Wine prefix, as profile_compat.sh. ITC_REPLAY_FLAGS adds flags to the
# game's command line (as tick_replay.sh's extra flags).
set -u
B=itc_recomp/out/build/win-amd64-cross-release-compat
V=${1:-$B}; O=${2:-$(mktemp -d)}; mkdir -p "$O"; echo "profile files: $O"
if [ "$(realpath "$V")" != "$(realpath "$B")" ]; then
  cp "$V/itc-compat.exe" "$B/itc-compat.exe"
fi
(ITC_WINE=compat timeout 600 itc_recomp/tools/tick_replay.sh \
  itc_recomp/pad_recordings/race_test.ticks itc_recomp/pad_recordings/race_test.digest \
  ${ITC_REPLAY_FLAGS:-} > "$O/replay.txt" 2>&1 &)
for _ in $(seq 1 60); do pgrep -f "itc-compat.exe" >/dev/null && break; sleep 1; done
sleep 20
P=$(for p in $(pgrep -f "itc-compat.exe"); do echo "$(ls /proc/$p/task 2>/dev/null | wc -l) $p"; done | sort -rn | head -1 | awk '{print $2}')
perf record -q -e cycles:u -p "$P" -o "$O/compat.perf" -- sleep 100 2>/dev/null
while pgrep -f tick_replay.sh >/dev/null; do sleep 2; done
BASE=$(perf script -i "$O/compat.perf" --show-mmap-events 2>/dev/null | grep "PERF_RECORD_MMAP" | grep -oE "\[0x[0-9a-f]+\(0x4[0-9a-f]{6}\) @ 0 00:00 0 0\]: r-xp //anon" | head -1 | grep -oE "0x[0-9a-f]+" | head -1)
perf script -i "$O/compat.perf" -F tid,ip 2>/dev/null > "$O/ips.txt"
python3 -I - "$BASE" "$O/ips.txt" "$V/itc-compat.map" <<'PY'
import sys, bisect, collections
sys.path.insert(0, 'itc_recomp/tools')
import crash_names
syms = crash_names.load(sys.argv[3]); starts = [s[0] for s in syms]
base = int(sys.argv[1], 16) - 0x1000
by = collections.defaultdict(collections.Counter); total = collections.Counter(); inexe = collections.Counter()
for line in open(sys.argv[2]):
    p = line.split()
    if len(p) < 2: continue
    tid, ip = int(p[0]), int(p[1], 16); total[tid] += 1; rva = ip - base
    if 0 <= rva < 0x4d00000:
        i = bisect.bisect_right(starts, rva) - 1; by[tid][syms[i][1]] += 1; inexe[tid] += 1
xa = [t for t in total if any('reverb_native' in k for k in by[t])]
main = [t for t in total if t not in xa and any('scenery_lists' in k or 'VehicleUpdate' in k for k in by[t])]
print('samples: all', sum(total.values()), '| XAudio', sum(total[t] for t in xa), 'in the exe',
      sum(inexe[t] for t in xa), '| main', sum(total[t] for t in main), 'in the exe',
      sum(inexe[t] for t in main))
PY
tail -2 "$O/replay.txt"
