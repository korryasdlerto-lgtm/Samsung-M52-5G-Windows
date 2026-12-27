#!/bin/bash
# Host test of phone_logic.h and phone_layout.h. Usage: run.sh <temporary folder>
set -eu; H="$(cd "$(dirname "$0")" && pwd)"
gcc -std=gnu11 -g -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined -fno-sanitize-recover=all "$H/test_logic.c" -o "$1/test_logic"
"$1/test_logic"
