#!/bin/sh
# Profiles an attract race (AI cars, no input) on any Linux machine, x86-64
# or ARM64, with the game's own profiling, for machines without perf (the
# Thor under DroidDeck: Android keeps perf from apps). Put it beside `itc`
# (the game's files and itc.toml where they already are) and run:
#
#   sh profile_race.sh [seconds, default 90]
#
# It writes profile-<date>.tar.gz beside itself: the run's log (fps, each
# thread's CPU, the render and main threads' phases), the samples
# (--profile_samples) and the machine's CPU and kernel. Read them with
# itc_recomp/tools/samples_report.py <samples> <the same build's itc>.
# The player's own settings (itc.toml) are kept: only the logging is added.
set -u
cd "$(dirname "$0")" || exit 1
seconds=${1:-90}
name=profile-$(date +%Y%m%d-%H%M%S)
mkdir -p "$name"
uname -a > "$name/machine.txt"
nproc >> "$name/machine.txt"
cat /proc/cpuinfo >> "$name/machine.txt" 2>/dev/null
echo "Racing for $seconds s; the game closes by itself."
timeout "$seconds" ./itc --skip_intro --attract_after_s=1 \
  --log_level=info --log_fps=true --log_thread_cpu=true --log_render_phases=true \
  --profile_samples="$PWD/$name/samples.txt"
log=$(ls -t logs/*.log 2>/dev/null | head -n 1)
if [ -n "$log" ]; then
  cp "$log" "$name/"
fi
tar czf "$name.tar.gz" "$name" && rm -rf "$name"
echo "Done: $PWD/$name.tar.gz"
