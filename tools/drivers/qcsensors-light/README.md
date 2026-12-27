# qcSensors patch: ambient light sensor of the M52

Without this patch Windows has no light sensor on the M52, although the ADSP finds it (`STK33911 Light`).

**Cause.** The Samsung ADSP firmware reports `ambient_light` as an on-change sensor (`stream_type` 1). `qcSensors.dll` expects a streaming one (0):

1. it drops the sensor right after reading its attributes;
2. it reads rates, range and resolution only for streaming sensors. Without them the minimum interval is 0, and `SensorsCx.dll` rejects the sensor with `STATUS_INVALID_PARAMETER`.

**Patch.** Eight instructions: one at `0x18001075c` (accept `stream_type` 1), seven at `0x18009f7b4` (read the attributes for the light class too). Other on-change sensors take the same path as before.

| File | What it does |
|---|---|
| `patch_qcsensors.py` | patches the DLL, checks the input hash and the old instructions |
| `swap-qcsensors.sh` | installs the file or rolls it back from TWRP |
| `diag/read-light-prox.ps1` | lists the sensors, prints light and proximity readings for 15 s |
| `diag/sensor-api-errors.ps1` | prints the errors of the Windows sensor library while it opens the light sensor |
| `diag/save-trace.ps1` | saves the in-memory `qcSensors` trace to `C:\m52tcm\trace` |
| `diag/etl-parse.py`, `etl-find.py`, `etl-range.py` | parse the trace on the PC, search it, print a range of messages |
| `diag/test_emul.py` | runs the patched branch in the Unicorn emulator |

The DLL is a Qualcomm binary and is not in this repository. Input: `qcSensors.dll` from the A52s driver package, SHA-256 `41fefa9c395fa9fd…`.

```
python3 patch_qcsensors.py qcSensors.dll patched.dll
osslsigncode remove-signature -in patched.dll -out unsigned.dll
osslsigncode sign -h sha256 -certs cert.pem -key key.pem -in unsigned.dll -out signed.dll
```

A self-signed certificate was enough; Windows runs with `testsigning`. With your own certificate the hash differs: set `NEW` in `swap-qcsensors.sh`.

**Result (2026-12-10, one boot).** The light sensor is visible to applications: about 150-230 lux in the room, 1-8 lux when covered by hand, and back. Auto-rotation, gyroscope and magnetometer still work. Auto-brightness works with the UEFI from `tools/uefi-panel120` (short test); with older UEFI builds the screen flickered and the phone hung.

The proximity sensor is registered without this patch. It is not reliable in Windows: one "detected" reading was received, several other attempts gave no reading at all.
