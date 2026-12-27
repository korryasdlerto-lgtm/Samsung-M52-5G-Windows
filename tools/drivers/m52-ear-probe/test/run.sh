#!/bin/bash
# Host test of m52ear.c. Usage: run.sh <temporary folder>
set -eu; H="$(cd "$(dirname "$0")" && pwd)"
gcc -std=gnu11 -g -Wall -Wextra -Wno-unknown-pragmas -Wno-pointer-sign -Wno-misleading-indentation -Wno-sign-compare -Wno-overflow -Wno-unused-value -Wno-maybe-uninitialized -Wno-multichar -fsanitize=address,undefined -fno-sanitize-recover=all -I "$H" "$H/test_ear.c" -o "$1/test_ear" -lm
for m in $(seq 0 $(($("$1/test_ear") - 1))); do "$1/test_ear" $m; done; echo ALL OK
