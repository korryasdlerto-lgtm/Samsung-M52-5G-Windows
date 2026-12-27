#!/bin/bash
# Host test of m52tone.c. Usage: run.sh <temporary folder>
set -eu; H="$(cd "$(dirname "$0")" && pwd)"
gcc -std=gnu11 -g -Wall -Wextra -Wno-unknown-pragmas -Wno-pointer-sign -Wno-misleading-indentation -Wno-sign-compare -Wno-overflow -Wno-unused-value -Wno-maybe-uninitialized -fsanitize=address,undefined -fno-sanitize-recover=all -I "$H" "$H/test_tone.c" -o "$1/test_tone"
for m in $(seq 0 24); do "$1/test_tone" $m; done; echo ALL OK
