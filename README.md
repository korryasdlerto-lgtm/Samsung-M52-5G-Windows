# Windows on Samsung Galaxy M52 5G Guides

Guides for running Windows on the Samsung Galaxy M52 5G (SM-M526B / SM-M526BR, codename `m52xq`, Snapdragon 778G / SM7325 "Kodiak").

> [!CAUTION]
> **Hobby port, use at your own risk.** Installing Windows erases the phone's user data, needs an unlocked bootloader and TWRP, and can go wrong.
> Windows runs with test signing on and trusts the test certificate of this project. Only the 128 GB model is supported by the installer.
>
> State on 2026-12-26: Windows 11 ARM64 is usable as a daily system for testing: Adreno GPU at 120 Hz, touch, Wi-Fi, Bluetooth, calls and SMS on both SIM cards,
> mobile data, loudspeaker, earpiece and microphone, all four cameras with flash, fast charging, USB OTG, microSD. Not working: VoLTE, NFC, fingerprint reader. Details: [Status](Status.md).
>
> Do **not** flash the Galaxy A52s 5G UEFI (`UEFI_SB-*.img` of woa-a52s) on a Galaxy M52. It is built from the A52s boot firmware
> (BIT-11, A528B), describes another display panel, touch controller and board, and is only supported on the A52s BIT-11 bootloader.
> On any other bootloader the A52s project itself warns that the device will be bricked.

## About

The Galaxy A52s 5G (SM-A528B) uses the same SoC as the Galaxy M52 5G. The [woa-a52s](https://github.com/woa-a52s) project has brought
Windows up on it. This project adapts that work to the M52:

- UEFI: [mu_aloha_platforms](https://github.com/woa-a52s/mu_aloha_platforms) `KodiakPkg` with a new `samsung-m52xq` device, using the
  device-specific DXE drivers of the M52's own boot firmware (`xbl.elf` of M526B).
- Drivers: the Kodiak SoC drivers ([windows_silicon_qcom_kodiak](https://github.com/woa-a52s/windows_silicon_qcom_kodiak)), the Samsung platform drivers
  ([windows_samsung_platforms](https://github.com/woa-a52s/windows_samsung_platforms)) and an M52 OEM package, made after
  [windows_oem_samsung_a52sxq](https://github.com/woa-a52s/windows_oem_samsung_a52sxq).
- Board knowledge (clocks, regulators, GPIOs, buses, panel, touch) comes from the mainline Linux port of the M52.

## Guides

- [Installation](docs/INSTALL.md) ([на русском](docs/УСТАНОВКА.md))
- [Two systems: Windows and Linux or Android](docs/INSTALL.md#two-systems-windows-and-linux-or-android) ([на русском](docs/УСТАНОВКА.md#две-системы-windows-и-linux-или-android)) — two zips that switch between them in TWRP
- [Current status](Status.md)
- [Port plan](Plan.md)
- [Every hardware block and its driver: why, how, commands (RU)](docs/УЗЛЫ-И-ДРАЙВЕРЫ.md) — start here to repeat the work
- [Porting log by date (RU)](docs/ИНСТРУКЦИЯ.md) — how each solution was found, including attempts that failed; older sections describe older states
- [Debugging over SSH with your own key (RU)](docs/ОТЛАДКА-SSH.md)
- [Cameras (RU)](docs/КАМЕРЫ.md), [ultrawide or macro in the third slot (RU)](docs/ТРЕТЬЯ-КАМЕРА.md), [VoLTE: findings and plan (RU)](docs/VOLTE.md)

## Videos

- [Installing Windows 11](https://www.youtube.com/watch?v=Q8jCFc0KWj0)
- [Removing the Windows partitions and restoring Android (LineageOS 24)](https://www.youtube.com/watch?v=OW8x-Saa6CI)
- [Dual boot: adding Android (LineageOS 24) as a second OS](https://www.youtube.com/watch?v=QfKOEL1j2Bs)
- [Dual boot: switching between Windows 11 and LineageOS 24](https://www.youtube.com/watch?v=3eiKr67soHo)
- [Dual boot: Windows 11 and mainline Linux (Sailfish OS)](https://www.youtube.com/watch?v=QlMk3uGbYCo)

Discussion on XDA: [installation](https://xdaforums.com/t/unofficial-windows-11-arm64-windows-11-for-galaxy-m52-5g-sm-m526b-sm-m526br.4815117/), [dual boot](https://xdaforums.com/t/guide-dual-boot-windows-11-arm64-android-or-linux-on-galaxy-m52-5g-sm-m526b-sm-m526br.4815124/)

## Repository layout

| Path | Contents |
|---|---|
| `README.md`, `Status.md`, `Plan.md` | overview, state of every hardware block, port plan |
| `docs/УЗЛЫ-И-ДРАЙВЕРЫ.md` | the main reference: every hardware block, its driver, build, install, check and rollback |
| `docs/ИНСТРУКЦИЯ.md` | the porting log by date: commands, results, errors and their fixes |
| `tools/docker/` | Dockerfile of the UEFI build environment (Ubuntu 24.04 + clang 14) and the pip requirements of mu_aloha_platforms |
| `tools/*.py`, `tools/build-m52xq.sh` | unpack the phone's XBL, map / patch the DXE modules, extract a memory map from a built UEFI, generate the `samsung-m52xq` device, build |
| `tools/device-files/` | hand-made device files: memory map (from the A52s map), PCDs, the M52 DTBs |
| `tools/patches/` | patches of experiments that were tried and reverted (kept as history, see the porting log) |
| `tools/drivers/remotefs-fsg/` | RemoteFS driver patch: the modem can read `fsg` (fixes its first crash, at about 3 minutes) |
| `tools/drivers/qcsensors-light/` | sensor driver patch: the light sensor works |
| `tools/drivers/m52-apr-probe/`, `m52-amp-probe/`, `m52-tone-probe/`, `m52-melody-probe/` | own test drivers for built-in audio: ADSP over APR, speaker amplifier over I2C, first beep and a melody from Windows memory in the loud speaker |
| `tools/drivers/m52-audio/` | Windows audio driver: loudspeaker, earpiece, microphones, call audio (version 1.5.1) |
| `tools/drivers/m52-codec-probe/` | own test driver: looks for the WCD9385 codec (microphones, earpiece) on the SoundWire bus; the codec answers; early experiment, replaced by `m52-audio` |
| `tools/drivers/sm5714-otg/` | SM5714 driver v2, USB OTG power; history, replaced by `sm5714-v7` |
| `tools/drivers/sm5714-afc/` | SM5714 driver v3, adds fast charging (Samsung AFC, 9 V); history, replaced by `sm5714-v7` |
| `tools/drivers/m52-mic-probe/` | own test driver: records 5 s from the main microphone into `C:\m52mic\record.wav` the Linux way; early experiment, replaced by `m52-audio` |
| `tools/drivers/sm5714-v7/` | current SM5714 driver: charging, OTG and the LED current for the camera flash |
| `tools/drivers/m52-flash/`, `m52-s2mpb03/`, `m52-wake/` | camera flash, camera power regulator, screen wake for calls |
| `tools/m52phone/` | phone service and dialer: calls, SMS, two SIM cards |
| `tools/camera/` | build scripts and patches of the camera stack: rear, ultrawide, macro, front; 64 MP and 32 MP modes |
| `tools/video-encoder/` | patch scripts for the hardware video encoder (4K recording) |
| `tools/uefi-tzlisten/` | UEFI fix for the memory corruption by the TrustZone listener buffer; `uefi-pwrkey`, `uefi-plog`, `uefi-cam`: other UEFI changes |
| `tools/m52efs/`, `tools/m52qmi/` | command-line tools for the modem: its file system over DIAG, QMI requests |
| `tools/installer/` | TWRP installer; `image-v5/` holds the scripts that build, check and pack the install image |
| `tools/modem-mcfg/` | modem configuration files of the M52 instead of the A52s ones |
| `tools/modem-smem/` | crash reason of the modem, read on the phone itself |
| `tools/ipa-driver/` | switches the IPA driver off from TWRP |
| `tools/uefi-panel-modem/` | the release UEFI build: panel XML for the GPU driver, modem EFS buffer |
| `tools/drivers/` | touch driver, UEFI drivers, patches for the Qualcomm GPU driver (scripts only, no Qualcomm files) |
| `docs/data/` | module lists, memory maps, reset reports |

## What is not in this repository

There are no Windows, Qualcomm or Samsung driver files here, only own sources and scripts that patch files you have to obtain yourself.
Exceptions are the device tree and DSDT files in `tools/device-files/`, which are derived from the phone's own firmware.
Camera calibration, modem EFS and signing keys belong to one phone or one person and are never published.

## Notice / Acknowledgment

Based on the work and the guides of the Galaxy A52s 5G Windows project ([woa-a52s](https://github.com/woa-a52s)), which in turn uses
the documentation template of the Duo WOA Authors ([SurfaceDuo-Guides](https://github.com/WOA-Project/SurfaceDuo-Guides)).
