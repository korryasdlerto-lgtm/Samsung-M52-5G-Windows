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

Video: [installing Windows 11 on the M52](https://www.youtube.com/watch?v=Q8jCFc0KWj0).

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

## Two systems: Windows and Linux or Android

A second system can live next to Windows: it uses the 25 GB of userdata, Windows keeps its own partitions. Both need their own `boot` and `dtbo`, so you switch between them in TWRP with two small zips:

| Zip | What it does | SHA-256 |
|---|---|---|
| [`m52xq-switch-to-windows-v7-uefi-v14.zip`](https://github.com/korryasdlerto-lgtm/Samsung-M52-5G-Windows/releases/download/switch-v7/m52xq-switch-to-windows-v7-uefi-v14.zip) | saves the `boot` and `dtbo` of the second system to the microSD card and writes those of Windows | `af592d6aa27e0d469a24e55770f84e19c42ba1395628f8eae0ba959595ece3e9` |
| [`m52xq-switch-to-linux-v3-universal.zip`](https://github.com/korryasdlerto-lgtm/Samsung-M52-5G-Windows/releases/download/switch-v7/m52xq-switch-to-linux-v3-universal.zip) | saves the `boot` and `dtbo` of Windows and restores the saved second system; has no images inside | `116f3b8ad65477a375289a7708aa392b3419e9409231358da56001ae9cbe7d33` |

"Linux" in the name means any system that is not Windows:

- mainline Linux: Sailfish OS ([video](https://www.youtube.com/watch?v=QlMk3uGbYCo)), postmarketOS, Mobian, Ubuntu Touch
- LineageOS ([adding it](https://www.youtube.com/watch?v=QfKOEL1j2Bs), [switching](https://www.youtube.com/watch?v=3eiKr67soHo)) and UN1CA
- stock Samsung firmware: should work in theory, **not tested**; it must keep the same bootloader version, and you need TWRP again after it

**First time**

1. Install Windows as described above.
2. In TWRP install the second system the usual way, with Format Data if it asks for it. This erases userdata only. Do not repartition the phone.
3. Start the second system once and make sure that it works.
4. In TWRP, with the microSD card inserted, flash `m52xq-switch-to-windows-v7-uefi-v14.zip`, wait for `DONE`, then Reboot → System. Windows starts.

**After that**, flash the zip of the system you want, wait for `DONE`, then Reboot → System.

**UN1CA needs a `vbmeta` with verification disabled**

The UN1CA zip does not contain a `vbmeta`. With the stock one, which also comes back whenever you restore the stock firmware, UN1CA installs without errors and then bootloops. Flash the official LineageOS `vbmeta`; there is no need to reinstall UN1CA or to format data again:

1. Download only `vbmeta.img` from the latest build on the [LineageOS page for m52xq](https://download.lineageos.org/devices/m52xq/builds).
2. In TWRP choose Reboot → Download and connect the phone to the PC.
3. Flash it with Heimdall and wait for `VBMETA upload successful`:

   ```
   heimdall flash --no-reboot --VBMETA vbmeta.img
   ```

4. Hold Volume Down + Power until the screen turns off, then release. The first start of UN1CA can take several minutes.

Writing `vbmeta` with `dd` in TWRP failed with `Read-only file system`, so use Download mode. LineageOS 24 also starts with the stock `vbmeta`.

**Limits**

- Always begin with the switch to Windows: until it has saved the second system, the Linux zip has nothing to restore and refuses.
- The microSD card is required, with at least 128 MB free. The copies are in `Win11/backups` on the card: do not delete them.
- Only for bootloader **M526BRXXS7CYE1** (SM-M526BR). On any other version, including the SM-M526B, both zips refuse and write nothing.
- Before reinstalling Windows, switch to Windows first. The Windows installer overwrites `boot` and `dtbo` without saving the second system.
- The zips write only `boot` and `dtbo` and check them by reading back. User data of both systems is not touched.

## Reinstalling and removing

- **Reinstall:** repeat step 2 only. Do not flash the partition zip or the remove zip: the partitions already exist, and both of these zips erase userdata. All data in Windows is lost; userdata is not touched.
- **Remove Windows** ([video](https://www.youtube.com/watch?v=OW8x-Saa6CI))**:** flash `windows11-m52xq-remove-v2.zip` from the microSD card or with `adb sideload`. It deletes `esp` and `win`, gives the space back and **erases userdata**. Then write back your own `boot` and `dtbo`, or flash a Linux or Android system.
