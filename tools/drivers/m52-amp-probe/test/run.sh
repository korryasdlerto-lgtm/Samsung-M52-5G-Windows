#!/bin/bash
# Host test of m52amp.c. Usage: run.sh <temporary folder>
set -eu; H="$(cd "$(dirname "$0")" && pwd)"
gcc -std=gnu11 -g -Wall -Wextra -Wno-misleading-indentation -Wno-sign-compare -Wno-overflow -Wno-unused-value -fsanitize=address,undefined -fno-sanitize-recover=all -I "$H" "$H/test_amp.c" -o "$1/test_amp"
for m in $(seq 0 11); do "$1/test_amp" $m; done; echo ALL OK
