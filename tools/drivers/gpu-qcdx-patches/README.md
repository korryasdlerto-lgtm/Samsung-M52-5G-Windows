# GPU: patches for the Qualcomm display driver `qcdxkm7280.sys` (Galaxy M52 5G)

The scripts patch the Adreno driver from the A52s package (30.0.4056.4400) for the M52 panel (Samsung S6E3HAB AMB667AN01, DSI command mode, DSC).
The driver itself is Qualcomm's and is **not** in this repository. Every script checks the SHA-256 of its input and the old bytes before it writes.

The driver also needs the panel XML in the UEFI DSDT: `tools/uefi-panel-modem`. Without it the adapter fails with code 43.

| Script | Version | Patch | Problem it fixes | State |
|---|---|---|---|---|
| `patch_v1.py` | v1 | 1: `0xaf598` | width limit 0 for DSC, backlight blinks in a loop | in v6 |
| | | 2: `0x1280b4` | DSI state machine waits forever for "frame done" (the real cause was fixed by patch 5) | in v6–v8, replaced by patch 11 |
| | | 3: `0x1241ec` | power op 0x11 calls a DSI sub-command that does not exist | in v6 |
| `patch_v3.py` | v3 | 4: `0x1112c8` | DSC factor x1000 not scaled, MDP clock computed as 782 MHz (limit 380) | in v6 |
| | | 5: `0x1269f4` | DSI line width ignores widebus, frame stuck halfway. **After this patch the desktop appeared** | in v6 |
| `patch_v4.py` | v4 | 6: `0x301af8`, `0x301bc4` | only 2 brightness levels | in v6 |
| `patch_v5.py` | v5 | 7: `0xf981c`… | brightness sent as 8 bit, the panel needs 11 bit | in v6 |
| `patch_v6.py` | v6 | 8: `0xf265c` + code cave | 60 Hz → 120 Hz | works (2026-12-08), in v7 |
| `patch_v7.py` | v7 | 9: `0xdd5d4` + code cave | garbage and TDR 0x117 after display off/on: DSC registers are not set again | **installed** (2026-12-09), boots at 120 Hz; display off/on is not tested yet, only the register writes were tested live in WinDbg |
| `patch_v8.py` | v8 | 10: `0x126e5c`, `0x126e7c` + code cave | noise stripe at the start of a frame, artifacts when the brightness moves: DSI `TRIG_CTRL` bit 12 and `CLKOUT_TIMING_CTRL` as in Linux | **installed** (2026-12-10), boots, but the stripes are still there; brightness with it is not tested |
| `patch_v9.py` | v9 | 11: `0x1280b4`, `0x128154`, `0x128158` | patch 2 had switched off the driver's own queue: a frame could start inside a panel command, a DSI power operation inside a frame. The original check is back, with a time limit | checked in an emulator (`emu_v9.py`), **installed** (2026-12-10), the queue works (checked in memory), but the stripes did not change |

v2 (patches 1–4) was an intermediate build; `patch_v3.py` goes from v1 straight to v3.

## Use

```
python3 patch_v1.py qcdxkm7280.sys v1.sys
python3 patch_v3.py v1.sys v3.sys
python3 patch_v4.py v3.sys v4.sys
python3 patch_v5.py v4.sys v5.sys
python3 patch_v6.py v5.sys v6.sys
python3 patch_v7.py v6.sys v7.sys
python3 patch_v8.py v7.sys v8.sys
python3 patch_v9.py v8.sys v9.sys
```

SHA-256 of the unsigned files (the chain was run again on 2026-12-09; v7 is byte-identical to the file that was signed):

| File | SHA-256 starts with |
|---|---|
| input, re-signed on 2026-12-03 | `3faa401458624a73` |
| v1 | `732de04127f339fa` |
| v3 | `73e5bb2149563f09` |
| v4 | `e6c4189bd7520173` |
| v5 | `1c7f53e7de868aaa` |
| v6 | `85a2ee28cdea7075` |
| v7 | `4ff4ca29d91db8d6` |
| v8 | `35311ce5f51c46c0` |
| v9 | `032f128560e29c0c` |

The input hash is that of the copy signed with this project's test certificate. An original Qualcomm file has another signature, so its hash differs and `patch_v1.py` stops.

Then sign the result with a test certificate (`signtool sign /fd sha256 …`); Windows must run with `testsigning`.

Patches 5–10 only suit this panel. Do not use them on another device.

## Known problems

- Flicker in full-screen video and games is not solved. Screenshots are clean, so the output to the panel is damaged, not the rendering.
- Windows offers only 120 Hz.
- With v6, do not turn the display off (power button action, monitor timeout): the picture does not come back. v7 should fix this.
- 4K video on YouTube hung the whole system.


