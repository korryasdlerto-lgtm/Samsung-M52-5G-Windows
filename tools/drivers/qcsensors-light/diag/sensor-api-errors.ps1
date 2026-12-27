[Console]::OutputEncoding=[Text.Encoding]::UTF8;$ProgressPreference='SilentlyContinue'
Add-Type -TypeDefinition @'
using System;using System.Runtime.InteropServices;using System.Threading;using System.Text;
[ComImport,Guid("BD77DB67-45A8-42DC-8D00-6DCF15F8377A"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]public interface IM{[PreserveSig]int ByCat(ref Guid g,out IntPtr c);[PreserveSig]int ByType(ref Guid g,out IntPtr c);[PreserveSig]int ById(ref Guid g,out IntPtr s);}
public static class Q{
[DllImport("kernel32.dll",CharSet=CharSet.Unicode)]static extern IntPtr CreateFileMappingW(IntPtr f,IntPtr a,int p,int h,int l,string n);
[DllImport("kernel32.dll")]static extern IntPtr MapViewOfFile(IntPtr h,int a,int oh,int ol,IntPtr n);
static volatile bool stop;static int me=System.Diagnostics.Process.GetCurrentProcess().Id;
static void Say(string s){lock(typeof(Q))Console.WriteLine(s);}
public static void Run(){IntPtr v=MapViewOfFile(CreateFileMappingW(new IntPtr(-1),IntPtr.Zero,4,0,4096,"DBWIN_BUFFER"),4,0,0,IntPtr.Zero);
var br=new EventWaitHandle(false,EventResetMode.AutoReset,"DBWIN_BUFFER_READY");var dr=new EventWaitHandle(false,EventResetMode.AutoReset,"DBWIN_DATA_READY");
Thread l=new Thread(()=>{while(!stop){br.Set();if(dr.WaitOne(300)&&Marshal.ReadInt32(v)==me)Say("  DBG "+Marshal.PtrToStringAnsi(new IntPtr(v.ToInt64()+4)).Trim());}});l.Start();
Thread t=new Thread(()=>{IM m=(IM)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("77A1C827-FCD2-4689-8915-9D613CC5FA3E")));
string[,] a={{"prox","5220DAE9-3179-4430-9F90-06266D2A34DE"},{"light","97F115C8-599A-4153-8894-D2D12899918A"}};
for(int i=0;i<2;i++){IntPtr p;Guid g=new Guid(a[i,1]);Say("> "+a[i,0]);int h=m.ByType(ref g,out p);Thread.Sleep(500);Say("< "+a[i,0]+" "+h.ToString("x"));}});t.SetApartmentState(ApartmentState.MTA);t.Start();t.Join();
Thread.Sleep(500);stop=true;l.Join();}}
'@
[Q]::Run();"DONE"
