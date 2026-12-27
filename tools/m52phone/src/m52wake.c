// SPDX-License-Identifier: BSD-2-Clause
// m52wake 1.3.5: switches the screen of the Galaxy M52 on for an incoming call. Started by the service m52phone (as the
// service account) in the session of the user (on winsta0\default) when a call rings. The window "Телефон" cannot do it
// in sleep: Windows freezes the desktop programs in Modern Standby; a process started anew is not frozen.
// 1.3.4 showed that input of SendInput and SC_MONITORPOWER do not take Windows out of Modern Standby (all sent, screen
// stayed off). 1.3.5 tries in addition the requests Windows itself uses to switch the monitor on (CallNtPowerInformation,
// undocumented levels of winnt.h): MonitorInvocation with the reason "power button", then "user input", then DisplayBurst
// (the short light of the screen when a charger is put in). Each result (NTSTATUS) goes to C:\m52phone\wake.log.
// Exit code: bit 0..3 = moves sent by SendInput (of 3), bit 8 = SendMessageTimeout OK, bit 9/10/11 = MonitorInvocation
// power button / user input / DisplayBurst returned 0.
#include <windows.h>
#include <powerbase.h>

void* __cdecl memset(void* d, int v, size_t n) { volatile unsigned char* p = d; while (n--) *p++ = (unsigned char)v; return d; }

static HANDLE gLog;
static void Log(const char* f, ...)
{
    char b[300]; int n; DWORD w; SYSTEMTIME t; va_list a;
    if (!gLog) return;
    GetLocalTime(&t);
    n = wsprintfA(b, "%02u.%02u %02u:%02u:%02u.%03u ", t.wDay, t.wMonth, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_start(a, f); n += wvsprintfA(b + n, f, a); va_end(a);
    b[n++] = '\r'; b[n++] = '\n';
    WriteFile(gLog, b, (DWORD)n, &w, NULL);
}

static DWORD Invoke(POWER_MONITOR_REQUEST_REASON why, const char* name)
{
    POWER_MONITOR_INVOCATION inv;
    LONG st;
    memset(&inv, 0, sizeof inv);
    inv.Console = TRUE; inv.RequestReason = why;
    st = CallNtPowerInformation(MonitorInvocation, &inv, sizeof inv, NULL, 0);
    Log("MonitorInvocation %s (%u): %x", name, (unsigned)why, (unsigned)st);
    return st == 0;
}

void mainCRTStartup(void)
{
    INPUT in[2];
    DWORD code = 0, err = 0; DWORD_PTR r; LONG st; int i;
    gLog = CreateFileW(L"C:\\m52phone\\wake.log", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (gLog == INVALID_HANDLE_VALUE) gLog = NULL;
    Log("---- m52wake 1.3.5");
    SetThreadExecutionState(ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    if (Invoke(MonitorRequestReasonPowerButton, "power button")) code |= 0x200;
    if (Invoke(MonitorRequestReasonUserInput, "user input")) code |= 0x400;
    st = CallNtPowerInformation(DisplayBurst, NULL, 0, NULL, 0);
    Log("DisplayBurst: %x", (unsigned)st);
    if (st == 0) code |= 0x800;
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dx = 1; in[1].mi.dx = -1;
    in[0].mi.dwFlags = in[1].mi.dwFlags = MOUSEEVENTF_MOVE;
    for (i = 0; i < 3; i++) {
        if (SendInput(2, in, sizeof in[0]) == 2) code++; else err = GetLastError();
        Sleep(300);
    }
    if (SendMessageTimeoutW(HWND_BROADCAST, WM_SYSCOMMAND, SC_MONITORPOWER, (LPARAM)-1, SMTO_ABORTIFHUNG | SMTO_NORMAL, 1500, &r)) code |= 0x100;
    Log("SendInput %u of 3 (error %u), exit %x", code & 0xF, err, code);
    if (gLog) CloseHandle(gLog);
    ExitProcess(code | (err & 0xFFFF) << 16);
}
