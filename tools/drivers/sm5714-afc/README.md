# SM5714 driver v3: fast charging (Samsung AFC, 9 V) and USB OTG power

Works on the phone since 2026-12-13. With a Samsung fast charger (AFC), the adapter switches to 9 V on the first attempt, and VBUS reads 8.6–8.7 V. Windows reports 7.2–7.5 W into the battery. Without AFC it was 3.4 W at 5 V.

This is v2 from [`../sm5714-otg`](../sm5714-otg) (USB OTG power, MIT, based on [windows_hardware_pmic_sm5714_src](https://github.com/woa-a52s/windows_hardware_pmic_sm5714_src)) with AFC added. OTG works as in v2. New files: `SM5714Pmic/TypeC/afc_logic.c/.h` and `test/test_afc.c`. Changed: `typec.c`, `driver.h`, `build.sh`, `SM5714Pmic.vcxproj`. The driver needs the MUIC resource (I2C 0x25) in the DSDT, the same as v2.

## How it works

Without AFC, the driver uses only the ACPI method `PMIC`, which on the M52 sets input 1300 mA and charge 1300 mA at 5 V.

The AFC sequence is the one from the Samsung kernel (`sm5714-muic-afc.c`). It was tested on this phone under Linux on 2026-09-26. It runs in the Type-C poll timer, once a second:

1. **When it starts.** All of these must hold:
   - VBUS is present (charger `0x0D` bit 0);
   - the Type-C chip sees a source;
   - our own 5 V boost is off;
   - the MUIC reports a dedicated charger (`DEVICETYPE1` bit 2) with HVDCP (`DEVICETYPE2` bit 6) or AFC (`DEVICETYPE1` bit 5);
   - all of the above has held for 3 polls.
2. **Request.** Input 500 mA, then:
   - `INTMASK2 |= 0x3F`;
   - read-clear `INT2` and `AFCSTATUS`;
   - `AFCTXD = 0x46` (9 V, 1.65 A);
   - `ENAFC = 1`;
   - poll `INT2` every 50 ms, 10 times, for ACCEPTED or ERROR; up to 3 attempts;
   - `ENAFC = 0`;
   - measure VBUS (`VBUS_READ`, wait for `INT2` bit 2, read `0x0C` × 100 mV);
   - restore `INTMASK2`.
3. **Result.**
   - **Accepted.** Only if VBUS is 7–10 V. Then input `AfcInputMa` and charge `AfcChargeMa`.
   - **Refused, or VBUS out of range.** The driver requests 5 V (`AFCTXD = 0x08`), sets the ACPI currents and does nothing more until the cable is unplugged.
   - **Bus error.** It tries again, up to 3 requests per plug-in.
4. **At 9 V.**
   - About every 30 s VBUS is measured. Below 7 V: ACPI currents and a new request. Above 10 V: 5 V.
   - If the charger type changes, the driver goes back to 5 V.
   - Unplugging restores the ACPI currents.
   - When the driver stops (`D0Exit`): 5 V and ACPI currents.
5. **Not used.** `DP_RESET` is not used, because its exact sequence is not known.

**No battery temperature limit.** No source of the battery NTC temperature has been found in Windows yet. The chip keeps its own limits. For this reason the default charge current is 2100 mA, the Samsung value for a normal wall charger, not the 2900 mA used at 9 V under Linux.

## Settings and state

Key `HKLM\SYSTEM\CurrentControlSet\Services\SM5714Pmic\Parameters`. Settings are read when the device starts.

| Value | Meaning |
|---|---|
| `AfcEnable` | missing or 0: only read the charger type, write nothing; 1: ask for 9 V |
| `AfcInputMa` | input current at 9 V, default 1650, limited to 500–1650 |
| `AfcChargeMa` | charge current at 9 V, default 2100, limited to 500–2900 |
| `AfcState` | written by the driver: 0 idle, 1 waiting before the request, 2 at 9 V, 3 refused until unplug |
| `AfcVbusMv` | last measured VBUS |
| `AfcDevType` | `DEVICETYPE1 \| DEVICETYPE2 << 8`: 0x4004 = charger with HVDCP, 0x4024 = at AFC |
| `AfcLastError` | 0xAF02 refused, 0xAF03 VBUS out of range, 0xAF04 MUIC read failed, negative = I2C error (NTSTATUS) |
| `AfcRetries` | 9 V requests since plug-in |
| `OtgEnable`, `Otg*` | as in v2 |

Switch on and apply without a reboot:

```
reg add HKLM\SYSTEM\CurrentControlSet\Services\SM5714Pmic\Parameters /v AfcEnable /t REG_DWORD /d 1 /f
pnputil /restart-device "ACPI\SM5714P\1"
```

Switch off: the same with `/d 0`, then restart the device. Charging pauses for about a second during the restart.

## Build and test on Linux

Same toolchain as v2 (see `../sm5714-otg/README.md`): `build.sh SM5714Pmic out`, then `check_driver.py out/SM5714Pmic.sys` (Python module `unicorn`).

Logic tests, no Windows needed:

```
gcc -I SM5714Pmic/TypeC test/test_afc.c SM5714Pmic/TypeC/afc_logic.c -o t && ./t     # 27 checks
gcc -I SM5714Pmic/TypeC test/test_otg.c SM5714Pmic/TypeC/otg_logic.c -o t && ./t     # 65 checks
```

`test_afc.c` simulates the MUIC and an AFC adapter. It covers:
- the normal 9 V path and unplugging;
- watch-only mode, which makes no writes at all;
- a plain charger and a PC port;
- an adapter that refuses, or gives a wrong voltage;
- repeated AFC errors;
- the adapter falling back to 5 V by itself;
- the charger type changing at 9 V;
- driver stop;
- failed I2C reads and writes;
- no MUIC resource.

Build of 2026-12-13: unsigned `124b7a3a…`. Signed with the test certificate `m52 Test Signing 3` (`osslsigncode -time 1704067200`): `343a49dd965e5c84129680e320b7f1a7172d4ebe56fe1d853267227c84f6b36b`.

## Install on the running phone (over ssh, admin)

A loaded driver file cannot be overwritten, but it can be renamed.

1. Copy the signed `SM5714Pmic.sys` to `C:\m52afc\`.
2. Run `install-v3.ps1`. It checks both hashes, copies v2 to `C:\m52afc\SM5714Pmic.sys.v2-otg`, renames the loaded v2 to `SM5714Pmic.sys.v2-otg` in `System32\drivers`, puts v3 in place and checks it.
3. Apply with `pnputil /restart-device "ACPI\SM5714P\1"` or a reboot. Both were tested.

Rollback: `rollback-v3.ps1` (v3 goes to `C:\m52afc\SM5714Pmic.sys.v3-removed`, v2 gets its name back), then restart the device.

From TWRP the file can also be replaced with a copy of `../sm5714-otg/swap-sm5714.sh` with its hashes changed: `FROM` must include the v2 hash `7ccffec3…`, and `NEW` must be the v3 hash. Not tested.
