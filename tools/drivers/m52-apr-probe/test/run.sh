#!/bin/bash
# Host test of m52apr.c. Usage: run.sh <temporary folder>
set -eu; H="$(cd "$(dirname "$0")" && pwd)"
gcc -std=gnu11 -g -Wall -Wextra -Wno-pointer-sign -Wno-misleading-indentation -Wno-maybe-uninitialized -fsanitize=address,undefined -fno-sanitize-recover=all -include wchar.h -I "$H" "$H/test_probe.c" -o "$1/test_probe"
for m in $(seq 0 10); do "$1/test_probe" $m; done; echo ALL OK
