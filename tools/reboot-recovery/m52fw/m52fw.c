/* m52fw.exe: Galaxy M52 Windows helper, no CRT. MIT.
 *   m52fw            read OsIndicationsSupported / OsIndications (UEFI global variables)
 *   m52fw twrp       set OsIndications |= BOOT_TO_FW_UI and restart; the M52 UEFI (M52RebootModeDxe) turns that
 *                    restart into "reboot to recovery" (TWRP). Same as "shutdown /r /fw", which Windows refused (203).
 * Needs an administrator (SeSystemEnvironmentPrivilege, SeShutdownPrivilege). */
typedef unsigned short WCHAR; typedef unsigned int DWORD; typedef int BOOL; typedef void *HANDLE;
typedef unsigned long long U64; typedef long LONG;
#define WINAPI __stdcall
#define IMP __declspec(dllimport)
typedef struct { DWORD LowPart; LONG HighPart; } LUID;
typedef struct { LUID Luid; DWORD Attributes; } LUID_AND_ATTRIBUTES;
typedef struct { DWORD PrivilegeCount; LUID_AND_ATTRIBUTES Privileges[1]; } TOKEN_PRIVILEGES;
IMP HANDLE WINAPI GetStdHandle(DWORD);
IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMP DWORD WINAPI GetLastError(void);
IMP void WINAPI ExitProcess(DWORD);
IMP WCHAR *WINAPI GetCommandLineW(void);
IMP HANDLE WINAPI GetCurrentProcess(void);
IMP DWORD WINAPI GetFirmwareEnvironmentVariableExW(const WCHAR *, const WCHAR *, void *, DWORD, DWORD *);
IMP BOOL WINAPI SetFirmwareEnvironmentVariableExW(const WCHAR *, const WCHAR *, void *, DWORD, DWORD);
IMP BOOL WINAPI OpenProcessToken(HANDLE, DWORD, HANDLE *);
IMP BOOL WINAPI LookupPrivilegeValueW(const WCHAR *, const WCHAR *, LUID *);
IMP BOOL WINAPI AdjustTokenPrivileges(HANDLE, BOOL, TOKEN_PRIVILEGES *, DWORD, void *, DWORD *);
IMP BOOL WINAPI InitiateSystemShutdownExW(WCHAR *, WCHAR *, DWORD, BOOL, BOOL, DWORD);

static const WCHAR GV[] = L"{8BE4DF61-93CA-11D2-AA0D-00E098032B8C}";
static HANDLE out;
static void puts_(const char *s) { DWORD n = 0, w; while (s[n]) n++; WriteFile(out, s, n, &w, 0); }
static void hex(U64 v) { char b[19]; int i; b[0]='0'; b[1]='x'; for (i = 0; i < 16; i++) b[2+i] = "0123456789ABCDEF"[(v >> (60 - 4*i)) & 15]; b[18]=0; puts_(b); }
static void dec(DWORD v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); puts_(b + i); }
static void priv(const WCHAR *name) {
  HANDLE t; TOKEN_PRIVILEGES tp;
  if (!OpenProcessToken(GetCurrentProcess(), 0x28 /* ADJUST|QUERY */, &t)) { puts_("OpenProcessToken failed\r\n"); return; }
  tp.PrivilegeCount = 1; tp.Privileges[0].Attributes = 2; /* SE_PRIVILEGE_ENABLED */
  if (!LookupPrivilegeValueW(0, name, &tp.Privileges[0].Luid)) { puts_("LookupPrivilegeValue failed\r\n"); return; }
  AdjustTokenPrivileges(t, 0, &tp, 0, 0, 0);
  if (GetLastError() != 0) { puts_("privilege not granted (run as administrator), error "); dec(GetLastError()); puts_("\r\n"); }
}
static int readvar(const WCHAR *n, const char *label, U64 *v, DWORD *attr) {
  DWORD r; *v = 0; *attr = 0;
  r = GetFirmwareEnvironmentVariableExW(n, GV, v, 8, attr);
  puts_(label);
  if (!r) { puts_(": error "); dec(GetLastError()); puts_("\r\n"); return 0; }
  puts_(" = "); hex(*v); puts_(" size "); dec(r); puts_(" attr "); hex(*attr); puts_("\r\n"); return 1;
}
void mainCRTStartup(void) {
  WCHAR *c = GetCommandLineW(); int twrp = 0; U64 sup, ind; DWORD a1, a2;
  out = GetStdHandle((DWORD)-11);
  /* skip argv[0] (quoted or not), then the first argument must be exactly "twrp" */
  if (*c == L'"') { c++; while (*c && *c != L'"') c++; if (*c) c++; } else { while (*c && *c != L' ' && *c != L'\t') c++; }
  while (*c == L' ' || *c == L'\t') c++;
  if (c[0]==L't' && c[1]==L'w' && c[2]==L'r' && c[3]==L'p' && (c[4]==0 || c[4]==L' ')) twrp = 1;
  priv(L"SeSystemEnvironmentPrivilege");
  readvar(L"OsIndicationsSupported", "OsIndicationsSupported", &sup, &a1);
  if (!readvar(L"OsIndications", "OsIndications", &ind, &a2)) { ind = 0; a2 = 7; }
  if (!twrp) ExitProcess(0);
  ind |= 1; /* EFI_OS_INDICATIONS_BOOT_TO_FW_UI */
  if (!SetFirmwareEnvironmentVariableExW(L"OsIndications", GV, &ind, 8, 7 /* NV|BS|RT */)) {
    puts_("set OsIndications: error "); dec(GetLastError()); puts_("\r\n"); ExitProcess(2);
  }
  readvar(L"OsIndications", "OsIndications now", &ind, &a2);
  priv(L"SeShutdownPrivilege");
  puts_("restarting to TWRP...\r\n");
  if (!InitiateSystemShutdownExW(0, 0, 0, 1, 1, 0x80000000u /* planned */)) { puts_("restart: error "); dec(GetLastError()); puts_("\r\n"); ExitProcess(3); }
  ExitProcess(0);
}
