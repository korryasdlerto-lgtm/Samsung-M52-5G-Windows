#!/bin/sh
# M52 Windows port: build the samsung-m52xq UEFI in the Docker image (tools/docker/Dockerfile -> m52-mu-build:3).
# usage: tools/build-m52xq.sh <out.img> [debug]
#   debug: DEBUG build, UEFI log printed on the screen (USE_SCREEN_FOR_SERIAL_OUTPUT=1), only ERROR|WARN|LOAD messages (one line per driver).
#   The flags are switched on only for the build and switched back afterwards.
# run from the folder that holds mu_aloha_platforms/ and dockerhome/
set -eu
[ "$#" -ge 1 ] || { echo "usage: $0 <out.img> [debug|release]" >&2; exit 2; }
OUT=$1; MODE=${2:-release}
case "$MODE" in debug|release) ;; *) echo "Unknown mode: $MODE" >&2; exit 2;; esac
[ ! -e "$OUT" ] || { echo "Output already exists: $OUT" >&2; exit 1; }
K=mu_aloha_platforms/Platforms/KodiakPkg; A=mu_aloha_platforms/Platforms/AndromedaPkg/Andromeda.dsc.inc
exec 9>.build-m52xq.lock
flock -n 9 || { echo "Another M52 build is running" >&2; exit 1; }
BACKUP=$(mktemp -d)
cp "$K/Kodiak.dsc" "$BACKUP/Kodiak.dsc"
cp "$K/KodiakNoSb.dsc" "$BACKUP/KodiakNoSb.dsc"
cp "$A" "$BACKUP/Andromeda.dsc.inc"
restore() {
  cp "$BACKUP/Kodiak.dsc" "$K/Kodiak.dsc"
  cp "$BACKUP/KodiakNoSb.dsc" "$K/KodiakNoSb.dsc"
  cp "$BACKUP/Andromeda.dsc.inc" "$A"
  rm -r "$BACKUP"
}
trap restore EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
T=RELEASE
if [ "$MODE" = debug ]; then
  T=DEBUG
  sed -i 's/USE_SCREEN_FOR_SERIAL_OUTPUT    = 0/USE_SCREEN_FOR_SERIAL_OUTPUT    = 1/' "$K/Kodiak.dsc" "$K/KodiakNoSb.dsc"
  sed -i 's/PcdDebugPrintErrorLevel|0x800fee0f/PcdDebugPrintErrorLevel|0x80000006/' "$A"
fi
mkdir -p dockerhome
# Call Stuart directly: build_uefi.py does not propagate build failures.
touch "$BACKUP/started"
case "${M52_BUILD_BACKEND:-docker}" in
  docker)
    docker run --rm --user "$(id -u):$(id -g)" -e HOME=/dockerhome \
      -v "$PWD/dockerhome:/dockerhome" -v "$PWD/mu_aloha_platforms:/build" -w /build \
      m52-mu-build:3 sh -ec 'make -B -C BootShim UEFI_BASE=0x9FC41000 UEFI_SIZE=0x002BF000; python3 Platforms/KodiakPkg/PlatformBuildNoSb.py TARGET="$1" TARGET_DEVICE=samsung-m52xq' sh "$T"
    ;;
  local)
    sh Samsung-M52-5G-Guides/tools/local-build-env.sh sh -ec \
      'make -B -C BootShim UEFI_BASE=0x9FC41000 UEFI_SIZE=0x002BF000; python3 Platforms/KodiakPkg/PlatformBuildNoSb.py TARGET="$1" TARGET_DEVICE=samsung-m52xq' sh "$T"
    ;;
  *) echo "Unknown M52_BUILD_BACKEND" >&2; exit 2;;
esac
test mu_aloha_platforms/Build/KodiakPkg/samsung-m52xq.img -nt "$BACKUP/started"
cp mu_aloha_platforms/Build/KodiakPkg/samsung-m52xq.img "$OUT"
sha256sum "$OUT"
