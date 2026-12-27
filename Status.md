# Status of Samsung Galaxy M52 5G

State on 2026-12-26. ✅ works, ⚠️ works with limits, ❌ does not work.

| Feature | State |
|---|---|
| UEFI | ✅ own build, boot menu on the volume buttons, reboot to recovery from Windows; version 14 fixes random blue screens caused by a TrustZone buffer in Windows memory (first memory checks clean, long use not tested yet) |
| Display, GPU | ✅ 1080x2400 at 120 Hz with the patched Adreno driver, brightness and auto-brightness |
| Video playback | ⚠️ YouTube 4K plays; hardware VP9 decoding is switched off because it hangs the GPU driver |
| Touchscreen | ✅ own driver `m52-synaptics-tcm`, works from the first setup screen |
| Memory, UFS, microSD | ✅ 6 GB seen by Windows; writing to microSD is not tested much |
| Wi-Fi, Bluetooth | ✅ including Bluetooth audio |
| Calls, SMS | ✅ both SIM cards, own service and dialer `tools/m52phone`; proximity sensor dims the screen in a call. ⚠️ On battery Windows can switch the modem off in long sleep |
| Mobile data | ✅ |
| VoLTE | ❌ see [docs/VOLTE.md](docs/VOLTE.md); calls go over 2G/3G, so an operator without them cannot be used for calls |
| Loudspeaker, earpiece, microphones | ✅ own driver `m52-audio` |
| USB headset | ⚠️ works for sound and messenger calls; in SIM calls the far side went silent after about 20 s in one test |
| Cameras | ✅ main 64 MP (S5KGW3) with autofocus and flash, front 32 MP (IMX616), ultrawide 8 MP (IMX258). ⚠️ Macro 5 MP (GC5035) shares a slot with the ultrawide camera: [how to switch (RU)](docs/ТРЕТЬЯ-КАМЕРА.md). 1080p and 4K video. In Unigram the picture is rotated in portrait |
| Sensors | ✅ rotation, light, proximity in calls |
| Charging | ✅ Samsung AFC 9 V, about 7.5 W; the driver has no battery temperature limit, so the current is kept at 2100 mA |
| USB OTG | ⚠️ stick, headphones and headset work; before UEFI 12 the phone did not start with a USB device connected; since then it did in the tests, but this is not tested much |
| Sleep | ⚠️ Modern Standby works; incoming calls wake the screen, calls in Unigram do not |
| Thermal control | ⚠️ thermal zones report temperatures; throttling under load is not verified |
| CDSP | ❌ reports a crash at boot, no effect noticed |
| NFC, fingerprint | ❌ |

The state of earlier dates and the way there are in the [porting log (RU)](docs/ИНСТРУКЦИЯ.md).

## Facts collected so far

- Test phone: SM-M526BR with M526BRXXS7CYE1. The UEFI was made from the stock boot firmware M526BXXS7CYE1 (bootloader BIT 7); of its 128 modules 126 are identical in the BR firmware, the other two are not used, XBL `BOOT.MXF.1.0-00872-LAHAINA-2`, one UEFI firmware volume in `xbl.elf`
  at offset 0x9d000 (2 564 096 bytes), a second volume in `imagefv.elf` (8 MiB).
- A52s UEFI release 1.0.3 is built for A528BXXSBGYC1 (BIT 11).
