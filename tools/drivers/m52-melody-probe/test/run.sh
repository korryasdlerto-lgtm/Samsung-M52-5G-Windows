#!/bin/bash
# Host test of m52melody.c. Usage: run.sh <temporary folder>
set -eu; H="$(cd "$(dirname "$0")" && pwd)"
gcc -std=gnu11 -g -Wall -Wextra -Wno-unknown-pragmas -Wno-pointer-sign -Wno-misleading-indentation -Wno-sign-compare -Wno-overflow -Wno-unused-value -Wno-maybe-uninitialized -fsanitize=address,undefined -fno-sanitize-recover=all -I "$H" "$H/test_melody.c" -o "$1/test_melody"
for m in $(seq 0 $(($("$1/test_melody") - 1))); do "$1/test_melody" $m; done; echo ALL OK
