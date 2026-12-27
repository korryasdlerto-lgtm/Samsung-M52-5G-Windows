#!/bin/sh
# M52 release UEFI: samsung-m52xq + reboot-to-recovery driver + panel XML in the DSDT (GPU) + MPSS_EFS at the stock M52 address
# + the hypervisor's answer in the ACPI table "M52E". A plain tools/build-m52xq.sh has none of these.
# usage: build-release.sh <out.img>     run from the folder that holds mu_aloha_platforms/ and Samsung-M52-5G-Guides/
# M52_BUILD_SCRIPT: another build script (default tools/build-m52xq.sh); M52_BUILD_BACKEND=docker|local as there.
# Needs AndromedaPkg/Driver/M52RebootModeDxe in the tree (tools/drivers/m52-reboot-mode). All changed tree files are restored on exit.
[ "$#" = 1 ] || { echo "usage: $0 <out.img>" >&2; exit 2; }
OUT=$1; T=Samsung-M52-5G-Guides/tools; G=$T/uefi-panel-modem; BUILD=${M52_BUILD_SCRIPT:-$T/build-m52xq.sh}
[ -d mu_aloha_platforms ] && [ -d "$G" ] || { echo "run from the folder that holds mu_aloha_platforms/ and Samsung-M52-5G-Guides/" >&2; exit 1; }
[ ! -e "$OUT" ] || { echo "exists: $OUT" >&2; exit 1; }
A=mu_aloha_platforms/Platforms/AndromedaPkg; D=mu_aloha_platforms/Platforms/KodiakPkg/Device/samsung-m52xq
L=mu_aloha_platforms/Silicon/QC/Sm7325/QcomPkg/Library/RFSProtectionLib
[ -e $A/Driver/M52RebootModeDxe/M52RebootModeDxe.inf ] || { echo "copy tools/drivers/m52-reboot-mode to $A/Driver/M52RebootModeDxe first" >&2; exit 1; }
F1=$D/DXE.inc; F2=$A/Andromeda.dsc.inc; F3=$D/ACPI/DSDT.aml; F4=$D/Library/PlatformMemoryMapLib/PlatformMemoryMapLib.c
F5=$L/RFSProtectionLib.c; F6=$L/RFSProtectionLib.inf
O=$(mktemp -d); n=0; for f in $F1 $F2 $F3 $F4 $F5 $F6; do n=$((n+1)); cp $f "$O/$n" || exit 1; done
sha256sum $F1 $F2 $F3 $F4 $F5 $F6 > "$O/sums"
restore() { n=0; for f in $F1 $F2 $F3 $F4 $F5 $F6; do n=$((n+1)); cp "$O/$n" $f; done; sha256sum -c --quiet "$O/sums" && echo "tree restored"; }
trap restore EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
python3 -I $G/patch_pcfg.py $F3 $G/Panel_s6e3hab_amb667an01_v3.xml "$O/dsdt.aml" || exit 1
cp $F4 "$O/map.c"; python3 -I $G/patch-efs.py "$O/map.c" || exit 1
cp "$O/dsdt.aml" $F3; cp "$O/map.c" $F4
python3 -I $G/patch_rfs_diag.py $F5 $F6 || exit 1
printf '\n# M52 (temporary): reboot to recovery from Windows\nINF AndromedaPkg/Driver/M52RebootModeDxe/M52RebootModeDxe.inf\n' >> $F1
sed -i 's#^\(\s*\)AndromedaPkg/Driver/SmBiosTableDxe/SmBiosTableDxe.inf.*$#&\n\1AndromedaPkg/Driver/M52RebootModeDxe/M52RebootModeDxe.inf#' $F2
[ "$(grep -c M52RebootMode $F1)$(grep -c M52RebootMode $F2)" = 11 ] || { echo "reboot driver not added" >&2; exit 1; }
sh "$BUILD" "$OUT" release
