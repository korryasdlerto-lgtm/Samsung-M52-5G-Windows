# Release UEFI: panel XML for the GPU driver and the modem EFS buffer

`build-release.sh` makes the release UEFI. A plain `tools/build-m52xq.sh` builds **without** the panel XML (the GPU driver then fails with code 43) and without the reboot-to-recovery driver.

| File | Purpose |
|---|---|
| `build-release.sh` | applies everything below to the tree, builds, restores the tree |
| `Panel_s6e3hab_amb667an01_v3.xml` | panel description: EDID group with colour data, DSC tags, Compression Mode + PPS, 120 Hz, 100 brightness steps |
| `patch_pcfg.py` | puts the XML into `\_SB.GPU0._ROM.PCFG` of the DSDT (binary patch, the table does not survive `iasl`) |
| `patch-efs.py` | moves `MPSS_EFS` (RemoteFS buffer of the modem) from the A52s address `0xA0800000`/`0x300000` to the M52 one, `0x9C900000`/`0x280000` |
| `patch_rfs_diag.py` | keeps the hypervisor's answer to opening that buffer for the modem in the ACPI table `M52E` (RAM only) |
| `m52rfs.c`, `kernel32.def` | Windows tool that prints `M52E`; read-only |

## Build

From the folder that holds `mu_aloha_platforms/` and `Samsung-M52-5G-Guides/`:

```
sh Samsung-M52-5G-Guides/tools/uefi-panel-modem/build-release.sh images/uefi-m52xq-new.img
```

`tools/drivers/m52-reboot-mode` must already be in the tree as `AndromedaPkg/Driver/M52RebootModeDxe`.

`m52rfs.exe` (clang/lld from LLVM 14):

```
llvm-dlltool -m arm64 -d kernel32.def -l kernel32.lib
clang --target=aarch64-pc-windows-msvc -O2 -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fno-builtin -c m52rfs.c
lld-link /subsystem:console /entry:mainCRTStartup /nodefaultlib /machine:arm64 m52rfs.o kernel32.lib /out:m52rfs.exe
```

## State (2026-12-09)

- The image with all of the above is **flashed and in use**: Windows boots, 1080x2400 at 120 Hz. It was built with a local variant of this script; this version was only dry-run up to the compile step, where it produced the same DSDT.
- `M52E` read in Windows: address `0x9c900000`, length `0x280000`, called 1, EFI status 0, results 1 0 0 0. Qualcomm's own code treats a first result other than 1 as a failure, so the hypervisor accepted the call.
- The new buffer alone did not stop the modem crash (same `rmts_read_iovec failed`). The cause was the offline disk with `fsg`; see `tools/drivers/remotefs-fsg`. The modem was tested only with both changes, so it is not known whether the new buffer is needed.
