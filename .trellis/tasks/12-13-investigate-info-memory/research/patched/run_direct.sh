#!/bin/sh
# usage: run_direct.sh TT_BINARY OUT_DIR RUNS [SCRIPT.tin ...]
# Runs each p-*.tin script RUNS times from a fresh process on a fresh 80x24 pty
# (../run_pty.py), keeping the raw bytes, the exit status and wall time, and a
# readable copy with terminal escapes stripped (same perl filter as round 1).
tt=$1; out=$2; runs=$3; shift 3
here=$(cd "$(dirname "$0")" && pwd)
pty=${RUN_PTY:-$here/../run_pty.py}
[ $# -eq 0 ] && set -- "$here"/p-*.tin
mkdir -p "$out"
for script in "$@"; do
  name=$(basename "$script" .tin)
  i=1
  while [ $i -le "$runs" ]; do
    python3 "$pty" 60 "$out/$name.run$i.raw" "$tt" -G "$script" 2> "$out/$name.run$i.status"
    perl -pe 's/\e\][^\a]*\a//g; s/\e\[[0-9;?>#]*[A-Za-z]//g; s/\e[=>]//g; s/\r//g' "$out/$name.run$i.raw" > "$out/$name.run$i.txt"
    i=$((i + 1))
  done
done
