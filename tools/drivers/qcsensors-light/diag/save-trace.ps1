[Console]::OutputEncoding=[Text.Encoding]::UTF8
$ProgressPreference='SilentlyContinue'
Add-Type -TypeDefinition @'
using System;using System.Runtime.InteropServices;
public static class Tr{[DllImport("advapi32.dll",CharSet=CharSet.Unicode)]static extern int ControlTraceW(ulong h,string n,IntPtr p,int c);
public static string Go(string n,string f,int c){int z=120+4096;IntPtr p=Marshal.AllocHGlobal(z);for(int i=0;i<z;i++)Marshal.WriteByte(p,i,0);
Marshal.WriteInt32(p,0,z);Marshal.WriteInt32(p,44,0x20000);Marshal.WriteInt32(p,112,120);Marshal.WriteInt32(p,116,120+2048);
if(f!=null){char[] a=f.ToCharArray();Marshal.Copy(a,0,new IntPtr(p.ToInt64()+120),a.Length);}
int r=ControlTraceW(0,n,p,c);string s="rc="+r+" bufKB="+Marshal.ReadInt32(p,48)+" mode=0x"+Marshal.ReadInt32(p,64).ToString("x")+" buffers="+Marshal.ReadInt32(p,80)+" lost="+Marshal.ReadInt32(p,88)+" file="+Marshal.PtrToStringUni(new IntPtr(p.ToInt64()+120));Marshal.FreeHGlobal(p);return s;}}
'@
$d='C:\m52tcm\trace'
[void][IO.Directory]::CreateDirectory($d)
foreach($n in ,'qcSensors'){"$n query "+[Tr]::Go($n,$null,0)
$f="$d\$n.etl"; if([IO.File]::Exists($f)){"$f exists, not overwritten"}else{"$n flush "+[Tr]::Go($n,$f,3)}
if([IO.File]::Exists($f)){"size $((New-Object IO.FileInfo $f).Length)"}}
$o=Get-CimInstance Win32_OperatingSystem
"boot $($o.LastBootUpTime.ToString('s')) now $($o.LocalDateTime.ToString('s'))"
