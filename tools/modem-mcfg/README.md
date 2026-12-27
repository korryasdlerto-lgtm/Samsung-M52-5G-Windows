# Modem configuration files (MCFG) of the M52

The A52s driver package brings the A52s MCFG files. They are signed under another Samsung root certificate (`2169476b…`) than the M52 modem firmware and its own MCFG files (`a3c65935…`). With them the M52 modem crashed after 7-9 minutes: `mcfg_auth_img_verify() failed with error '1'`.

`prepare.py` maps each file of the installed package to the file with the same modem path in the phone's `modem` partition; `swap-mcfg.sh` installs the set from TWRP or rolls it back (35 files, hashes in `manifest.txt`). The registry is not changed. Nine files do not exist on the M52 and stay as they are.

The firmware files are not in this repository; take them from your own phone:

```
mkdir -p work/mcfg                                        # work/modem.img: copy of the modem partition
mcopy -s -i work/modem.img ::/image/modem_pr/mcfg ::/image/modem_pr/so ::/image/kodiak/qdsp6m.qdb work/mcfg/
cp A52s_mcfg_subsys_ext.inf work/a52s_mcfg.inf.txt        # as UTF-8 text with LF line ends
python3 prepare.py work <A52s ModemConfig folder> <M52 qcmpss7280.mbn>    # writes work/new and work/manifest.txt
```

**Result (2026-12-10).** One boot with the `qcipa` service off: no modem crash in 916 s.

Next boot, with `qcipa` on: the SIM is read, the modem registers and mobile data works; no crash in 1144 s (the earlier crash came between 407 and 539 s).
