#!/bin/bash
# Host test of speaker.c, four scenarios at a time. Usage: [START=40] run.sh <temporary folder> [first scenario] [last]
set -eu; H="$(cd "$(dirname "$0")" && pwd)"; export T="$1"
gcc -std=gnu11 -g -O1 -Wall -Wextra -Wno-unknown-pragmas -Wno-pointer-sign -Wno-misleading-indentation -Wno-sign-compare -Wno-overflow -Wno-unused-value -Wno-maybe-uninitialized -fsanitize=address,undefined -fno-sanitize-recover=all -I "$H" "$H/test_speaker.c" -o "$T/test_speaker"
seq "${2:-0}" "${3:-$(($("$T/test_speaker") - 1))}" | xargs -P 4 -I{} sh -c '"$T/test_speaker" {} > "$T/out{}" 2>&1 || { echo "FAILED {}"; tail -4 "$T/out{}"; exit 1; }' && echo ALL OK
