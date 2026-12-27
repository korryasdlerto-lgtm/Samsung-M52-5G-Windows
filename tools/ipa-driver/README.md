# Switch the IPA driver off from TWRP

`ipa-driver.sh off` renames `qcipa7280.sys` so that Windows cannot load it, `on` renames it back. It is the fallback for the case when Windows does not boot with the `qcipa` service enabled. **Not tested on the phone yet.**

After a blue screen or a forced power-off the NTFS volume may be unclean. The script then changes nothing. Do not reset the NTFS journal to get around this.

While Windows still boots, use the registry instead (administrator, then reboot):

```
reg add HKLM\SYSTEM\CurrentControlSet\Services\qcipa /v Start /t REG_DWORD /d 4 /f
```
