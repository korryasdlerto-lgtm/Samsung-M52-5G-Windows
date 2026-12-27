// SPDX-License-Identifier: BSD-2-Clause
// m52torch 1.3.1: the Start menu tile "Фонарик" of the Galaxy M52. Each start turns the torch on or off (toggle) and exits.
// The torch is the flash LED of the SM5714 (driver SM5714Pmic v4, value Parameters\TorchOn read every poll, 1 s). Only the
// service m52phone may write HKLM, so this asks it over \\.\pipe\m52phone with "L 2" (toggle); the answer is "L <TorchOn>",
// or "R L ffff" when SM5714 v4 is not running. When the light was asked for, the state the driver reports (TorchState)
// is checked after 1.5 s: a driver error is told, and the torch asked off again.
// 1.3.1: no message for 3 (blocked by a USB device): SM5714 v5 lights the LED from the OTG boost like Samsung and Linux.
#include <windows.h>

#define TORCH_PARAMS L"SYSTEM\\CurrentControlSet\\Services\\SM5714Pmic\\Parameters"
#define TITLE L"Фонарик"

static HANDLE gPipe;
static OVERLAPPED gOv;

static BOOL PipeIo(int write, void* b, DWORD n, DWORD* got, DWORD ms)
{
    BOOL ok; DWORD w = 0;
    ResetEvent(gOv.hEvent);
    ok = write ? WriteFile(gPipe, b, n, NULL, &gOv) : ReadFile(gPipe, b, n, NULL, &gOv);
    if (ok || GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(gOv.hEvent, ms) != WAIT_OBJECT_0) CancelIoEx(gPipe, &gOv);
        ok = GetOverlappedResult(gPipe, &gOv, &w, TRUE);
    }
    if (got) *got = w;
    return ok;
}

// Sends "L <c>" and waits up to 3 s for its answer among the state lines the service sends first. Returns TorchOn, or -1.
static int Ask(char c)
{
    char cmd[4] = { 'L', ' ', c, '\n' }, line[64], buf[256]; int n = 0; DWORD got, k, t0 = GetTickCount();
    if (!PipeIo(1, cmd, sizeof cmd, &got, 2000) || got != sizeof cmd) return -1;
    while (GetTickCount() - t0 < 3000) {
        if (!PipeIo(0, buf, sizeof buf, &got, 3000 - (GetTickCount() - t0)) || !got) return -1;
        for (k = 0; k < got; k++) {
            char ch = buf[k];
            if (ch == '\r') continue;
            if (ch != '\n') { if (n < (int)sizeof line - 1) line[n++] = ch; continue; }
            line[n] = 0; n = 0;
            if (line[0] == 'L' && line[1] == ' ' && (line[2] == '0' || line[2] == '1') && !line[3]) return line[2] - '0';
            if (line[0] == 'R' && line[1] == ' ' && line[2] == 'L') return -2;
        }
    }
    return -1;
}

static DWORD ReadParam(const WCHAR* name, DWORD def)
{
    DWORD v = def, n = sizeof v;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, TORCH_PARAMS, name, RRF_RT_REG_DWORD, NULL, &v, &n)) return def;
    return v;
}

void __cdecl mainCRTStartup(void)
{
    int on; DWORD state, err;
    CreateMutexW(NULL, TRUE, L"Local\\m52torch");                  // a second tap while the first one still works is ignored
    if (GetLastError() == ERROR_ALREADY_EXISTS) ExitProcess(0);
    gPipe = CreateFileW(L"\\\\.\\pipe\\m52phone", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (gPipe == INVALID_HANDLE_VALUE || !(gOv.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL))) {
        MessageBoxW(NULL, L"Служба m52phone не отвечает. Фонарик включается через неё.", TITLE, MB_OK | MB_ICONWARNING);
        ExitProcess(1);
    }
    on = Ask('2');
    if (on == -2) { MessageBoxW(NULL, L"Фонарик недоступен: не работает драйвер SM5714 v4 (нужна установка и перезагрузка).", TITLE, MB_OK | MB_ICONWARNING); ExitProcess(1); }
    if (on < 0) { MessageBoxW(NULL, L"Служба m52phone не ответила.", TITLE, MB_OK | MB_ICONWARNING); ExitProcess(1); }
    if (on == 1) {
        Sleep(1500);                                                // the driver reads TorchOn once a second
        state = ReadParam(L"TorchState", 0); err = ReadParam(L"TorchLastError", 0);
        if (!state && err) {
            WCHAR w[128];
            Ask('0');
            wsprintfW(w, L"Фонарик не включился, ошибка драйвера %08x.", err);
            MessageBoxW(NULL, w, TITLE, MB_OK | MB_ICONWARNING);
        }
    }
    CloseHandle(gPipe);
    ExitProcess(0);
}
