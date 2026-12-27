#!/bin/sh
# Run from the project root. Requires .build-tools/root (Ubuntu clang-14 and
# proot packages) and .build-tools/venv (project pip requirements).
# PRoot maps sources to /build because EDK2 cannot use spaces in workspace paths.
set -eu
ROOT=$(pwd -P)
TOOLS="$ROOT/.build-tools"
test -x "$TOOLS/root/usr/bin/proot"
test -x "$TOOLS/root/usr/lib/llvm-14/bin/clang"
test -x "$TOOLS/venv/bin/python3"
export LD_LIBRARY_PATH="$TOOLS/root/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$TOOLS/root/usr/bin/proot" \
  -b "$ROOT/mu_aloha_platforms:/build" -b "$TOOLS:/m52-tools" -w /build \
  /usr/bin/env LD_LIBRARY_PATH=/m52-tools/root/usr/lib/x86_64-linux-gnu \
  CLANG_BIN=/m52-tools/root/usr/lib/llvm-14/bin/ \
  PATH=/m52-tools/venv/bin:/m52-tools/root/usr/lib/llvm-14/bin:/usr/bin:/bin \
  "$@"
