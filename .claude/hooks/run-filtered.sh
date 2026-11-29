#!/usr/bin/env bash
# Runs a single build/test command with full output captured to a temp log file,
# printing only a bounded tail so large C++/Catch2 logs do not bloat agent context.
# Preserves the exact exit status of the wrapped command.

set -u

if [ "$#" -lt 1 ]; then
    echo "usage: run-filtered.sh <command>" >&2
    exit 2
fi

log_file=$(mktemp /tmp/cdda-cmd.XXXXXX.log)

bash -c "$1" >"$log_file" 2>&1
rc=$?

lines=$(wc -l <"$log_file" | tr -d ' ')

if [ "$rc" -eq 0 ]; then
    if [ "$lines" -le 80 ]; then
        cat "$log_file"
        rm -f "$log_file"
    else
        echo "[ok: ${lines} lines -> showing last 40; full log: ${log_file}]"
        tail -n 40 "$log_file"
    fi
else
    if [ "$lines" -le 150 ]; then
        cat "$log_file"
        rm -f "$log_file"
    else
        echo "[FAILED rc=${rc}: ${lines} lines -> showing last 120; full log: ${log_file}]"
        tail -n 120 "$log_file"
    fi
fi

exit "$rc"
