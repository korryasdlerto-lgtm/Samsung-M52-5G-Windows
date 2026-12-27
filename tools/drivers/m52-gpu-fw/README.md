# GPU firmware for Windows on the M52 (qcdx7280 package)

The Adreno package from the A52s brings two firmware files signed for the A52s. The M52 TrustZone rejects them
(PAS error 0xFFCFFFBB). On the working phone they were replaced with the M52's own files:

| File in the package | M52 source | SHA-256 (working phone) |
|---|---|---|
| `qcdxkmsuc7280.mbn` (zap, PAS 0xd) | `a660_zap.mdt/.b00/.b01/.b02` from `/vendor/firmware_mnt/image/`, built with `make-zap-mbn.py` | `37eb5f5d…` |
| `qcvss7280.mbn` (Venus video, PAS 9) | `vpu20_1v.mbn` from the M52 firmware | `c130b56f…` |

After replacing files the catalog `qcdx7280.cat` must be made again (`tools/drivers/m52-audio/make_cat_any.py`, ID `ACPI\VEN_QCOM&DEV_0A36`) and signed.

```
python3 make-zap-mbn.py /path/to/firmware qcdxkmsuc7280.mbn
```

The install archive v4 … v1-v3 had the A52s files in `C:\m52tcm\gpu` by mistake (fixed in v1-v4, see docs/ИНСТРУКЦИЯ.md).
Before packing an archive always run `tools/installer/check-image-vs-phone.sh`.
