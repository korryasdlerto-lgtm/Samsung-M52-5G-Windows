# M52: lists the media types of every stream of both cameras through IMFMediaSource. Read only, no streaming.
$src=@'
using System; using System.Runtime.InteropServices; using System.Text; using System.Collections.Generic;
public static class MT {
 [DllImport("mfplat.dll")] static extern int MFStartup(uint v,uint f);
 [DllImport("mfplat.dll")] static extern int MFCreateAttributes(out IntPtr a,uint n);
 [DllImport("mf.dll")] static extern int MFCreateDeviceSource(IntPtr a,out IntPtr s);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int SetG(IntPtr t,ref Guid k,ref Guid v);
 [UnmanagedFunctionPointer(CallingConvention.StdCall,CharSet=CharSet.Unicode)] delegate int SetS(IntPtr t,ref Guid k,[MarshalAs(UnmanagedType.LPWStr)]string v);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int GetU64(IntPtr t,ref Guid k,out ulong v);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int GetG(IntPtr t,ref Guid k,out Guid v);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int Out1(IntPtr t,out IntPtr p);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int OutU(IntPtr t,out uint n);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int SD(IntPtr t,uint i,out int sel,out IntPtr p);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int MTI(IntPtr t,uint i,out IntPtr p);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int V0(IntPtr t);
 static T V<T>(IntPtr o,int i){ return (T)(object)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(o),i*IntPtr.Size),typeof(T)); }
 public static string Run(string link){
  var sb=new StringBuilder(); MFStartup(0x20070,0); IntPtr a,s; MFCreateAttributes(out a,2);
  Guid kT=new Guid("c60ac5fe-252a-478f-a0ef-bc8fa5f7cad3"),vT=new Guid("8ac3587a-4ae7-42d8-99e0-0a6013eef90f"),kL=new Guid("58f0aad8-22bf-4f8a-bb3d-d2c4978c6e2f");
  V<SetG>(a,24)(a,ref kT,ref vT); V<SetS>(a,25)(a,ref kL,link);
  int h=MFCreateDeviceSource(a,out s); sb.AppendLine("source 0x"+h.ToString("X8")); if(h<0) return sb.ToString();
  IntPtr pd; h=V<Out1>(s,8)(s,out pd); uint n; 
  Guid kS=new Guid("1652c33d-d6b2-4012-b834-72030849a37d"),kR=new Guid("c459a2e8-3d2c-4e44-b132-fee5156c7bb0"),kU=new Guid("f7e34c9a-42e8-4714-b74b-cb29d72c35e5");
  V<OutU>(pd,33)(pd,out n); sb.AppendLine("pd 0x"+h.ToString("X8")+" streams "+n);
  for(uint i=0;i<n;i++){ int sel; IntPtr d,mh; V<SD>(pd,34)(pd,i,out sel,out d); uint id; V<OutU>(d,33)(d,out id); V<Out1>(d,34)(d,out mh); uint c; V<OutU>(mh,4)(mh,out c);
   for(uint j=0;j<c;j++){ IntPtr t; if(V<MTI>(mh,5)(mh,j,out t)<0) continue; ulong z,r; Guid u; V<GetU64>(t,8)(t,ref kS,out z); V<GetU64>(t,8)(t,ref kR,out r); V<GetG>(t,10)(t,ref kU,out u);
    byte[] b=u.ToByteArray(); string f=Encoding.ASCII.GetString(b,0,4);
    sb.AppendLine("S"+id+" "+(z>>32)+"x"+(z&0xffffffff)+" "+(r>>32)+"/"+(r&0xffffffff)+" "+f); Marshal.Release(t); } }
  V<V0>(s,12)(s); Marshal.Release(s); return sb.ToString(); }
}
'@
Add-Type -TypeDefinition $src
$c='{e5323777-f976-4f5b-9b55-b94699c46e44}'
foreach($g in '{4FAEAFD4-041B-4E46-85FD-400473891182}','{5584F823-3830-4CFD-947F-78DE17A8B14C}'){ "=== $g"; [MT]::Run("\\?\DISPLAY#QCOM_AVStream_7280#3&eda6426&0&UID32768#$c\$g") }
