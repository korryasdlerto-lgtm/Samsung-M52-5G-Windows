# Port plan

State on 2026-12-26. What works today is in [Status.md](Status.md).

## Before the first public release

- Test a clean installation with the v1-v7 archive (v1-v5 was installed cleanly on 26 December; v1-v7 stops disabling PhoneSvc and has m52phone 1.7.11).
- Check that the random blue screens stay away with UEFI 14 over many boots.

## After the release

| Topic | What is missing |
|---|---|
| Hardware VP9 | decoding hangs the GPU driver, so it is switched off and the CPU decodes VP9; the cause is still open |
| Cameras | flash at very close range, macro colours, extra sizes of the ultrawide camera, own tuning files; full list in [КАМЕРЫ.md (RU)](docs/КАМЕРЫ.md#17-что-осталось) |
| Unigram video calls | the picture is rotated in portrait because the app ignores the sensor angle; idea: a virtual camera that delivers an upright picture |
| Unigram calls in sleep | incoming calls do not wake the screen, cellular calls do |
| USB headset in SIM calls | the far side went silent after about 20 s in one test |
| Battery | no temperature reading, so the charging current is limited to 2100 mA |
| Unexplained restarts | a few restarts without a blue screen, cause unknown |

## Later or open

- **VoLTE.** Stock Android uses Samsung's own IMS client. Two possible ways are described in [VOLTE.md (RU)](docs/VOLTE.md).
- **NFC, fingerprint reader.** Not started.
- **CDSP.** Reports a crash at boot; no effect noticed.
- **128 GB only.** Other storage sizes need their own partition layout in the installer.

## Done

UEFI for the M52 (November), Windows on UFS and touch (early December), GPU, Wi-Fi, Bluetooth, sensors, USB OTG and microSD (by 10 December), sound (by 11 December), calls, SMS and fast charging (by 14 December), two SIM cards (18 December), flash (21 December), 4K video (25 December), 64 MP, 32 MP and macro (25 and 26 December), install archive v1-v5 (26 December).

How each of these was solved: [УЗЛЫ-И-ДРАЙВЕРЫ.md (RU)](docs/УЗЛЫ-И-ДРАЙВЕРЫ.md).
