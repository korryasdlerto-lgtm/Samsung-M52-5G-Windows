# audio-default-v5.ps1: runs once at the first logon after v5.cmd (RunOnce). M52 loudspeaker = default for normal sound, earpiece stays default for calls at 100 %.
# Finds the devices by form factor (1 = speakers, 6 = handset), so the Windows language does not matter. -State only prints. Log: %TEMP%\m52audio-default.log
param([switch]$State)
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
[ComImport,Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class ME7{}
[ComImport,Guid("870af99c-171d-4f9e-af0d-e63df40c2bc9")] class PC7{}
[Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IME7{ int Enum(int f,int m,out IntPtr p); int Def(int f,int r,out IMD7 d); int Get([MarshalAs(UnmanagedType.LPWStr)] string id,out IMD7 d); }
[Guid("D666063F-1587-4E43-81F1-B948E807363F"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IMD7{ int Act(ref Guid i,int c,IntPtr p,[MarshalAs(UnmanagedType.IUnknown)] out object o); int Props(int a,out IntPtr p); int GetId([MarshalAs(UnmanagedType.LPWStr)] out string s); }
[Guid("5CDF2C82-841E-4546-9722-0CF74078229A"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IV7{ int a(IntPtr p); int b(IntPtr p); int c(out uint n); int d(float f,IntPtr g); int SetS(float f,IntPtr g); int GetDb(out float v); int GetS(out float v); }
[Guid("f8679f50-850a-41cf-9c72-430f290290c8"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IPC7{ int a(); int b(); int c(); int d(); int e(); int f(); int g(); int h(); int i(); int j(); int SetDef([MarshalAs(UnmanagedType.LPWStr)] string id,int role); }
public static class A7{
 static IME7 E(){ return (IME7)new ME7(); }
 public static string Def(int f,int r){ IMD7 d; if(E().Def(f,r,out d)!=0) return "none"; string s; d.GetId(out s); return s; }
 public static int Set(string id,int r){ return ((IPC7)new PC7()).SetDef(id,r); }
 static IV7 V(string id){ IMD7 d; Marshal.ThrowExceptionForHR(E().Get(id,out d)); object o; Guid g=typeof(IV7).GUID; Marshal.ThrowExceptionForHR(d.Act(ref g,1,IntPtr.Zero,out o)); return (IV7)o; }
 public static float Vol(string id){ float v; V(id).GetS(out v); return v; }
 public static int SetVol(string id,float v){ return V(id).SetS(v,IntPtr.Zero); } }
'@
$root='HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render'; $log=Join-Path $env:TEMP 'm52audio-default.log'
function Find($form){ foreach($k in Get-ChildItem $root){ if((Get-ItemProperty $k.PSPath).DeviceState -ne 1){ continue }; $p=Get-ItemProperty "$($k.PSPath)\Properties"
  if($p.'{1da5d803-d492-4edd-8c23-e0c0ffee7f0e},0' -eq $form -and "$($p.'{b3f8fa53-0004-438e-9003-51a46e139bfc},6')" -match 'M52'){ return "{0.0.0.00000000}.$($k.PSChildName)" } } }
$spk=$null; $ear=$null
for($i=0;$i -lt 60;$i++){ $spk=Find 1; $ear=Find 6; if(($spk -and $ear) -or $State){ break }; Start-Sleep 5 }
$r="speaker=$spk earpiece=$ear before: $([A7]::Def(0,0)) $([A7]::Def(0,1)) $([A7]::Def(0,2))"
if(-not $State){ if($spk -and $ear){ $r+=" set: $([A7]::Set($spk,0)) $([A7]::Set($spk,1)) $([A7]::Set($ear,2)) volume $([A7]::SetVol($ear,1.0))" } else { $r+=' device not found, nothing changed' }; "$(Get-Date) $r" | Out-File $log -Append }
$r
