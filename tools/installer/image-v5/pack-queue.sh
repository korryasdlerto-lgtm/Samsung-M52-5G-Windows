#!/bin/bash
# pack-queue.sh: waits for the private data scan; packs only when the scan finished and found nothing but Microsoft's own keyMaterial strings.
while systemctl --user is-active -q v5t0 v5t1 v5t2; do sleep 3; done
grep -q '^part 0 MiB' scan3-0.txt && grep -q '^part 1 MiB' scan3-1.txt && grep -q '^part 2 MiB' scan3-2.txt || { echo "STOP: scan incomplete"; exit 1; }
python3 scan-filter.py v1v5-win.img scan3-?.txt || { echo 'STOP: private data found'; exit 1; }
echo "scan clean, packing $(date)"
python3 pack-v1v5.py v1v5-win.img v5-esp.img boot-v14.img dtbo-windows.img ../windows11-m52xq-2-windows-v3.zip ../windows11-arm64-m52xq-install-v1-v5.zip update-binary-v2 banner && echo "PACKED $(date)"
