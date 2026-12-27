// SPDX-License-Identifier: BSD-2-Clause
// m52phone-ui 1.7.1..1.7.4: brightness 0 while the screen is black at the ear, included by phone_prox.c.
// Black pixels of this panel (S6E3HAB) still glow, so the black window is not enough (user, 20.12.2026; the same in the Linux port).
// Brightness 0 is the lowest level of the panel, not off. 1.7.2: off with the power kept (DCS 28h, as Linux boot v229) is done by the
// display driver v11 (Win11/gpu-drvpatch-20261220-v11) when the level comes down to 0 three times within 3.5 s: 0, 7, 0, 7, 0.
// Any higher level switches the panel on again. With an older driver the same signal only stays at brightness 0.
// 1.7.4 (measured on the phone with m52peek, 20.12.2026): with steps of 250..500 ms the second 0 got lost and the panel never went off;
// 600 and 700 ms work, so it is off 2.6 s after "near". A single "back" right after the last 0 can get lost too: it is repeated with
// a neighbour level in between (the same level again may be ignored). Levels 0 and 1 come back as 2: lower ones do not switch the panel on.
// 1.7.5: the steps of the signal go to 2 instead of 7 (51h = 51 instead of 153; 0 is 30, the driver needs more than 40): 7 was seen as blinking.
// Own thread: the display driver may take its time. The old levels are kept in %LOCALAPPDATA%\m52phone\dim.bin while it is dark,
// so a window that was killed at the ear puts them back when it starts again.
#include <winioctl.h>
#define LCD_QUERY CTL_CODE(FILE_DEVICE_VIDEO, 0x126, METHOD_BUFFERED, FILE_ANY_ACCESS)     // IOCTL_VIDEO_QUERY_DISPLAY_BRIGHTNESS
#define LCD_SET CTL_CODE(FILE_DEVICE_VIDEO, 0x127, METHOD_BUFFERED, FILE_ANY_ACCESS)       // IOCTL_VIDEO_SET_DISPLAY_BRIGHTNESS
static volatile LONG gDimWant, gDimAgain;               // dark wanted; put the levels back once more (the display was off)
static HANDLE gDimWake;

static int DimPath(WCHAR* p)
{
    DWORD k = GetEnvironmentVariableW(L"LOCALAPPDATA", p, 260);
    if (!k || k >= 260) return 0;
    lstrcpyW(p + k, L"\\m52phone"); CreateDirectoryW(p, NULL); lstrcpyW(p + lstrlenW(p), L"\\dim.bin");
    return 1;
}
static int DimLoad(BYTE* b)                             // b: policy, AC level, DC level
{
    WCHAR p[300]; HANDLE f; DWORD n = 0;
    if (!DimPath(p) || (f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL)) == INVALID_HANDLE_VALUE) return 0;
    if (!ReadFile(f, b, 3, &n, NULL)) n = 0;
    CloseHandle(f);
    return n == 3 && DimValid(b);
}
static int DimSave(const BYTE* b)
{
    WCHAR p[300]; HANDLE f; DWORD n = 0;
    if (!DimPath(p) || (f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL)) == INVALID_HANDLE_VALUE) return 0;
    if (!WriteFile(f, b, 3, &n, NULL)) n = 0;
    CloseHandle(f);
    return n == 3;
}
static void DimForget(void) { WCHAR p[300]; if (DimPath(p)) DeleteFileW(p); }
static int Lcd(DWORD code, BYTE* b)
{
    HANDLE h = CreateFileW(L"\\\\.\\LCD", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); DWORD n = 0; int ok;
    if (h == INVALID_HANDLE_VALUE) return 0;
    ok = code == LCD_QUERY ? DeviceIoControl(h, code, NULL, 0, b, 3, &n, NULL) && n == 3 : DeviceIoControl(h, code, b, 3, NULL, 0, &n, NULL);
    CloseHandle(h);
    return ok;
}
#define DIM_STEP 650                                    // ms between the levels of the signal; 4 steps must fit into 3.5 s
static int DimNap(DWORD ms, int want)                   // 1 = the sensor changed its mind meanwhile
{
    DWORD t0 = GetTickCount(), d;
    while (!!gDimWant == want && (d = GetTickCount() - t0) < ms) WaitForSingleObject(gDimWake, ms - d);
    return !!gDimWant != want;
}
static DWORD WINAPI DimThread(void* arg)
{
    BYTE old[3] = { 0 }, zero[3] = { 3, 0, 0 }, low[3] = { 3, 2, 2 }, set[3], near1[3]; int dark, have = 0, chg, i; WCHAR w[80];
    (void)arg;
    dark = DimLoad(old);                                // left from a window that was killed
    if (dark) BLog(L"brightness: left dark, putting it back");
    for (;;) {
        chg = 0;
        if (gDimWant && !dark) {
            if (!have && !Lcd(LCD_QUERY, old)) BLog(L"brightness: not read");      // have: interrupted on the way back, old is still the level of the user
            else if (DimValid(old) && DimSave(old)) {
                have = dark = 1; i = Lcd(LCD_SET, zero);
                wsprintfW(w, L"brightness: %u/%u -> 0 %s", old[1], old[2], i ? L"ok" : L"failed"); BLog(w);
                for (i = 0; i < 4 && !(chg = DimNap(DIM_STEP, 1)); i++) Lcd(LCD_SET, i & 1 ? zero : low);     // 1.7.2: the signal "panel off"
                if (i == 4) BLog(L"brightness: panel off signal sent");
            }
        } else if (!gDimWant && (dark || InterlockedExchange(&gDimAgain, 0))) {
            InterlockedExchange(&gDimAgain, 0);
            if (DimValid(old)) {
                DimBack(old, set, near1);
                for (i = 0; i < 10 && !Lcd(LCD_SET, set); i++) Sleep(300);
                wsprintfW(w, L"brightness: back to %u/%u %s", set[1], set[2], i < 10 ? L"ok" : L"failed"); BLog(w);
                dark = 0; have = 1;
                if (!(chg = DimNap(DIM_STEP, 0))) { Lcd(LCD_SET, near1); chg = DimNap(DIM_STEP, 0); }        // 1.7.4
                if (!chg) { if (Lcd(LCD_SET, set) && i < 10) DimForget(); have = 0; }
            }
            dark = 0;
        }
        if (!chg) WaitForSingleObject(gDimWake, INFINITE);
    }
}
static void DimSet(int on) { InterlockedExchange(&gDimWant, on); SetEvent(gDimWake); }
static void DimStart(void)
{
    HANDLE t; gDimWake = CreateEventW(NULL, FALSE, FALSE, NULL);
    t = CreateThread(NULL, 0, DimThread, NULL, 0, NULL); if (t) CloseHandle(t);
}
