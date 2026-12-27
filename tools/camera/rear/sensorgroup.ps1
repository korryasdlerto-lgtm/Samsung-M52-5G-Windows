# M52: MFCreateSensorGroup and profile check for both cameras. Read only.
$src=@'
using System; using System.Runtime.InteropServices; using System.Text;
public static class SG {
 [DllImport("mfplat.dll")] static extern int MFStartup(uint v,uint f);
 [DllImport("mfsensorgroup.dll",CharSet=CharSet.Unicode)] static extern int MFCreateSensorGroup(string s,out IntPtr p);
 [DllImport("mfsensorgroup.dll",CharSet=CharSet.Unicode)] static extern int MFCreateSensorProfile(ref Guid t,uint i,string c,out IntPtr p);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int CntD(IntPtr t,out uint n);
 [UnmanagedFunctionPointer(CallingConvention.StdCall,CharSet=CharSet.Unicode)] delegate int FltD(IntPtr t,uint s,[MarshalAs(UnmanagedType.LPWStr)]string f);
 [UnmanagedFunctionPointer(CallingConvention.StdCall,CharSet=CharSet.Unicode)] delegate int BlkD(IntPtr t,[MarshalAs(UnmanagedType.LPWStr)]string f);
 static T V<T>(IntPtr o,int i){ return (T)(object)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(o),i*IntPtr.Size),typeof(T)); }
 public static string Start(){ return "MFStartup 0x"+MFStartup(0x20070,0).ToString("X8"); }
 public static string Group(string s){ IntPtr p; int h=MFCreateSensorGroup(s,out p); if(p!=IntPtr.Zero) Marshal.Release(p); return "0x"+h.ToString("X8"); }
 public static string Prof(Guid g,uint i,string c,string[] f,string b){ IntPtr p; var r=new StringBuilder(); int h=MFCreateSensorProfile(ref g,i,c,out p); r.Append("create 0x"+h.ToString("X8")); if(h<0) return r.ToString();
  int bad=0; foreach(var x in f){ int k=x.IndexOf(':'); uint pin=uint.Parse(x.Substring(3,k-3)); h=V<FltD>(p,4)(p,pin,x.Substring(k+1)); if(h<0){ bad++; r.Append(" | "+x+" -> 0x"+h.ToString("X8")); } }
  if(b!=null){ foreach(var q in b.Split(';')){ h=V<BlkD>(p,6)(p,q); if(h!=0) r.Append(" | block "+q+" -> 0x"+h.ToString("X8")); } }
  r.Append(" filters "+f.Length+" bad "+bad); Marshal.Release(p); return r.ToString(); }
}
'@
Add-Type -TypeDefinition $src; [SG]::Start()
$kn=@{KSCAMERAPROFILE_Legacy='B4894D81-62B7-4EEC-8740-80658C4A9D3E';KSCAMERAPROFILE_VideoRecording='A0E517E8-8F8C-4F6F-9A57-46FC2F647EC0';KSCAMERAPROFILE_HighQualityPhoto='32440725-961B-4CA3-B5B2-854E719D9E1B';KSCAMERAPROFILE_BalancedVideoAndPhoto='6B52B017-42C7-4A21-BFE3-23F009149887';KSCAMERAPROFILE_VideoConferencing='C5444A88-E1BF-4597-B2DD-9E1EAD864BB8';KSCAMERAPROFILE_PhotoSequence='02399D9D-4EE8-49BA-BC07-5FF156531413';KSCAMERAPROFILE_FaceAuth_Mode='81361B22-700B-4546-A2D4-C52E907BFC27';KSCAMERAPROFILE_HighFrameRate='566E6113-8C35-48E7-B89F-D23FDC1219DC'}
$cat='{e5323777-f976-4f5b-9b55-b94699c46e44}'; $dev='DISPLAY#QCOM_AVStream_7280#3&eda6426&0&UID32768#'
$root=[Microsoft.Win32.Registry]::LocalMachine.OpenSubKey("SYSTEM\CurrentControlSet\Control\DeviceClasses\$cat\##?#$dev$cat")
foreach($r in $root.GetSubKeyNames()|?{$_ -like '#{*'}){
 "=== $($r.Substring(0,10)) group "+[SG]::Group("\\?\$dev$cat\"+$r.Substring(1))
 $dp=$root.OpenSubKey("$r\Device Parameters"); "  values: "+($dp.GetValueNames() -join ', ')
 $pr=$dp.OpenSubKey('Profiles')
 foreach($n in $pr.GetSubKeyNames()){ $k=$pr.OpenSubKey($n); $a=$n.Split(','); $g=$a[0]; if($kn[$g]){$g=$kn[$g]}
  $f=@($k.GetValueNames()|?{$_ -like 'MTF*'}|%{[string]$k.GetValue($_)})
  "  $n : "+[SG]::Prof([guid]$g,[uint32]$a[1],$k.GetValue('Constraint'),[string[]]$f,$k.GetValue('BlockedControls')) } }
