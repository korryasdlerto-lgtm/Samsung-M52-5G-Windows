#!/bin/sh
# M52 UEFI v14 26.12.2026 (tzlisten): v13 plog + M52TzListenerDxe (removes the TrustZone listeners at ExitBootServices), nothing else changed.
# Was: M52 UEFI v13 25.12.2026 (plog): v12 pwrkey + ss_plog 0xF0900000 2 MB reserved in the memory map (patch-plog.py), nothing else changed.
# Was: M52 UEFI 18.12.2026 (pwrkey): v11 s2mp + PmicDxeLa without the power-key shutdown (patch-pwrkey.py), nothing else changed.
# Was: M52 UEFI 14.12.2026 (s2mp): DSDT v11 = v9 + I2C1 (QUP0 SE0) + S2MP (S2MPB03 0x56, gpio15) (make-dsdt-s2mp.py), nothing else changed.
# Was (cam): v8 te4-l17b-amp with DSDT v9 (CAMP _DEP: PML0->PEP0, NSP0->PMIC, make-dsdt-cam.py).
# Was: M52 UEFI 11.12.2026: panel120-te4 + PEP vote for LDO17_B (WCD9385 vdd-buck, 1.7 V) with the audio device \_SB.AMP0 / M52A9878, m52audio (make-dsdt-l17b-amp.py).
# Base, panel120-te4: 20261210-sd-otg with the stock fhd120 panel init in the DSDT and a 4-line tear check start window (make-dsdt-120.py, make-dsdt-te4.py). The rest is the same build:
# M52 release UEFI 10.12.2026 = the 09.12 build + SdccDxe (M52 module + A52s patch) + SM5714 MUIC in the DSDT. Needs the OTG driver first!
# 09.12 build = gpupanel2 + MPSS_EFS at 0x9C900000 + hypervisor answer in ACPI "M52E" + panel XML v3 (120 Hz).
# All tree files are restored on exit.
P="$M52_PORT"; cd "$P" || exit 1
G=Win11/uefi-modem-20261209; N=Win11/uefi-sd-otg-20261210; Q=Win11/uefi-cam-20261214; OUT="$P/images/uefi-m52xq-20261226-te4-l17b-amp-s2mp-pwrkey-plog-tzlisten-release.img"; LOG=logs/build-tzlisten-20261226.log; K=Win11/uefi-pwrkey-20261218; L=Win11/uefi-plog-20261225; T=Win11/uefi-tzlisten-20261226
Z=mu_aloha_platforms/Platforms/AndromedaPkg/Driver/M52TzListenerDxe
[ ! -e "$Z" ] || { echo "exists: $Z"; exit 1; }
[ ! -e "$OUT" ] || { echo "exists: $OUT"; exit 1; }
D=mu_aloha_platforms/Platforms/KodiakPkg/Device/samsung-m52xq; R=mu_aloha_platforms/Silicon/QC/Sm7325/QcomPkg/Library/RFSProtectionLib
F1=$D/DXE.inc; F2=mu_aloha_platforms/Platforms/AndromedaPkg/Andromeda.dsc.inc; F3=$D/ACPI/DSDT.aml
F4=$D/Library/PlatformMemoryMapLib/PlatformMemoryMapLib.c; F5=$R/RFSProtectionLib.c; F6=$R/RFSProtectionLib.inf
F7=$D/APRIORI.inc; F8=$D/DXE.dsc.inc; F9=$D/Binaries/QcomPkg/Drivers/SdccDxe/SdccDxe.efi; F10=$D/PatchedBinaries/PmicDxeLa.efi
O=$(mktemp -d); n=0; for f in $F1 $F2 $F3 $F4 $F5 $F6 $F7 $F8 $F9 $F10; do n=$((n+1)); cp $f $O/$n || exit 1; done
sha256sum $F1 $F2 $F3 $F4 $F5 $F6 $F7 $F8 $F9 $F10 > $O/sums
restore() { n=0; for f in $F1 $F2 $F3 $F4 $F5 $F6 $F7 $F8 $F9 $F10; do n=$((n+1)); cp $O/$n $f; done; rm -f "$Z/M52TzListenerDxe.c" "$Z/M52TzListenerDxe.inf"; rmdir "$Z"; sha256sum -c --quiet $O/sums && echo "tree restored"; }
trap restore EXIT
printf '\n# M52 (temporary): reboot to recovery from Windows\nINF AndromedaPkg/Driver/M52RebootModeDxe/M52RebootModeDxe.inf\n' >> $F1
sed -i 's#^\(\s*\)AndromedaPkg/Driver/SmBiosTableDxe/SmBiosTableDxe.inf.*$#&\n\1AndromedaPkg/Driver/M52RebootModeDxe/M52RebootModeDxe.inf#' $F2
[ "$(grep -c M52RebootMode $F1)$(grep -c M52RebootMode $F2)" = 11 ] || { echo "reboot driver not added"; exit 1; }
mkdir "$Z" && cp $T/M52TzListenerDxe/M52TzListenerDxe.c $T/M52TzListenerDxe/M52TzListenerDxe.inf "$Z/" || exit 1
printf '\n# M52: remove the TrustZone listeners at ExitBootServices\nINF AndromedaPkg/Driver/M52TzListenerDxe/M52TzListenerDxe.inf\n' >> $F1
sed -i 's#^\(\s*\)AndromedaPkg/Driver/SmBiosTableDxe/SmBiosTableDxe.inf.*$#&\n\1AndromedaPkg/Driver/M52TzListenerDxe/M52TzListenerDxe.inf#' $F2
[ "$(grep -c M52TzListenerDxe.inf $F1)$(grep -c M52TzListenerDxe.inf $F2)" = 11 ] || { echo "listener driver not added"; exit 1; }
cp $F4 $O/map.c; python3 -I $G/patch-efs.py $O/map.c || exit 1; python3 -I $L/patch-plog.py $O/map.c || exit 1; cp $O/map.c $F4; cp $O/map.c $T/PlatformMemoryMapLib-built.c
python3 -I $G/patch_rfs_diag.py $F5 $F6 || exit 1
cp $Q/DSDT-m52-v11-s2mp.aml $F3
sed -i 's@^#\(\s*\)\(INF \)\?\(KodiakPkg/Device/$(TARGET_DEVICE)/Binaries/QcomPkg/Drivers/SdccDxe/SdccDxe.inf\)@\1\2\3@' $F1 $F7 $F8
[ "$(cat $F1 $F7 $F8 | grep -v '^#' | grep -c SdccDxe.inf)" = 3 ] || { echo "SdccDxe not enabled"; exit 1; }
cp $N/mod/SdccDxe.efi $F9
python3 -I $K/patch-pwrkey.py $F10 || exit 1
M52_BUILD_BACKEND=local sh $G/build-m52xq-py312.sh "$OUT" release > $LOG 2>&1; echo rc=$?
grep -a "PROGRESS - " $LOG | tail -1; grep -a -E ": error|error:|Error " $LOG | head -8 | cut -c1-220
[ -e "$OUT" ] && sha256sum "$OUT" | tee "$OUT.sha256"
