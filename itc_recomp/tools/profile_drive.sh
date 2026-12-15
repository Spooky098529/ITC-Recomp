#!/bin/sh
# As profile_race.sh, but the player drives: the game starts as usual (no
# attract race, no time limit) and the data is collected when it's closed.
#
#   sh profile_drive.sh [more options, e.g. --force_even_frame_pace=true]
#
# Writes the folder profile-<date> beside itself (the log, the samples, the
# machine's CPU and kernel).
set -u
cd "$(dirname "$0")" || exit 1
name=profile-$(date +%Y%m%d-%H%M%S)
mkdir -p "$name"
uname -a > "$name/machine.txt"
nproc >> "$name/machine.txt"
cat /proc/cpuinfo >> "$name/machine.txt" 2>/dev/null
./itc --log_level=info --log_fps=true --log_thread_cpu=true --log_gpu_frame_time=true \
  --log_in_between_frames=true \
  --profile_samples="$PWD/$name/samples.txt" "$@"
log=$(ls -t logs/*.log 2>/dev/null | head -n 1)
if [ -n "$log" ]; then
  cp "$log" "$name/"
fi
echo "Done: $PWD/$name"
