# Replace the GPU driver and the modem firmware from TWRP

`swap.sh` replaces only `qcdxkm7280.sys` (v6 ↔ v7) and `qcmpss7280.mbn` (A52s ↔ M52) on the Windows partition:

```
sh swap.sh install          # v7 + M52 modem firmware
sh swap.sh rollback-gpu     # back to v6
sh swap.sh rollback-modem   # back to the A52s firmware
```

- It checks the SHA-256 of the current and the new files, saves the current ones to the SD card and checks everything again after a remount.
- It uses the `mount.ntfs` (ntfs-3g) of TWRP with `norecover`. A volume that was not shut down cleanly is refused, and the NTFS journal is never reset.
- Paths, partition number (`sda36`) and hashes are those of one phone. Change them before using the script elsewhere. The binaries are not in this repository.

Used on 2026-12-09 for `install`: both files written and verified, Windows booted. The rollbacks have not been needed yet.
