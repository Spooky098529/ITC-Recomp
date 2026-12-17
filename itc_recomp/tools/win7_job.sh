#!/usr/bin/env bash
# Sends a test build to the Windows 7 runner (win7_runner.bat, docs/windows.md
# "The Windows 7 runner") through the share, waits, and prints the result.
#   ITC_WIN7_RUNNER=<the share's RUNNER folder, as mounted here>
#   win7_job.sh <folder of the build's files> <seconds> <job name> [itc flags...]
set -euo pipefail
R=${ITC_WIN7_RUNNER:?set ITC_WIN7_RUNNER to the share\'s RUNNER folder}
src=$1 secs=$2 name=$3; shift 3
mkdir -p "$R/inbox" "$R/results"
[[ -e "$R/inbox/READY" ]] && { echo "a job is already waiting in $R/inbox"; exit 1; }
rm -rf "$R/results/$name"
cp "$src"/* "$R/inbox/"
printf '%s\r\n' "$name" > "$R/inbox/job_name.txt"
printf '%s\r\n' "$secs" > "$R/inbox/job_seconds.txt"
printf '%s\r\n' "$*" > "$R/inbox/job_args.txt"
touch "$R/inbox/READY"
echo "job $name sent; waiting (the runner polls every 10 s)"
limit=$((secs + 600))
for ((t = 0; t < limit; t += 5)); do
  if [[ -e "$R/results/$name/done.txt" ]]; then
    cat "$R/results/$name/done.txt"
    ls "$R/results/$name"
    exit 0
  fi
  sleep 5
done
echo "no result after $limit s (is win7_runner.bat running? $(cat "$R/status.txt" 2>/dev/null))"
exit 1
