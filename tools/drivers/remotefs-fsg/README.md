# RemoteFS driver: read the modem's fsg partition from an offline disk

Without this patch the M52 modem firmware crashes in Windows after about 3 minutes: `fs_rmts_pm.c:1094:[5, 10] rmts_read_iovec failed`.

**Cause.** On the stock phone all UFS LUNs have the same GPT disk GUID. Windows keeps one of them online and takes the others offline (`OfflineReason` 4, collision). `fsg` is on LUN 5 (`sdf1`), which is offline, so `\Device\Harddisk5\Partition1` does not exist. `qcremotefs7280.sys` reads `fsg` through `QcSOCPartition.sys`, which needs that link, and gets `0xC0000034`.

Changing the GUID of `sdf` is not possible: the storage reports the LUN as write-protected. Do not bring disks 2-5 online in Disk Management or diskpart: to resolve the collision Windows writes a new GUID.

**Patch.** One function (RVA `0x18A20`) is replaced. It looks for the disk whose first GPT entry has the `fsg` type GUID and reads from `\Device\HarddiskN\Partition0`, which works on an offline disk. The disk is opened for reading only and the request is checked against the partition bounds. The `fsg` write path and the code for `modemst1`/`modemst2` are unchanged.

| File | What it does |
|---|---|
| `fsg_read.s` | the new function |
| `build.py` | puts it into the driver, drops the old signature, fixes the checksum |
| `test_emul.py` | runs the read path in the Unicorn emulator against a copy of `sdf` |
| `swap-remotefs.sh` | installs the file or rolls it back from TWRP |

The driver itself is a Qualcomm binary and is not in this repository. Input: the `ReadOnlyFS1FS2` variant from the A52s driver package, SHA-256 `29ceec58b80c817f…`.

```
aarch64-linux-gnu-as -o fsg.o fsg_read.s
aarch64-linux-gnu-objcopy -O binary -j .text fsg.o fsg.bin
python3 build.py qcremotefs7280.sys fsg.bin unsigned.sys      # b95952318d7f6ff2…
python3 test_emul.py unsigned.sys sdf.img                     # needs the unicorn module
osslsigncode sign -h sha256 -certs cert.pem -key key.pem -in unsigned.sys -out signed.sys
```

A self-signed code-signing certificate was enough; Windows runs with `testsigning`. With your own certificate the hash differs: set `NEW` in `swap-remotefs.sh`.

Copies of `sdf`, `modemst1`, `modemst2` and `efs` hold personal modem data. Keep them, but never publish them.

**Result (2026-12-10).** One boot: the modem read `fsg` and `modemst2` and stayed without errors for the whole check, 460 s.

Second boot, with the `qcipa` service on: no read errors, but the modem crashed between 407 and 539 s with another reason, `mcfg_auth.c:290:mcfg_auth_img_verify() failed with error '1'`. In the same boot a write to `modemst1` failed with `0xC0000001`: this driver variant does not write there. Whether that matters for the crash is not known.

With the M52 configuration files (`tools/modem-mcfg`) that crash did not come back and mobile data works.
