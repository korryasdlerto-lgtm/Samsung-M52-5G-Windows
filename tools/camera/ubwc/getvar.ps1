$src=@"
using System;using System.Runtime.InteropServices;
public class FV{
[DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]public static extern uint GetFirmwareEnvironmentVariableExW(string n,string g,byte[] b,uint s,out uint a);
[DllImport("advapi32.dll",SetLastError=true)]static extern bool OpenProcessToken(IntPtr h,uint a,out IntPtr t);
[DllImport("advapi32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern bool LookupPrivilegeValueW(string s,string n,out long l);
[StructLayout(LayoutKind.Sequential,Pack=4)]struct TP{public int c;public long l;public int a;}
[DllImport("advapi32.dll",SetLastError=true)]static extern bool AdjustTokenPrivileges(IntPtr t,bool d,ref TP p,int l,IntPtr a,IntPtr b);
[DllImport("kernel32.dll")]static extern IntPtr GetCurrentProcess();
public static int Priv(){IntPtr t;OpenProcessToken(GetCurrentProcess(),0x28,out t);TP p=new TP();p.c=1;p.a=2;LookupPrivilegeValueW(null,"SeSystemEnvironmentPrivilege",out p.l);AdjustTokenPrivileges(t,false,ref p,0,IntPtr.Zero,IntPtr.Zero);return Marshal.GetLastWin32Error();}
}
"@
Add-Type $src
"priv $([FV]::Priv())"
foreach($v in @(@('UEFIDisplayInfo','{9042a9de-23dc-4a38-96fb-7aded080516a}'),@('BootOrder','{8be4df61-93ca-11d2-aa0d-00e098032b8c}'),@('SecureBoot','{8be4df61-93ca-11d2-aa0d-00e098032b8c}'))){
 $b=New-Object byte[] 1024;$a=0;$n=[FV]::GetFirmwareEnvironmentVariableExW($v[0],$v[1],$b,1024,[ref]$a);$e=[Runtime.InteropServices.Marshal]::GetLastWin32Error()
 "$($v[0]) len=$n attr=$a err=$e"; if($n){ ($b[0..($n-1)]|%{$_.ToString('x2')}) -join '' }
}
