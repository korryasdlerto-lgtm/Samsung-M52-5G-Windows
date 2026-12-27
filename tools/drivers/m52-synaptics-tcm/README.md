# m52tcm: Synaptics S3908 touch driver for Windows ARM64

The Galaxy A52s package contains a driver for another touch controller, which hangs the boot on the M52. This KMDF + VHF driver reads the Synaptics S3908 over I2C and reports touches to Windows. It works on the phone since 2026-12-02 and is part of the install archive.

## How it works

- Matches `ACPI\SYNA3908`. The DSDT of our UEFI exposes `TSC1` with this ID and the I2C address `0x4B` on `\_SB.IC14`.
- Switches the power on through GPIO 106 and resets the chip through GPIO 105.
- Reads the touch reports (`0xC1`) on every interrupt and passes them to Windows as a HID touchscreen.
- Since 1.0.2: if the chip does not answer at start, the driver repeats the power cycle every 2 s for up to 60 s. The result is in the registry key of the device: `InitRound`, `InitOk`, `InitReadStatus`, `InitIsrCount`.

`LowerFilters = vhf` in the INF is required. Without it there is no touch on the first setup screen.

## Build

On a Windows PC with the WDK 10.0.26100 and the "MSVC v143 ARM64 build tools": run `build-manual.ps1`. It compiles `m52tcm.c` with `cl.exe` and `link.exe`, without a Visual Studio project. Sign the result with your own test certificate.

## Install

```bat
pnputil /add-driver m52tcm.inf /install
```

Windows must run with test signing on and trust the certificate. How the driver gets into a system without working touch: [porting log (RU)](../../../docs/ИНСТРУКЦИЯ.md), sections 19 and 20.

Earlier versions of the source are in `history/`.
