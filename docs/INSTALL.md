# Installing Windows 11 on the Galaxy M52 5G

> [!WARNING]
> The partition step erases all user data of the phone. Copy your photos and files to a computer first.
> A clean installation of the v1-v7 archive was done on an SM-M526BR on 2026-12-27: the installer ended with `DONE` and the Windows setup was completed. Not every function has been checked again on that installation; most tests were made on the earlier versions.

## What you need

- Galaxy M52 5G `m52xq` with 128 GB storage (the installer refuses other sizes) and an unlocked bootloader
- boot firmware CYE1 (bootloader BIT 7): **M526BRXXS7CYE1** on the SM-M526BR, where the port was tested, or **M526BXXS7CYE1** on the SM-M526B, which has not been tested. The drivers the UEFI takes from this firmware are identical in both. Other versions have not been tested. Check in Android: Settings, About phone, Software information, Baseband or Build number
- TWRP, and a microSD card (exFAT, 16 GB or more) or a computer with `adb`
- three archives: [partition](https://drive.google.com/file/d/12YJ2cGWVl6DfOl4KuflTd7qX3SQfmWBx/view), [Windows installer](https://drive.google.com/file/d/1AkX1BmrF-ZerraB3YtZAZjFN3dPwo_sU/view) and [partition removal](https://drive.google.com/file/d/1Kbm232fqA_TE2KDG0n3_kD4yIZL2MTEb/view). The installer is downloaded as `windows11-arm64-m52xq-install-v1.zip`; it is the same file as `windows11-arm64-m52xq-install-v1-v7.zip` below. Questions and news: [XDA thread](https://xdaforums.com/t/unofficial-windows-11-arm64-windows-11-for-galaxy-m52-5g-sm-m526b-sm-m526br.4815117/). The scripts that build the archives are in [tools/installer](../tools/installer)
- the battery charged to at least 50 %
- a copy of your current `boot` and `dtbo` partitions, if you want to return to Android or Linux: the installer overwrites both

## Back up boot and dtbo

In TWRP, open Advanced, Terminal, with the microSD card inserted:

```sh
dd if=/dev/block/by-name/boot of=/external_sd/boot-backup.img bs=1048576
dd if=/dev/block/by-name/dtbo of=/external_sd/dtbo-backup.img bs=1048576
sha256sum /dev/block/by-name/boot /external_sd/boot-backup.img
sha256sum /dev/block/by-name/dtbo /external_sd/dtbo-backup.img
```

The two sums in each pair must be equal. Copy both files to a computer. To restore them later, swap `if` and `of`.

## Steps

Before step 1, only the first time, wipe data in TWRP and change its file system to EXT4. This erases the internal storage, so keep the zips on the microSD card:

```text
Wipe - Format Data - yes - enter - Back - Back - Advanced Wipe - Data - Repair or Change File System - Change File System - EXT4 - Swipe to Change
```

1. **Partitions, only the first time.** In TWRP flash `windows11-m52xq-1-partition-v2.zip` from the microSD card or with `adb sideload`. It leaves 25 GB for userdata, creates a 512 MB `esp` and an 81 GB `win` partition, and **erases userdata**.
   - The zip ends with `DONE`: go to step 2, no reboot is needed.
   - The zip says `Reboot to RECOVERY now`: userdata was in use, and TWRP does not see the new partitions yet. Choose **Reboot → Recovery** (not System) and flash the same zip again, until it says `DONE`. This second pass formats userdata.
2. **Windows.** In TWRP flash `windows11-arm64-m52xq-install-v1-v7.zip`. It writes `esp`, `win`, `boot` (UEFI) and `dtbo`, and reads every part back to check it. Compare its SHA-256 first: `c70b8502f3f03b2ef318130261a311f8142b636dc6c7950c21139376dcf1c4bf`.
3. Reboot to system and go through the Windows setup. Touch works there.
4. Leave the phone on the charger at the desktop. The remaining drivers (GPU, sound, cameras, phone) install themselves, which starts about three minutes after the boot. Do not switch the phone off. A message announces a restart one minute before it happens.
5. After that restart check the cameras, sound and a call.

If something is missing after the restart, look into `C:\m52tcm\v5.log`. The installation is tried up to three times, once per boot.

### Error `the kernel still has the old partition table`

The Windows zip was started right after partitioning, without restarting TWRP. It has written nothing to the partitions. Choose **Reboot → Recovery**, finish step 1 until `DONE`, then repeat step 2.

## Good to know

- "Test Mode" stays on the desktop: the drivers are signed with this project's own test certificate, which the image trusts.
- There is no remote access in the image: no SSH server, no keys, no kernel debugger. For debugging you can [set up SSH with your own key (RU)](ОТЛАДКА-SSH.md).
- After every boot the SIM card and the network appear after about 1 to 1.5 minutes. Until then the Chat app says `Cellular unavailable` and text messages are not sent: send them again once the network is there.
- For Telegram calls install [Telegram Desktop](https://github.com/telegramdesktop/tdesktop/releases) for ARM64 (`td-setup-win-arm`). In Unigram, answering an incoming call may drop it. Telegram Desktop sees only the main camera.
- The third camera is the ultrawide one; it can be [switched to macro (RU)](ТРЕТЬЯ-КАМЕРА.md).

## Changing the language

The image is in Russian, and so is the first Windows setup. Another display language can be downloaded afterwards. Tested with English (United Kingdom): the language stays after a restart. You need Wi-Fi. Wait until the automatic restart of step 4 is over, then:

1. Open Settings (Параметры) → Time & language (Время и язык) → Language & region (Язык и регион).
2. Press Add a language (Добавить язык), choose your language and press Next (Далее).
3. Tick the option to use it as the Windows display language (its Russian text contains «языком интерфейса») and press Install (Установить).
4. When Windows asks for it, sign out (Выйти из системы) and sign in again.

The project's own phone and flashlight apps have only a Russian interface for now.

## Reinstalling and removing

- **Reinstall:** repeat step 2 only. Do not flash the partition zip or the remove zip: the partitions already exist, and both of these zips erase userdata. All data in Windows is lost; userdata is not touched.
- **Remove Windows** ([video](https://www.youtube.com/watch?v=OW8x-Saa6CI))**:** flash `windows11-m52xq-remove-v2.zip` from the microSD card or with `adb sideload`. It deletes `esp` and `win`, gives the space back and **erases userdata**. Then write back your own `boot` and `dtbo`, or flash a Linux or Android system.
