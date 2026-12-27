/* m52rfs.exe: prints the ACPI table "M52E": the hypervisor's answer to opening the modem EFS buffer. Read-only. No CRT. MIT. */
typedef unsigned int DWORD; typedef int BOOL; typedef void *HANDLE; typedef unsigned long long U64;
#define IMP __declspec(dllimport)
IMP HANDLE GetStdHandle(DWORD); IMP BOOL WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMP DWORD GetLastError(void); IMP void ExitProcess(DWORD); IMP DWORD GetSystemFirmwareTable(DWORD, DWORD, void *, DWORD);
#pragma pack(1)
typedef struct { unsigned char Hdr[36]; U64 Addr, Len; DWORD Called, Rsv; U64 Status, Res[4]; } T;
#pragma pack()
static HANDLE out;
static void p(const char *s) { DWORD n = 0, w; while (s[n]) n++; WriteFile(out, s, n, &w, 0); }
static void hex(const char *l, U64 v) { char b[17]; int i; for (i = 15; i >= 0; i--) { b[i] = "0123456789abcdef"[v & 15]; v >>= 4; } b[16] = 0; p(l); p("0x"); p(b); p("\r\n"); }
void mainCRTStartup(void) {
  static T t; DWORD r; int i;
  out = GetStdHandle((DWORD)-11);
  r = GetSystemFirmwareTable(0x41435049, 0x4532354D /* "M52E" */, &t, sizeof t);
  if (r != sizeof t) { p("M52E table not found (old UEFI?)\r\n"); hex("size/ret ", r); hex("error    ", GetLastError()); ExitProcess(1); }
  hex("buffer address    ", t.Addr); hex("buffer size       ", t.Len); hex("hypervisor called ", t.Called);
  hex("EFI status        ", t.Status);
  for (i = 0; i < 4; i++) hex("result            ", t.Res[i]);
  p(t.Called && !t.Status ? "call returned EFI_SUCCESS; see the raw results above\r\n" : "FAILED: the buffer was not opened to the modem\r\n");
  ExitProcess(0);
}
