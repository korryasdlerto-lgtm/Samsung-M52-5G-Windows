# SM5714 driver with USB OTG power (works with a USB stick and USB headphones, 2026-12-10)

> The next version, v3 with fast charging (Samsung AFC, 9 V), is in [`../sm5714-afc`](../sm5714-afc) (2026-12-13).

Based on [windows_hardware_pmic_sm5714_src](https://github.com/woa-a52s/windows_hardware_pmic_sm5714_src) (MIT, commit 0487ff5). The original driver only charges. This version also watches the Type-C port and, when a device is attached, switches on 5.1 V (900 mA limit) and connects D+/D- to USB.

Other changes: registers are accessed as 8 bits, and nothing is written after a failed read.

**Off by default.** Without the setting below the driver only watches the port. The value is read when the device starts.

```
reg add HKLM\SYSTEM\CurrentControlSet\Services\SM5714Pmic\Parameters /v OtgEnable /t REG_DWORD /d 1 /f
```

The driver reports its state in the same key: `OtgCcStatus` (bits 2:0: 1 = charger or PC, 2 = device), `OtgBoost`, `OtgLastError`, `OtgHasMuic`.

The D+/D- switch (MUIC, I2C 0x25 on `\_SB.I2C4`) needs a third `I2cSerialBusV2` entry in `_CRS` of `PM3P`, after 0x49 and 0x33. The original DSDT does not have it. Tested on the phone: without it a USB stick got power but did not appear in Windows, with it the stick works.

## Build on Linux

`build.sh SM5714Pmic out` expects next to it `toolchain/root` (Ubuntu packages of clang, lld and llvm 21, unpacked with `dpkg-deb -x`) and `wdk/` (NuGet packages `microsoft.windows.wdk.arm64` and `microsoft.windows.sdk.cpp` 10.0.26100.6584, unpacked into folders with these names). The result is unsigned. Run `check_driver.py <file>` (needs the Python module `unicorn`) before installing: it checks the section rights and starts the driver entry in an emulator.

v1 did not load on the phone (code 39, `0xC000026C`): `/section:INIT,d` of lld-link, unlike the Microsoft linker, replaces all section rights, so the start-up code could not be executed. v2 uses `erd`.

v2 loads and reports an empty port. Its first boot ended after 63 s with bugcheck `0x1C7` (corrupted compressed memory); the next boot worked. A similar crash (`0x12B`) happened the day before with the original driver. The cause is unknown.

Test of the logic: `gcc -I SM5714Pmic/TypeC test/test_otg.c SM5714Pmic/TypeC/otg_logic.c -o t && ./t`

## Install

1. Sign the driver (Windows runs with `testsigning`) and set `NEW` in `swap-sm5714.sh` to its hash.
2. TWRP: `sh swap-sm5714.sh install <signed file>`. The script backs up the original and does not write to an unclean volume. Used on the phone on 2026-12-10.
3. First check without `OtgEnable`: charging must work as before and `OtgCcStatus` must follow the port.
4. `patch_muic.py <DSDT in> <DSDT out>` adds the MUIC resource; build the UEFI with the new table.

**Order matters.** The original driver accepts only two I2C resources and will not start with the new DSDT. Install the driver before the UEFI; to go back, flash the previous UEFI first, then run `swap-sm5714.sh rollback`.
