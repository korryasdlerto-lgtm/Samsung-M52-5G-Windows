# m52-pil: PIL memory layout of the M52 in the install image

## Why

The A52s extension INFs `A52s_pilext.inf` and `A52s_subsys_ext.inf` write the A52s PIL layout when Windows Setup installs the PIL device `ACPI\QCOM06E0`.
The M52 UEFI (from 09.12.2026, also v8 te4-l17b-amp) has `MPSS_EFS` (modem rmtfs buffer) at `0x9C900000–0x9CB80000`.
The A52s default `DHMS 0x9C700000 + 0x600000` overlaps it, and `HypProtectionEnabled = 1` lets the hypervisor take that memory away from Windows.

Until 12.12.2026 `C:\m52tcm\install.cmd` fixed the values in the registry after the first boot.
On a fresh install (image v4) Setup ran with the A52s values. The device installs ended with 18,552 WHEA errors in 3 s, then the phone rebooted and showed "Компьютер неожиданно перезагрузился…" (logs: `Win11/v4-firstboot-20261212`).

## What is changed (image v1-v1)

| Value | A52s INF | M52 (working install) |
|---|---|---|
| `SubsystemLoad\ADSP MemoryAddress` | 0x84700000 | 0x86700000 |
| `SubsystemLoad\VENUS MemoryAddress` | 0x8AD00000 | 0x8B200000 |
| `SubsystemLoad\EVA MemoryAddress` | 0x8B200000 | 0x9CD00000 |
| `SubsystemLoad\DHMS MemoryAddress` | 0x9C700000 | 0x9D200000 |
| `PilConfig HypProtectionEnabled` | 1 | 0 |
| `PilConfig DoNotReturnMemoryToHLOS` | 0 | 1 |
| `QSM\DHMSS MemClientInfo` (A52s_subsys_ext.inf) | Diag 0x9C700000 | Diag 0x9D200000 |

The INF is changed in two places: in the DriverStore folder and in its published copy (`oem24.inf` / `oem20.inf`).
There is no `.PNF` for these two packages.

## Signature

The changed INFs need new catalogs:

1. `make_cat_when.py` builds the catalog with ThisUpdate `240101000000Z`.
2. `osslsigncode sign -time 1704067200` signs it with the certificate **m52 Test Signing 3**:
   - SHA1 `71C5B9680C7F9D1AD9C1D9A5A6FD2D9ED46CBD52`;
   - valid 2020-01-01 to 2040-01-01.
3. The certificate goes offline into `SOFTWARE\Microsoft\SystemCertificates\ROOT` and `TrustedPublisher`. The Blob holds property 3 (SHA1) and property 32 (DER).

Why a new certificate: during Setup the phone clock is still 01.04.2024. "m52 Test Signing 2" is only valid from 01.12.2026.
The private key stays on the build PC only.

If Windows still rejects the changed packages, the fallback is safe:
- the PIL device gets no A52s layout, so DHMS is not loaded;
- install.cmd writes the same values after OOBE.

## Files

- `patch-pil-inf.py`: changes the two INFs in place. Running it on the originals gives exactly the files in image v1-v1.
- `make_cat_when.py`: copy of `m52-audio/make_cat_any.py` with a fixed catalog time (`M52_CAT_TIME`).
