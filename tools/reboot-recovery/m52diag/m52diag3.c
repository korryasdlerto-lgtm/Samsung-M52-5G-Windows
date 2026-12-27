/* m52diag3.exe: prints the "M52D" ACPI table of M52RebootModeDxe v5f (boot timing in ARM generic timer ticks) and
 * where the Windows kernel started on the same timer (CNTVCT now minus GetTickCount64). Read-only. No CRT. MIT. */
typedef unsigned short WCHAR; typedef unsigned int DWORD; typedef int BOOL; typedef void *HANDLE;
typedef unsigned long long U64; typedef int I32;
#define WINAPI __stdcall
#define IMP __declspec(dllimport)
IMP HANDLE WINAPI GetStdHandle(DWORD);
IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMP DWORD WINAPI GetLastError(void);
IMP void WINAPI ExitProcess(DWORD);
IMP DWORD WINAPI GetSystemFirmwareTable(DWORD, DWORD, void *, DWORD);
IMP U64 WINAPI GetTickCount64(void);
#pragma pack(1)
typedef struct { unsigned char Hdr[36]; U64 Freq, Entry; DWORD RtbCount, InstallStatus; U64 RtbStart[8], RtbEnd[8];
  DWORD RtbVolumes[8], RtbProbed[8]; I32 RtbFlag[8]; U64 Ebs; } T;
#pragma pack()
static HANDLE out;
static void puts_(const char *s) { DWORD n = 0, w; while (s[n]) n++; WriteFile(out, s, n, &w, 0); }
static void dec(U64 v) { char b[24]; int i = 23; b[i] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); puts_(b + i); }
static void sdec(I32 v) { if (v < 0) { puts_("-"); dec((U64)(-(long long)v)); } else dec((U64)v); }
static U64 F;
static void ms(const char *label, U64 t) { puts_(label); puts_(" t="); dec(F ? t * 1000 / F : 0); puts_(" ms\r\n"); }
void mainCRTStartup(void) {
  static T t; DWORD r, i, n; U64 now, frq, up;
  out = GetStdHandle((DWORD)-11);
  __asm__ volatile("mrs %0, cntvct_el0" : "=r"(now));
  __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frq));
  up = GetTickCount64();
  r = GetSystemFirmwareTable(0x41435049 /* 'ACPI' */, 0x4432354D /* "M52D" */, &t, sizeof t);
  F = frq;
  puts_("timer freq (cntfrq) "); dec(frq); puts_(" Hz\r\n");
  ms("now (cntvct)               ", now);
  puts_("windows uptime             "); dec(up); puts_(" ms\r\n");
  ms("windows kernel start ~     ", now - up * frq / 1000);
  if (!r) { puts_("M52D table: error "); dec(GetLastError()); puts_("\r\n"); ExitProcess(1); }
  if (r < sizeof t) { puts_("M52D table too short: "); dec(r); puts_("\r\n"); ExitProcess(1); }
  F = t.Freq ? t.Freq : frq;
  puts_("M52D size "); dec(r); puts_(" uefi freq "); dec(t.Freq); puts_(" install status "); dec(t.InstallStatus); puts_("\r\n");
  ms("driver entry               ", t.Entry);
  puts_("ReadyToBoot count "); dec(t.RtbCount); puts_("\r\n");
  n = t.RtbCount < 8 ? t.RtbCount : 8;
  for (i = 0; i < n; i++) {
    puts_("  #"); dec(i + 1); puts_(" start t="); dec(t.RtbStart[i] * 1000 / F); puts_(" ms, took ");
    dec((t.RtbEnd[i] - t.RtbStart[i]) * 1000 / F); puts_(" ms, volumes "); dec(t.RtbVolumes[i]);
    puts_(" probed "); dec(t.RtbProbed[i]); puts_(" flag "); sdec(t.RtbFlag[i]); puts_("\r\n");
  }
  ms("ExitBootServices           ", t.Ebs);
  ExitProcess(0);
}
