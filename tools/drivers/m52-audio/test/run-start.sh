#!/bin/bash
# 1.5.1: hardware that gets ready late, with several start pauses, and odd values of StartDelay. Usage: run-start.sh <folder with test_speaker made by run.sh>
set -u; T="$1/test_speaker"; bad=0
one(){ if env $1 "$T" 77 > "$2" 2>&1; then echo "ok   $1 | $(tail -1 "$2")"; else echo "FAIL $1"; tail -3 "$2"; return 1; fi; }
export -f one; export T
{ for s in 0 40; do for p in 1 2 3 4; do for l in 2 25 60 100 170; do echo "START=$s LATE=$l LATEPART=$p"; done; done; done; } | xargs -P 4 -I{} bash -c 'one "{}" "$(mktemp)"' || bad=1
for v in 180 9999 0xffffffff; do START=180 DELAYVALUE=$v "$T" 0 >/dev/null 2>&1 && echo "ok   value $v -> 180" || { echo "FAIL value $v"; bad=1; }; done
[ $bad = 0 ] && echo START OK; exit $bad
