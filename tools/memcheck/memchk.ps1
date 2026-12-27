# Elevated PowerShell over ssh. Did TrustZone write its RPMB record into memory that Windows owns? Reads only, changes nothing.
# Default: UEFI v14 left the addresses of its former TrustZone buffers in the ACPI table M52T; only those pages are looked at.
# -All: the start of every RAM page (needed with UEFI v13, which has no M52T). RISK: a page that a driver has handed to TrustZone or
#       to another processor may not be readable, then the phone resets. Only with the consent of the owner.
# The service m52memchk is created for the run and removed at the end. The .sys file stays.
param([switch]$All)
$ErrorActionPreference='Stop'; $sys=Join-Path $PSScriptRoot 'm52memchk.sys'
if((Get-FileHash $sys).Hash -ne '3D22986F33C11600A355BC4169039D83FC4C397E5619C26613A3EAC68A275864'){ 'ERR hash of m52memchk.sys'; exit }
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class MC {
 [DllImport("kernel32",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr CreateFileW(string n,uint a,uint s,IntPtr p,uint d,uint f,IntPtr t);
 [DllImport("kernel32",SetLastError=true)] static extern bool DeviceIoControl(IntPtr h,uint c,byte[] i,int il,byte[] o,int ol,out int n,IntPtr v);
 [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
 [DllImport("kernel32",SetLastError=true)] static extern uint GetSystemFirmwareTable(uint p,uint id,byte[] b,uint n);
 public static byte[] Table(){ uint n=GetSystemFirmwareTable(0x41435049,0x5432354D,null,0); if(n==0) return new byte[0]; byte[] b=new byte[n]; GetSystemFirmwareTable(0x41435049,0x5432354D,b,n); return b; }
 public static byte[] Check(ulong page,uint pages){ IntPtr h=CreateFileW(@"\\.\m52memchk",0xC0000000,3,IntPtr.Zero,3,0,IntPtr.Zero); if(h==new IntPtr(-1)) throw new Exception("open "+Marshal.GetLastWin32Error());
  try { byte[] i=new byte[16]; BitConverter.GetBytes(page).CopyTo(i,0); BitConverter.GetBytes(pages).CopyTo(i,8); byte[] o=new byte[4504]; int n;
   if(!DeviceIoControl(h,0x8000A044,i,16,o,o.Length,out n,IntPtr.Zero)) throw new Exception("ioctl "+Marshal.GetLastWin32Error()); return o; } finally { CloseHandle(h); } }
}
'@
$script:found=0; $script:ram=0; $script:bad=0; $script:top=[uint64]0
function Look([uint64]$page,[uint32]$count){
  $r=[MC]::Check($page,$count); $script:ram+=[BitConverter]::ToUInt32($r,0); $script:bad+=[BitConverter]::ToUInt32($r,8)
  $n=[BitConverter]::ToUInt32($r,12); $script:found+=$n; $script:top=[BitConverter]::ToUInt64($r,16)
  for($k=0;$k -lt [Math]::Min($n,8);$k++){ $b=24+560*$k; $kind=[BitConverter]::ToUInt32($r,$b+8); $h=$b+16
    $nonce=0; for($j=0x1fc;$j -lt 0x20c;$j++){ if($r[$h+$j]){ $nonce++ } }
    '  RECORD at 0x{0:X}: {1}, request type {2:x2}{3:x2}, nonce bytes set {4}/16' -f [BitConverter]::ToUInt64($r,$b),$(if($kind -eq 2){'full header'}else{'header without the first 8 bytes'}),$r[$h+0x216],$r[$h+0x217],$nonce }
}
$up=[int]((Get-Date)-(Get-CimInstance Win32_OperatingSystem).LastBootUpTime).TotalSeconds
"uptime $up s" + $(if($up -lt 90){' : TOO EARLY, TrustZone writes at 55..75 s, run again after 90 s'}else{''})
$tab=[MC]::Table(); $pagesToCheck=@()
if($tab.Length -lt 72+4){ 'M52T: no table (UEFI older than v14)' } else {
  $u={ param($o) [BitConverter]::ToUInt32($tab,36+$o) }
  'M52T: scm found {0}, signalled {1} (status 0x{2:x}), check ran {3}, listeners before {4}, after {5}' -f (& $u 4),(& $u 8),[BitConverter]::ToUInt64($tab,60),(& $u 12),(& $u 16),(& $u 20)
  for($q=0;$q -lt [Math]::Min((& $u 16),10);$q++){ $e=68+16*$q; $id=[BitConverter]::ToUInt32($tab,$e); $size=[BitConverter]::ToUInt32($tab,$e+4); $pa=[BitConverter]::ToUInt64($tab,$e+8)
    '  listener 0x{0:x}: buffer 0x{1:X}, size 0x{2:x}' -f $id,$pa,$size
    if($pa -and $size){ $first=[uint64][Math]::Floor($pa/4096); $pagesToCheck+=,@($first,[uint32]([Math]::Floor(($pa+$size-1)/4096)-$first+1)) } } }
try {
  if(-not (Get-Service m52memchk -EA 0)){ sc.exe create m52memchk type= kernel start= demand binPath= $sys | Out-Null }
  sc.exe start m52memchk | Select-String 'FAILED|\d{3,}:' | % { "$_" }
  foreach($t in $pagesToCheck){ $before=$script:ram; Look $t[0] ([Math]::Min($t[1],0x4000)); '  0x{0:X}: {1} pages, {2} of them in the RAM of Windows' -f ($t[0]*4096),$t[1],($script:ram-$before) }
  if($All){ $sw=[Diagnostics.Stopwatch]::StartNew(); $script:found=0; $script:ram=0; $script:bad=0; $page=[uint64]0
    do { Look $page 0x4000; $page+=0x4000 } while($page -lt $script:top); "full scan: $($sw.ElapsedMilliseconds) ms" }
  if(-not $script:ram){ 'RESULT: nothing was checked' } else { "RESULT: pages $($script:ram), unreadable $($script:bad), records $($script:found)" }
} catch { 'ERR ' + $_.Exception.Message } finally { sc.exe stop m52memchk | Out-Null; sc.exe delete m52memchk | Out-Null }
'ALL READ'
