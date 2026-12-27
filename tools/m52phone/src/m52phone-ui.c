// SPDX-License-Identifier: BSD-2-Clause
// m52phone-ui: the window "Телефон" of the Galaxy M52 (keypad, call, incoming call), full screen, for the finger.
// Talks to the service m52phone over \\.\pipe\m52phone (protocol in phone_logic.h). Runs in the user session:
//   m52phone-ui.exe               shows the keypad (a second start brings the running window to the front)
//   m52phone-ui.exe --background  starts hidden (at logon) and comes up by itself for an incoming call
// The ✕ button hides the window; the program keeps running to catch incoming calls.
// 1.7.9: headset calls: automatic microphone gain, the volume buttons and keys set the headphones (phone_audio.c).
// 1.7.8: the thread of the ring tone is started. 1.7.7: ring tone always on the loud speaker, mute for a headset microphone, earpiece volume 100 % under the bridge (phone_audio.c).
// 1.7.4: the panel really goes off at the ear (slower signal, phone_dim.c); a new *...# code closes an open menu first (it went to
//   the menu of the other SIM as a reply and showed the same balance, 20.12).
// 1.7: the screen goes black at the ear in a call (proximity sensor, phone_prox.c).
// 1.2: headphones and USB headsets in a call by themselves (phone_audio.c), USSD codes such as *111# with the answer shown.
// 1.3.2: an incoming call wakes the screen from sleep (WakeScreen); errors in words ("Нет сети").
// 1.5: two SIMs: a call button for each (operator under it), the networks of both over the number, "SIM 2" in a call of
//   the second SIM, and an icon of SIM 2 in the notification area (the cellular flyout of Windows shows only one SIM).
// 1.6.2: a SIM without a card ("N <sim> -") has no call button, no line and no send button; only SIM 2: one button for it.
// 1.6.6: SMS of SIM 1 too (the service reads both). 1.6: SMS of SIM 2 (phone_smsui.c): a button on the keypad screen, the list, answer, new message, delete; a notification.
// 1.5.1: a number is a call even with a menu of the network open (DialKind); the call button, USSD answers and results are
//   logged to bridge.log (no digits: length, first and last character only).
// 1.2.1: bridge log %LOCALAPPDATA%\m52phone\bridge.log (phone_audio.c), to find why the microphone of a USB headset is not heard.
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#include "phone_logic.h"
#include "phone_layout.h"
#include "phone_touch.h"
#include "phone_sms.h"

int _fltused = 0;
void* __cdecl memset(void* d, int v, size_t n) { volatile unsigned char* p = d; while (n--) *p++ = (unsigned char)v; return d; }
void* __cdecl memcpy(void* d, const void* s, size_t n) { volatile unsigned char* p = d; const unsigned char* q = s; while (n--) *p++ = *q++; return d; }

#define WM_APP_LINE (WM_APP + 1)        // lParam: line from the service (HeapAlloc), freed by the window
#define WM_APP_LINK (WM_APP + 2)        // wParam: 1 connected to the service, 0 not
#define WM_APP_SHOW (WM_APP + 3)        // a second start asks to come to the front
#define T_TICK 1
#define T_ENDED 2
#define T_CLEAR 3
#define T_PLUS 4
#define HK_VOLDN 1                              // the volume keys of the phone belong to the call while it lasts (1.1)
#define HK_VOLUP 2
static const WCHAR Class[] = L"m52phone-ui";

static HWND gWnd;
static LAYOUT gL;
static CALLS gCalls;
static int gScreen = SCR_DIAL, gLink, gModem, gEnded, gRinging, gAwake, gLastError;
static TOUCHES gT;                                      // fingers (and the mouse) on the buttons
static int gPad, gMuted, gSpeaker, gVolume = 8, gHpVol = 5, gHotKeys;   // keypad of a call open, microphone muted, loud speaker, volume level 0..10, volume keys taken
static char gNumber[MAX_NUMBER + 1];
static DWORD gTalkStart[512];                           // GetTickCount when a call began talking, by CallKey (1.5: 256 per SIM)
static NET gNet[2];                                     // 1.5: networks of SIM 1 and SIM 2 ("N" lines)
static int gDual;                                       // 1.5: both SIMs are there: two call buttons (1.6.2: SIM 2 alone: one button)
static int OnlySim(void) { return gNet[0].Known && !gNet[1].Known ? 1 : !gNet[0].Known && gNet[1].Known ? 2 : 0; }     // 1.6.2
static unsigned CallKey(const CALL* x) { return x->Id | (x->Sim == 2 ? 256u : 0u); }     // also the id of A/H/T
static int gBridge, gBridgeSent = -1, gHeadset;         // 1.2: bridge mode told by the service, last asked for; bit 0 headphones, bit 1 headset microphone
static int gUssdWait, gUssdOpen; static char gLastCmd;    // 1.2: a USSD request is on its way; the network waits for a reply; last command with an error shown
static HANDLE gPipe = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION gPipeLock;
static char gEndedNumber[MAX_NUMBER + 1];
static DWORD gEndedTime;

// ---- sounds made in memory: keypad tones (DTMF) and the ring tone -----------------------------------------------------
#define RATE 16000
static float Sin(float x)                               // enough for tones: range reduction and a Taylor series
{
    const float pi = 3.14159265f; float x2;
    while (x > pi) x -= 2 * pi;
    while (x < -pi) x += 2 * pi;
    if (x > pi / 2) x = pi - x; else if (x < -pi / 2) x = -pi - x;
    x2 = x * x;
    return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72))));
}
static void Tone(short* s, int n, float f1, float f2, float amp)     // with 5 ms fades
{
    int i; float p1 = 0, p2 = 0, d1 = 2 * 3.14159265f * f1 / RATE, d2 = 2 * 3.14159265f * f2 / RATE;
    for (i = 0; i < n; i++) {
        float e = i < 80 ? i / 80.f : n - i < 80 ? (n - i) / 80.f : 1.f;
        s[i] = (short)(amp * e * (Sin(p1) + (f2 > 0 ? Sin(p2) : 0)));
        p1 += d1; p2 += d2; if (p1 > 6.2831853f) p1 -= 6.2831853f; if (p2 > 6.2831853f) p2 -= 6.2831853f;
    }
}
static void WavHeader(BYTE* w, DWORD samples)
{
    DWORD data = samples * 2, v;
    memcpy(w, "RIFF", 4); v = 36 + data; memcpy(w + 4, &v, 4); memcpy(w + 8, "WAVEfmt ", 8);
    v = 16; memcpy(w + 16, &v, 4); w[20] = 1; w[21] = 0; w[22] = 1; w[23] = 0;
    v = RATE; memcpy(w + 24, &v, 4); v = RATE * 2; memcpy(w + 28, &v, 4); w[32] = 2; w[33] = 0; w[34] = 16; w[35] = 0;
    memcpy(w + 36, "data", 4); memcpy(w + 40, &data, 4);
}
#define KEY_SAMPLES (RATE * 12 / 100)
#define RING_SAMPLES (RATE * 3)
static BYTE gKeyWav[12][44 + KEY_SAMPLES * 2];
static BYTE gRingWav[44 + RING_SAMPLES * 2];
static void MakeSounds(void)
{
    static const float row[4] = { 697, 770, 852, 941 }, col[3] = { 1209, 1336, 1477 };
    int k, i; short* s;
    for (k = 0; k < 12; k++) { WavHeader(gKeyWav[k], KEY_SAMPLES); Tone((short*)(gKeyWav[k] + 44), KEY_SAMPLES, row[k / 3], col[k % 3], 5000); }
    WavHeader(gRingWav, RING_SAMPLES); s = (short*)(gRingWav + 44);
    memset(s, 0, RING_SAMPLES * 2);
    for (i = 0; i < 6; i++) Tone(s + i * RATE / 6, RATE / 7, i & 1 ? 988 : 784, 0, 11000);   // 1 s of short notes, 2 s quiet
}
static void RingOn(void);                               // 1.7.7: phone_audio.c, always the loud speaker
static void RingOff(void);

// ---- service ---------------------------------------------------------------------------------------------------------
// The pipe is overlapped: the reading thread must not hold up a command of the window (synchronous handles do).
static BOOL PipeIo(HANDLE h, int write, void* b, DWORD n, DWORD* got, DWORD ms)
{
    OVERLAPPED o; BOOL ok; DWORD w = 0;
    memset(&o, 0, sizeof o);
    if (!(o.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL))) return FALSE;
    ok = write ? WriteFile(h, b, n, NULL, &o) : ReadFile(h, b, n, NULL, &o);
    if (ok || GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(o.hEvent, ms) != WAIT_OBJECT_0) CancelIoEx(h, &o);
        ok = GetOverlappedResult(h, &o, &w, TRUE);
    }
    CloseHandle(o.hEvent);
    if (got) *got = w;
    return ok;
}

static void SendCmd(char cmd, const char* arg, unsigned id)
{
    char b[MAX_NUMBER + 8]; int n = 0; BOOL ok = FALSE;
    b[n++] = cmd; b[n++] = ' ';
    if (cmd == 'D' || cmd == 'W') { while (*arg) b[n++] = *arg++; if (id == 1) { b[n++] = ' '; b[n++] = '2'; } }     // 1.5: id 1 = SIM 2
    else n += PlPutNum(b + n, id);
    if (cmd == 'T') { b[n++] = ' '; b[n++] = arg[0]; }
    b[n++] = '\n';
    EnterCriticalSection(&gPipeLock);
    if (gPipe != INVALID_HANDLE_VALUE) ok = PipeIo(gPipe, 1, b, (DWORD)n, NULL, 2000);
    LeaveCriticalSection(&gPipeLock);
    if (!ok) { gLastError = 0xFFFF; gLastCmd = cmd; if (cmd == 'W') gUssdWait = 0; InvalidateRect(gWnd, NULL, FALSE); }
}

static DWORD WINAPI PipeThread(void* p)
{
    char line[MAX_PIPE + 2]; int n = 0; DWORD got; char buf[256]; DWORD i;
    (void)p;
    for (;;) {
        HANDLE h = CreateFileW(L"\\\\.\\pipe\\m52phone", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
        if (h == INVALID_HANDLE_VALUE) { Sleep(2000); continue; }
        EnterCriticalSection(&gPipeLock); gPipe = h; LeaveCriticalSection(&gPipeLock);
        PostMessageW(gWnd, WM_APP_LINK, 1, 0);
        n = 0;
        while (PipeIo(h, 0, buf, sizeof buf, &got, INFINITE) && got)
            for (i = 0; i < got; i++) {
                if (buf[i] != '\n') { if (n < MAX_PIPE) line[n++] = buf[i]; else n = MAX_PIPE + 1; continue; }
                if (n <= MAX_PIPE) {
                    char* m = HeapAlloc(GetProcessHeap(), 0, (SIZE_T)n + 1);
                    if (m) { memcpy(m, line, (SIZE_T)n); m[n] = 0; if (!PostMessageW(gWnd, WM_APP_LINE, 0, (LPARAM)m)) HeapFree(GetProcessHeap(), 0, m); }
                }
                n = 0;
            }
        EnterCriticalSection(&gPipeLock); gPipe = INVALID_HANDLE_VALUE; LeaveCriticalSection(&gPipeLock);
        CloseHandle(h);
        PostMessageW(gWnd, WM_APP_LINK, 0, 0);
        Sleep(1000);
    }
}

#include "phone_audio.c"
#include "phone_prox.c"                                 // 1.7

// 1.2: the headset bridge follows the calls, the loud speaker and the headphones by itself, as in the Linux port
static void BridgeUpdate(void)
{
    int voice = VoiceWanted(&gCalls), m = BridgeMode(voice, gSpeaker, gHeadset & 1, gHeadset >> 1 & 1);
    gAudioWatch = gCalls.Count > 0;
    if (gLink && m != gBridgeSent) { gBridgeSent = m; SendCmd('B', NULL, (unsigned)m); }
    gAudioMode = m && gBridge == m ? m : 0;            // carried once the service has told the driver
    SetEvent(gAudioWake);
    ProxUpdate();                                       // 1.7
}

static int gSms;                                        // 1.6: 0 keypad, 1 SMS list, 2 new SMS (while no call)
static void SyncEdits(void); static int SmsLine(const char* s); static void SmsResult(unsigned v);     // 1.6, phone_smsui.c
static int Scr(void) { return gScreen == SCR_CALL && gPad ? SCR_CALL_PAD : gScreen == SCR_DIAL && gSms ? (gSms == 2 ? SCR_SMS_NEW : SCR_SMS) : gScreen; }   // screen for the buttons

// 1.3.2: an incoming call while the phone sleeps (Modern Standby): keeping the display on is not enough to switch it on,
// input is. A mouse move of +1 and -1 pixel counts as input of the user and wakes the screen; repeated every 2 s while it rings.
static int gWakeTicks;
static void WakeScreen(void)
{
    INPUT in[2];
    RtlZeroMemory(in, sizeof in);
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dwFlags = in[1].mi.dwFlags = MOUSEEVENTF_MOVE;
    in[0].mi.dx = 1; in[1].mi.dx = -1;
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    SendInput(2, in, sizeof in[0]);
}

static void ShowFront(void)
{
    ShowWindow(gWnd, SW_SHOWNORMAL);
    SetWindowPos(gWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(gWnd);
}

// New state of the calls from the service: screen, ring tone, talk timer, keeping the screen on.
static void NewCalls(const CALLS* c)
{
    int i, was = gScreen, active;
    for (i = 0; i < c->Count; i++) {
        const CALL* x = &c->Call[i]; int k, old = -1;
        for (k = 0; k < gCalls.Count; k++) if (CallKey(&gCalls.Call[k]) == CallKey(x)) old = gCalls.Call[k].State;
        if (x->State == CS_CONVERSATION && old != CS_CONVERSATION) gTalkStart[CallKey(x)] = GetTickCount();
    }
    if (was != SCR_DIAL && !c->Count && gCalls.Count) {        // the call is over: show it for 2 s
        const CALL* x = &gCalls.Call[0];
        for (i = 0; i <= MAX_NUMBER; i++) gEndedNumber[i] = x->Number[i];
        gEndedTime = x->State == CS_CONVERSATION ? (GetTickCount() - gTalkStart[CallKey(x)]) / 1000 : (DWORD)-1;
        gEnded = 1; SetTimer(gWnd, T_ENDED, 2000, NULL);
    }
    gCalls = *c;
    gScreen = ScreenFor(c);
    if (gScreen != SCR_CALL) gPad = 0;
    if (gScreen == SCR_INCOMING) { gEnded = 0; RingOn(); if (was != SCR_INCOMING) { WakeScreen(); gWakeTicks = 0; ShowFront(); } } else RingOff();
    if (gScreen != SCR_DIAL) gEnded = 0;
    active = c->Count > 0;
    if (active != gAwake) {
        gAwake = active;
        SetThreadExecutionState(ES_CONTINUOUS | (active ? ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : 0));
        if (active) SetTimer(gWnd, T_TICK, 500, NULL); else { KillTimer(gWnd, T_TICK); SetWindowPos(gWnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
        if (active) gHotKeys = RegisterHotKey(gWnd, HK_VOLDN, 0, VK_VOLUME_DOWN) | RegisterHotKey(gWnd, HK_VOLUP, 0, VK_VOLUME_UP) << 1;
        else { UnregisterHotKey(gWnd, HK_VOLDN); UnregisterHotKey(gWnd, HK_VOLUP); gHotKeys = 0; }
    }
    TouchClear(&gT);
    BridgeUpdate();
    SyncEdits();                                        // 1.6: a call hides the fields of a new SMS
    InvalidateRect(gWnd, NULL, FALSE);
}

// 1.2: answer of the network to a USSD code; a question of a menu is answered by dialling the reply and the call button.
static void UssdAnswer(const char* s)
{
    static unsigned short u[MAX_USSD]; static WCHAR t[MAX_USSD + 80]; int wait, n = ParseUssdLine(s, &wait, u, MAX_USSD), i, r;
    if (n < 0) return;
    gUssdWait = 0; gUssdOpen = wait;
    { WCHAR m[64]; wsprintfW(m, L"ussd answer: %d characters, menu open %d", n, wait); BLog(m); }     // 1.5.1
    for (i = 0; i < n; i++) t[i] = (WCHAR)u[i];
    t[n] = 0;
    if (!n) lstrcpyW(t, L"Запрос выполнен");
    if (wait) lstrcpyW(t + lstrlenW(t), L"\n\nНаберите ответ и нажмите вызов.");
    InvalidateRect(gWnd, NULL, FALSE);
    r = MessageBoxW(gWnd, t, L"Ответ сети", (wait ? MB_OKCANCEL : MB_OK) | MB_TOPMOST | MB_SETFOREGROUND);
    if (wait && r == IDCANCEL) { gUssdOpen = 0; SendCmd('X', NULL, 0); }
    if (wait) BLog(r == IDCANCEL ? L"ussd answer: cancel, menu closed" : L"ussd answer: OK, menu stays open");
    InvalidateRect(gWnd, NULL, FALSE);
}

static void NetsChanged(void);                         // 1.5, below
static void Line(const char* s)
{
    CALLS c;
    if (SmsLine(s)) { InvalidateRect(gWnd, NULL, FALSE); return; }     // 1.6
    if (s[0] == 'S') { if (!ParseCallsLine(s, &c)) NewCalls(&c); }
    else if (s[0] == 'M' && s[1] == ' ') gModem = s[2] == '1';
    else if (s[0] == 'U' && s[1] == ' ') gMuted = s[2] == '1';
    else if (s[0] == 'P' && s[1] == ' ') { gSpeaker = s[2] == '1'; BridgeUpdate(); }
    else if (s[0] == 'B' && s[1] == ' ') { gBridge = s[2] >= '0' && s[2] <= '2' ? s[2] - '0' : 0; BridgeUpdate(); }
    else if (s[0] == 'Y' && s[1] == ' ') { UssdAnswer(s); return; }
    else if (s[0] == 'N' && s[1] == ' ') { NET n; int k = ParseNetLine(s, &n); if (k > 0) { gNet[k - 1] = n; NetsChanged(); } }    // 1.5
    else if (s[0] == 'V' && s[1] == ' ') { int v = 0; const char* p = s + 2; for (; *p >= '0' && *p <= '9'; p++) v = v * 10 + *p - '0'; if (v <= VOL_LEVELS) gVolume = v; }
    else if (s[0] == 'R' && s[1] == ' ' && s[2] && s[3] == ' ') {
        unsigned v = 0; const char* p = s + 4;
        for (; *p; p++) v = v * 16 + (unsigned)(*p >= 'a' ? *p - 'a' + 10 : *p - '0');
        if (s[2] == 'B' || s[2] == 'X' || s[2] == 'K' || s[2] == 'O') { InvalidateRect(gWnd, NULL, FALSE); return; }    // not shown under the keypad
        if (s[2] == 'G') { SmsResult(v); return; }      // 1.6
        if (s[2] == 'D' || s[2] == 'W') { WCHAR m[40]; wsprintfW(m, L"result %c %x", (WCHAR)s[2], v); BLog(m); }     // 1.5.1
        gLastError = (int)v; gLastCmd = s[2];
        if (s[2] == 'W') { gUssdWait = 0; if (v) gUssdOpen = 0; }
        if (!v && (s[2] == 'D' || s[2] == 'W')) gNumber[0] = 0;     // dialled or sent: the next starts from an empty number
    }
    InvalidateRect(gWnd, NULL, FALSE);
}

// ---- drawing ---------------------------------------------------------------------------------------------------------
#define C_BG RGB(18, 18, 20)
#define C_KEY RGB(44, 44, 48)
#define C_KEY_DOWN RGB(80, 80, 88)
#define C_TEXT RGB(240, 240, 240)
#define C_DIM RGB(150, 150, 155)
#define C_GREEN RGB(38, 166, 91)
#define C_RED RGB(222, 58, 48)
#define C_WARN RGB(120, 70, 20)

static HFONT Font(int px, int weight, const WCHAR* face) { return CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face); }

static void Text(HDC dc, const WCHAR* s, int n, BOX b, int px, int weight, COLORREF col, UINT fmt)
{
    HFONT f = Font(px, weight, L"Segoe UI"), o = SelectObject(dc, f); RECT r = { b.L, b.T, b.Rt, b.B };
    SetTextColor(dc, col);
    DrawTextW(dc, s, n, &r, fmt | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, o); DeleteObject(f);
}

static void Round(HDC dc, const CIRCLE* c, COLORREF fill)
{
    HBRUSH b = CreateSolidBrush(fill), ob = SelectObject(dc, b); HPEN op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, c->X - c->R, c->Y - c->R, c->X + c->R + 1, c->Y + c->R + 1);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b);
}

// Icon of the Segoe MDL2 Assets font in the middle of a round button.
static void Icon(HDC dc, const CIRCLE* c, WCHAR glyph, int px, COLORREF col)
{
    HFONT f = Font(px, FW_NORMAL, L"Segoe MDL2 Assets"), o = SelectObject(dc, f); RECT r = { c->X - c->R, c->Y - c->R, c->X + c->R, c->Y + c->R };
    SetTextColor(dc, col);
    DrawTextW(dc, &glyph, 1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, o); DeleteObject(f);
}

static int Widen(const char* s, WCHAR* o, int max) { int n = 0; while (s[n] && n < max) { o[n] = (WCHAR)(unsigned char)s[n]; n++; } return n; }

static void FormatTime(WCHAR* o, DWORD sec) { wsprintfW(o, L"%u:%02u", sec / 60, sec % 60); }

// 1.5: networks over the number: "1 Kyivstar 4G ▂▄▆" (and SIM 2 on the right half); nothing before the service tells them.
static const WCHAR* RatName(int rat) { static const WCHAR* t[5] = { L"", L"2G", L"3G", L"4G", L"5G" }; return rat >= 0 && rat <= 4 ? t[rat] : L""; }
static void Bars(HDC dc, int x, int bottom, int h, int bars)        // 4 bars, those of the signal bright; width 2 h
{
    int i, bw = h * 2 / 5;
    for (i = 0; i < 4; i++) {
        RECT r = { x + i * (bw + bw / 2), bottom - h * (i + 1) / 4, x + i * (bw + bw / 2) + bw, bottom }; HBRUSH b = CreateSolidBrush(i < bars ? C_TEXT : C_KEY);
        FillRect(dc, &r, b); DeleteObject(b);
    }
}
static void NetText(const NET* n, int sim, WCHAR* w)
{
    WCHAR name[16]; int k = Widen(n->Name, name, 15);
    name[k] = 0;
    if (!n->Known) wsprintfW(w, L"%d —", sim);
    else if (!n->Service) wsprintfW(w, L"%d %s%sнет сети", sim, name, k ? L" · " : L"");
    else wsprintfW(w, L"%d %s %s", sim, k ? name : L"сеть", RatName(n->Rat));
}
static void Nets(HDC dc)
{
    int i, cnt = 1 + gDual, k = gL.Min, part = (gL.Nets.Rt - gL.Nets.L) / cnt, h = (gL.Nets.B - gL.Nets.T) * 45 / 100, first = OnlySim() == 2; WCHAR w[48];
    if (!gNet[0].Known && !gNet[1].Known) return;
    for (i = 0; i < cnt; i++) {
        BOX b = { gL.Nets.L + part * i, gL.Nets.T, gL.Nets.L + part * (i + 1) - h * 2, gL.Nets.B }; RECT r = { 0, 0, 0, 0 };
        HFONT f = Font(k * 35 / 1000, FW_NORMAL, L"Segoe UI"), o; const NET* nt = &gNet[i + first];
        NetText(nt, i + first + 1, w);
        Text(dc, w, -1, b, k * 35 / 1000, FW_NORMAL, nt->Known && nt->Service ? C_TEXT : C_DIM, DT_LEFT | DT_END_ELLIPSIS);
        o = SelectObject(dc, f); DrawTextW(dc, w, -1, &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX); SelectObject(dc, o); DeleteObject(f);
        if (nt->Known && nt->Service && nt->Bars >= 0)
            Bars(dc, LMin(b.L + r.right + h / 2, b.Rt), (b.T + b.B) / 2 + h / 2, h, nt->Bars);
    }
}

// 1.5: icon of SIM 2 in the notification area: "2" and its bars, the tooltip with both networks; a click opens the window.
#define WM_APP_TRAY (WM_APP + 9)
#define TRAY_ID 1
static UINT gTaskbarCreated;
static int gTrayOn, gTrayNet = 1;                       // gTrayNet: the networks changed since the icon was made
static HICON gTrayIcon;
static HICON MakeTrayIcon(const NET* n)
{
    int s = GetSystemMetrics(SM_CXSMICON), i, bars = n->Known && n->Service && n->Bars > 0 ? n->Bars : 0;
    BITMAPINFO bi; void* bits = NULL; HDC dc = CreateCompatibleDC(NULL); HBITMAP col, mask, ob; ICONINFO ii; HICON icon = NULL; DWORD* px; BYTE* zero;
    if (s < 16) s = 16;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = s; bi.bmiHeader.biHeight = -s; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    col = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    zero = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)(s * s / 8 + s * 2));
    if (!dc || !col || !bits || !zero) goto out;
    memset(bits, 0, (size_t)s * s * 4);
    ob = SelectObject(dc, col);
    SetBkMode(dc, TRANSPARENT);
    { BOX t = { 0, 0, s * 45 / 100, s }; Text(dc, L"2", 1, t, s, FW_BOLD, RGB(255, 255, 255), DT_CENTER); }
    for (i = 0; i < 4; i++) {
        RECT r = { s * 48 / 100 + i * s * 13 / 100, s - s * (i + 1) * 22 / 100, s * 48 / 100 + i * s * 13 / 100 + s * 9 / 100, s - s / 16 };
        HBRUSH b = CreateSolidBrush(i < bars ? RGB(255, 255, 255) : RGB(110, 110, 110)); FillRect(dc, &r, b); DeleteObject(b);
    }
    SelectObject(dc, ob);
    GdiFlush();
    for (px = bits, i = 0; i < s * s; i++) if (px[i] & 0xFFFFFF) px[i] |= 0xFF000000u;      // GDI leaves alpha 0: drawn = opaque
    mask = CreateBitmap(s, s, 1, 1, zero);
    ii.fIcon = TRUE; ii.xHotspot = ii.yHotspot = 0; ii.hbmMask = mask; ii.hbmColor = col;
    if (mask) { icon = CreateIconIndirect(&ii); DeleteObject(mask); }
out:
    if (col) DeleteObject(col);
    if (dc) DeleteDC(dc);
    if (zero) HeapFree(GetProcessHeap(), 0, zero);
    return icon;
}
static int SmsUnread(void);                             // 1.6, phone_smsui.c
static int gTrayUnread = -1;
static void Tray(int force)                             // force: the taskbar came back (explorer restarted)
{
    NOTIFYICONDATAW d; WCHAR a[48], b[48]; HICON old = gTrayIcon; int unread = SmsUnread();
    if (!force && gTrayOn && gNet[1].Known && unread == gTrayUnread && gTrayIcon && !gTrayNet) return;     // 1.6: SMS lines change nothing here
    gTrayUnread = unread; gTrayNet = 0;
    memset(&d, 0, sizeof d);
    d.cbSize = sizeof d; d.hWnd = gWnd; d.uID = TRAY_ID;
    if (!gNet[1].Known) { if (gTrayOn) Shell_NotifyIconW(NIM_DELETE, &d); gTrayOn = 0; return; }     // 1.6.2: the icon is of SIM 2
    gTrayIcon = MakeTrayIcon(&gNet[1]);
    NetText(&gNet[0], 1, a); NetText(&gNet[1], 2, b);
    d.uFlags = NIF_MESSAGE | NIF_TIP | (gTrayIcon ? NIF_ICON : 0); d.uCallbackMessage = WM_APP_TRAY; d.hIcon = gTrayIcon;
    if (unread) wsprintfW(d.szTip, L"SIM %s\nSIM %s\nSMS: новых %d", a, b, unread);
    else wsprintfW(d.szTip, L"SIM %s\nSIM %s", a, b);
    if (force || !gTrayOn) gTrayOn = Shell_NotifyIconW(NIM_ADD, &d) || Shell_NotifyIconW(NIM_MODIFY, &d);
    else Shell_NotifyIconW(NIM_MODIFY, &d);
    if (old) DestroyIcon(old);
}
static void TrayBalloon(int sim, const WCHAR* title, const WCHAR* text)     // 1.6: a new SMS (1.6.6: of SIM sim)
{
    NOTIFYICONDATAW d;
    if (!gTrayOn) return;
    memset(&d, 0, sizeof d);
    d.cbSize = sizeof d; d.hWnd = gWnd; d.uID = TRAY_ID; d.uFlags = NIF_INFO; d.dwInfoFlags = NIIF_INFO;
    wsprintfW(d.szInfoTitle, L"SMS SIM %d · %.40s", sim, title);
    lstrcpynW(d.szInfo, text[0] ? text : L" ", 200);
    Shell_NotifyIconW(NIM_MODIFY, &d);
}
static void NetsChanged(void)
{
    int dual = gNet[0].Known && gNet[1].Known;         // 1.6.2: both cards
    int hide = !gNet[0].Known | !gNet[1].Known << 1;    // 1.6.3: send buttons of the cards only
    if (dual != gDual || hide != gL.SendHide) { RECT r; gDual = dual; gL.Dual = dual; gL.SendHide = hide; GetClientRect(gWnd, &r); Layout(&gL, r.right, r.bottom); TouchClear(&gT); }
    gTrayNet = 1; Tray(0);
}

#include "phone_smsui.c"                                // 1.6

static void Paint(HDC dc)
{
    static const WCHAR* letters[12] = { L"", L"ABC", L"DEF", L"GHI", L"JKL", L"MNO", L"PQRS", L"TUV", L"WXYZ", L"", L"+", L"" };
    RECT all = { 0, 0, gL.W, gL.H }; HBRUSH bg = CreateSolidBrush(C_BG); WCHAR w[64]; int n, i, k = gL.Min;
    FillRect(dc, &all, bg); DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);
    if (!gLink || !gModem) {                            // banner
        HBRUSH b = CreateSolidBrush(C_WARN); RECT r = { gL.Banner.L, gL.Banner.T, gL.Banner.Rt, gL.Banner.B };
        FillRect(dc, &r, b); DeleteObject(b);
        Text(dc, !gLink ? L"Нет связи со службой m52phone" : L"Модем не отвечает", -1, gL.Banner, k * 4 / 100, FW_NORMAL, C_TEXT, DT_CENTER);
    }
    if (Scr() == SCR_SMS || Scr() == SCR_SMS_NEW) { SmsPaint(dc, Scr()); return; }     // 1.6
    if (gScreen == SCR_DIAL && gEnded) {
        BOX t = gL.Name, s = gL.Status;
        if (gEndedNumber[0]) n = Widen(gEndedNumber, w, 63); else { lstrcpyW(w, L"Номер скрыт"); n = -1; }
        Text(dc, w, n, t, k * 9 / 100, 350, C_TEXT, DT_CENTER);
        if (gEndedTime != (DWORD)-1) { WCHAR tm[16]; FormatTime(tm, gEndedTime); wsprintfW(w, L"Вызов завершён · %s", tm); } else lstrcpyW(w, L"Вызов завершён");
        Text(dc, w, -1, s, k * 5 / 100, FW_NORMAL, C_DIM, DT_CENTER);
        return;
    }
    if (gScreen == SCR_DIAL) {
        Icon(dc, &gL.Btn[B_CLOSE], 0xE711, k * 6 / 100, C_DIM);                  // ✕
        n = Widen(gNumber, w, 63);
        Text(dc, w, n, gL.Number, n > 13 ? k * 7 / 100 : k * 10 / 100, 350, C_TEXT, DT_CENTER);
        if (gNumber[0]) Icon(dc, &gL.Btn[B_BACK], 0xE750, k * 7 / 100, TouchIsDown(&gT, B_BACK) ? C_TEXT : C_DIM);   // backspace
        for (i = 0; i < 12; i++) {
            const CIRCLE* c = &gL.Btn[i]; BOX d = { c->X - c->R, c->Y - c->R * 70 / 100, c->X + c->R, c->Y + c->R * 20 / 100 }, e = { c->X - c->R, c->Y + c->R * 15 / 100, c->X + c->R, c->Y + c->R * 60 / 100 };
            WCHAR ch = (WCHAR)KeyChar[i];
            Round(dc, c, TouchIsDown(&gT, i) ? C_KEY_DOWN : C_KEY);
            if (!letters[i][0]) d = (BOX){ c->X - c->R, c->Y - c->R, c->X + c->R, c->Y + c->R };
            Text(dc, &ch, 1, d, c->R * 80 / 100, 350, C_TEXT, DT_CENTER);
            if (letters[i][0]) Text(dc, letters[i], -1, e, c->R * 26 / 100, FW_SEMIBOLD, C_DIM, DT_CENTER);
        }
        Nets(dc);                                       // 1.5
        if (gNet[0].Known || gNet[1].Known || gSmsPN) {     // 1.6.6: SMS of both SIMs; 1.6: SMS of SIM 2, with the count of new ones (1.6.2: also with SIM 2 alone)
            const CIRCLE* c = &gL.Btn[B_SMS]; int u = SmsUnread();
            Round(dc, c, TouchIsDown(&gT, B_SMS) ? C_KEY_DOWN : C_KEY);
            Icon(dc, c, 0xE715, c->R, C_TEXT);           // Mail
            if (u) { CIRCLE d = { c->X + c->R * 70 / 100, c->Y - c->R * 70 / 100, c->R * 45 / 100 }; BOX t = { d.X - d.R, d.Y - d.R, d.X + d.R, d.Y + d.R }; WCHAR nb[8];
                     Round(dc, &d, C_RED); wsprintfW(nb, L"%d", u > 9 ? 9 : u); Text(dc, nb, -1, t, d.R * 140 / 100, FW_BOLD, C_TEXT, DT_CENTER); }
        }
        for (i = 0; i < 1 + gDual; i++) {               // 1.5: with two SIMs a button for each, its number in the corner and the operator under it
            int b = i ? B_CALL2 : B_CALL; const CIRCLE* c = &gL.Btn[b];
            Round(dc, c, TouchIsDown(&gT, b) ? RGB(30, 130, 70) : C_GREEN);
            Icon(dc, c, 0xE717, c->R, C_TEXT);           // handset
            if (gDual || OnlySim() == 2) {               // 1.6.2: the button of SIM 2 alone says "2"
                BOX d = { c->X + c->R * 30 / 100, c->Y + c->R * 15 / 100, c->X + c->R * 85 / 100, c->Y + c->R * 75 / 100 }; int si = gDual ? i : 1; WCHAR ch = (WCHAR)('1' + si);
                Text(dc, &ch, 1, d, c->R * 45 / 100, FW_BOLD, C_TEXT, DT_CENTER);
                n = gNet[si].Name[0] ? Widen(gNet[si].Name, w, 15) : 0;
                if (!n) { wsprintfW(w, L"SIM %d", si + 1); n = -1; }
                Text(dc, w, n, gL.CallName[i], k * 32 / 1000, FW_NORMAL, C_DIM, DT_CENTER);
            }
        }
        if (gUssdWait) Text(dc, L"Запрос USSD…", -1, gL.DialHint, k * 4 / 100, FW_NORMAL, C_DIM, DT_CENTER);
        else if (gLastError) {                          // 1.3.2: known errors in words ("Нет сети" instead of "Ошибка USSD 1000d")
            const WCHAR* e = ErrorWords((unsigned)gLastError);
            if (!gNet[0].Known && !gNet[1].Known) lstrcpyW(w, L"Нет SIM-карты");     // 1.6.3: the modem has no card (18.12: USSD 10003)
            else if (e) wsprintfW(w, gLastCmd == 'W' ? L"USSD: %s" : L"%s", e); else wsprintfW(w, gLastCmd == 'W' ? L"Ошибка USSD %x" : L"Ошибка вызова %x", gLastError);
            Text(dc, w, -1, gL.DialHint, k * 4 / 100, FW_NORMAL, C_RED, DT_CENTER); }
        else if (gUssdOpen) Text(dc, L"Сеть ждёт ответа: наберите и нажмите вызов", -1, gL.DialHint, k * 35 / 1000, FW_NORMAL, C_DIM, DT_CENTER);
        return;
    }
    {   // incoming or a call
        int idx = gScreen == SCR_INCOMING ? FindState(&gCalls, CS_INCOMING) : 0; const CALL* x; const WCHAR* st;
        if (idx < 0) idx = 0;
        for (i = 0; i < gCalls.Count && gScreen == SCR_CALL; i++) if (gCalls.Call[i].State != CS_WAITING) { idx = i; break; }
        x = &gCalls.Call[idx];
        if (x->Number[0]) n = Widen(x->Number, w, 63); else { lstrcpyW(w, L"Номер скрыт"); n = -1; }
        Text(dc, w, n, gL.Name, k * 9 / 100, 350, C_TEXT, DT_CENTER);
        switch (x->State) {
        case CS_INCOMING: st = L"Входящий вызов"; break;
        case CS_ORIGINATING: case CS_CC_IN_PROGRESS: case CS_SETUP: st = L"Вызов…"; break;
        case CS_ALERTING: st = L"Гудки…"; break;
        case CS_HOLD: st = L"На удержании"; break;
        case CS_DISCONNECTING: st = L"Завершение…"; break;
        default: st = NULL;
        }
        if (st) lstrcpyW(w, st); else FormatTime(w, (GetTickCount() - gTalkStart[CallKey(x)]) / 1000);
        if (gDual || x->Sim == 2) lstrcpyW(w + lstrlenW(w), x->Sim == 2 ? L" · SIM 2" : L" · SIM 1");     // 1.5
        if (gScreen == SCR_CALL && gAudioMode) lstrcpyW(w + lstrlenW(w), gAudioMode == 2 ? L" · гарнитура" : L" · наушники");      // 1.2
        Text(dc, w, -1, gL.Status, k * 5 / 100, FW_NORMAL, C_DIM, DT_CENTER);
        if (gScreen == SCR_INCOMING) {
            Round(dc, &gL.Btn[B_ANSWER], TouchIsDown(&gT, B_ANSWER) ? RGB(30, 130, 70) : C_GREEN);
            Icon(dc, &gL.Btn[B_ANSWER], 0xE717, gL.Btn[B_ANSWER].R, C_TEXT);
            Round(dc, &gL.Btn[B_REJECT], TouchIsDown(&gT, B_REJECT) ? RGB(170, 40, 30) : C_RED);
            Icon(dc, &gL.Btn[B_REJECT], 0xE778, gL.Btn[B_REJECT].R, C_TEXT);
            { BOX a = { gL.Btn[B_ANSWER].X - gL.Btn[B_ANSWER].R * 2, gL.Hint.T, gL.Btn[B_ANSWER].X + gL.Btn[B_ANSWER].R * 2, gL.Hint.B },
                  r = { gL.Btn[B_REJECT].X - gL.Btn[B_REJECT].R * 2, gL.Hint.T, gL.Btn[B_REJECT].X + gL.Btn[B_REJECT].R * 2, gL.Hint.B };
              Text(dc, L"Ответить", -1, a, k * 4 / 100, FW_NORMAL, C_DIM, DT_CENTER);
              Text(dc, L"Отклонить", -1, r, k * 4 / 100, FW_NORMAL, C_DIM, DT_CENTER); }
        } else {
            static const WCHAR* labels[3] = { L"Клавиатура", L"Без звука", L"Динамик" };
            static const WCHAR glyphs[3] = { 0xE75F, 0xE720, 0xE7F5 };     // Dialpad, Microphone, Speakers (Segoe MDL2 Assets)
            int on[3] = { gPad, gMuted, gSpeaker }, b;
            if (gPad) for (i = 0; i < 12; i++) {
                const CIRCLE* c = &gL.Btn[B_TONE0 + i]; BOX d = { c->X - c->R, c->Y - c->R, c->X + c->R, c->Y + c->R }; WCHAR ch = (WCHAR)KeyChar[i];
                Round(dc, c, TouchIsDown(&gT, B_TONE0 + i) ? C_KEY_DOWN : C_KEY);
                Text(dc, &ch, 1, d, c->R * 80 / 100, 350, C_TEXT, DT_CENTER);
            }
            for (b = 0; b < 3; b++) {
                const CIRCLE* c = &gL.Btn[B_PAD + b]; BOX t = { c->X - c->R * 2, gL.Labels.T, c->X + c->R * 2, gL.Labels.B };
                COLORREF fill = on[b] ? C_TEXT : TouchIsDown(&gT, B_PAD + b) ? C_KEY_DOWN : C_KEY, fg = on[b] ? C_BG : C_TEXT;
                Round(dc, c, fill);
                Icon(dc, c, glyphs[b], c->R * 85 / 100, fg);
                if (b == 1 && gMuted) { HPEN p = CreatePen(PS_SOLID, c->R / 10 + 1, C_BG), op = SelectObject(dc, p);    // crossed out
                    MoveToEx(dc, c->X - c->R / 2, c->Y - c->R / 2, NULL); LineTo(dc, c->X + c->R / 2, c->Y + c->R / 2); SelectObject(dc, op); DeleteObject(p); }
                Text(dc, labels[b], -1, t, k * 32 / 1000, FW_NORMAL, C_DIM, DT_CENTER);
            }
            if (!gPad) {                                    // volume: - [bar of 10] +
                const BOX* v = &gL.Volume; int seg = (v->Rt - v->L) / VOL_LEVELS, gap = seg / 6 + 1;
                for (b = 0; b < 2; b++) { const CIRCLE* c = &gL.Btn[B_VOLDN + b];
                    Round(dc, c, TouchIsDown(&gT, B_VOLDN + b) ? C_KEY_DOWN : C_KEY); Icon(dc, c, b ? 0xE710 : 0xE738, c->R * 80 / 100, C_TEXT); }   // Add, Remove
                for (i = 0; i < VOL_LEVELS; i++) {
                    RECT r = { v->L + i * seg + gap / 2, v->T, v->L + (i + 1) * seg - gap / 2, v->B }; HBRUSH br = CreateSolidBrush(i < (gAudioMode ? gHpVol : gVolume) ? C_GREEN : C_KEY);
                    FillRect(dc, &r, br); DeleteObject(br);
                }
                { BOX t = { v->L, v->B + (v->B - v->T), v->Rt, v->B + (v->B - v->T) * 4 }; Text(dc, gSpeaker ? L"Громкость динамика" : gAudioMode ? L"Громкость наушников" : L"Громкость", -1, t, k * 32 / 1000, FW_NORMAL, C_DIM, DT_CENTER); }
            }
            Round(dc, &gL.Btn[B_HANGUP], TouchIsDown(&gT, B_HANGUP) ? RGB(170, 40, 30) : C_RED);
            Icon(dc, &gL.Btn[B_HANGUP], 0xE778, gL.Btn[B_HANGUP].R, C_TEXT);
        }
    }
}

// ---- input -----------------------------------------------------------------------------------------------------------
static void VolStep(int d)                              // one level, shown at once; the service answers with "V n"
{
    int v = (gAudioMode ? gHpVol : gVolume) + d;
    if (gAudioMode) {                                   // 1.7.9: the call is in the headphones
        if (v < 0 || v > VOL_LEVELS) return;
        gHpVol = v; gHpWant = v; SetEvent(gAudioWake); InvalidateRect(gWnd, NULL, FALSE); return;
    }
    if (v < 0 || v > VOL_LEVELS || !gCalls.Count) return;
    gVolume = v; SendCmd('V', NULL, (unsigned)v); InvalidateRect(gWnd, NULL, FALSE);
}
static void Press(int b)
{
    int n = PlStrLen(gNumber), in;
    if (b >= B_KEY0 && b <= B_KEY_LAST) {
        if (n < MAX_NUMBER) { gNumber[n] = KeyChar[b]; gNumber[n + 1] = 0; }
        PlaySoundW((LPCWSTR)gKeyWav[b], NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
        gLastError = 0;
    } else if (b == B_BACK && n) gNumber[n - 1] = 0;
    else if (b == B_CLOSE) ShowWindow(gWnd, SW_HIDE);
    else if (b == B_SMS && (gNet[0].Known || gNet[1].Known || gSmsPN)) SmsOpen();     // 1.6 (1.6.6: any SIM)
    else if (b == B_SMS_BACK) SmsBack();
    else if (b == B_SMS_NEW) SmsCompose(NULL);
    else if (b == B_SMS_SEND || b == B_SMS_SEND2) SmsSend(b == B_SMS_SEND2 ? 2 : 1);     // 1.6.1: the SIM of the button
    else if ((b == B_CALL || b == B_CALL2) && ValidNumber(gNumber) && !gUssdWait) {
        unsigned sim = b == B_CALL2 || OnlySim() == 2;   // 1.5: the button of SIM 2 (1.6.2: or the only one)
        int cancel; char kind = DialKind(gNumber, gUssdOpen, &cancel); WCHAR t[120];
        wsprintfW(t, L"call button SIM %u: %d characters, first %c last %c, ussd code %d, menu open %d -> %s%s", sim + 1, n, (WCHAR)gNumber[0], (WCHAR)gNumber[n - 1],
            IsUssdCode(gNumber), gUssdOpen, kind == 'W' ? L"USSD" : L"call", cancel ? L" (menu closed first)" : L"");
        BLog(t);
        gLastError = 0;
        if (cancel) { gUssdOpen = 0; SendCmd('X', NULL, 0); }                      // 1.5.1
        if (kind == 'W') { gUssdWait = 1; SendCmd('W', gNumber, sim); }           // 1.2: *111# goes to the network, not as a call
        else SendCmd('D', gNumber, sim);
    }
    else if (b == B_ANSWER && (in = FindState(&gCalls, CS_INCOMING)) >= 0) { RingOff(); SendCmd('A', NULL, CallKey(&gCalls.Call[in])); }
    else if (b == B_REJECT && (in = FindState(&gCalls, CS_INCOMING)) >= 0) { RingOff(); SendCmd('H', NULL, CallKey(&gCalls.Call[in])); }
    else if (b == B_HANGUP) SendCmd('H', NULL, 0);
    else if (b == B_PAD) gPad = !gPad;
    else if (b == B_MUTE) SendCmd('U', NULL, (unsigned)!gMuted);
    else if (b == B_SPEAKER) SendCmd('P', NULL, (unsigned)!gSpeaker);
    else if (b == B_VOLDN) VolStep(-1);
    else if (b == B_VOLUP) VolStep(1);
    else if (b >= B_TONE0 && b <= B_TONE_LAST) {         // key tone into the call
        int i, id = -1; char k[2] = { KeyChar[b - B_TONE0], 0 };
        for (i = 0; i < gCalls.Count; i++) if (gCalls.Call[i].State == CS_CONVERSATION) id = (int)CallKey(&gCalls.Call[i]);
        if (id >= 0) SendCmd('T', k, (unsigned)id);
    }
    InvalidateRect(gWnd, NULL, FALSE);
}

// ---- fingers: down/up for every contact (pointer id); the mouse is contact MOUSE_ID --------------------------------------
#define MOUSE_ID 0xFFFFFFFFu
static void HoldTimers(void)                            // long-press timers live while some contact holds their key
{
    if (!TouchIsDown(&gT, B_BACK)) KillTimer(gWnd, T_CLEAR);
    if (!TouchIsDown(&gT, B_KEY0 + 10)) KillTimer(gWnd, T_PLUS);
}
static void FingerDown(unsigned id, int x, int y)
{
    int b, act;
    if (gEnded && gScreen == SCR_DIAL) {                // a tap closes "call ended"; this contact does nothing more
        gEnded = 0; KillTimer(gWnd, T_ENDED); TouchDown(&gT, id, -1, 1); InvalidateRect(gWnd, NULL, FALSE); return;
    }
    b = HitButton(&gL, Scr(), x, y);
    if (Scr() == SCR_SMS && b < 0 && y >= gL.SmsList.T) { SmsDown(id, y); return; }     // 1.6: the list scrolls under the finger
    act = TouchDown(&gT, id, b, !gNumber[0]);
    if (b == B_BACK && TouchCount(&gT, B_BACK) == 1) SetTimer(gWnd, T_CLEAR, 700, NULL);             // hold: clear the number
    if (b == B_KEY0 + 10 && act < 0 && TouchCount(&gT, b) == 1) SetTimer(gWnd, T_PLUS, 600, NULL);   // hold 0 at the start: +
    if (act >= 0) Press(act);
    InvalidateRect(gWnd, NULL, FALSE);
}
static void FingerUp(unsigned id, int x, int y)
{
    int act;
    if (gLt.Active && gLt.Id == id) { SmsUp(id, y); return; }     // 1.6
    act = TouchUp(&gT, id, HitButton(&gL, Scr(), x, y));
    HoldTimers();
    if (act >= 0) Press(act);
    InvalidateRect(gWnd, NULL, FALSE);
}

static void FitScreen(void)
{
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    SetWindowPos(gWnd, NULL, 0, 0, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_SIZE: gL.Dual = gDual; Layout(&gL, LOWORD(lp), HIWORD(lp)); SyncEdits(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_DISPLAYCHANGE: FitScreen(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps), mem = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, gL.W, gL.H), ob = SelectObject(mem, bm);
        Paint(mem);
        BitBlt(dc, 0, 0, gL.W, gL.H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem); EndPaint(h, &ps);
        return 0; }
    case WM_POINTERDOWN: case WM_POINTERUP: {          // finger or pen: each contact on its own, no wait for a mouse click
        POINTER_INPUT_TYPE type = PT_MOUSE; UINT32 id = GET_POINTERID_WPARAM(wp); POINT pt;
        if (!GetPointerType(id, &type) || (type != PT_TOUCH && type != PT_PEN)) break;   // the mouse goes the old way
        pt.x = (short)LOWORD(lp); pt.y = (short)HIWORD(lp); ScreenToClient(h, &pt);
        if (m == WM_POINTERDOWN) FingerDown(id, pt.x, pt.y);
        else if (IS_POINTER_CANCELED_WPARAM(wp)) { TouchCancel(&gT, id); HoldTimers(); InvalidateRect(h, NULL, FALSE); }
        else FingerUp(id, pt.x, pt.y);
        return 0; }
    case WM_POINTERUPDATE: {                           // 1.6: scrolling the SMS list
        UINT32 id = GET_POINTERID_WPARAM(wp); POINT pt;
        if (!gLt.Active || gLt.Id != id) break;
        pt.x = (short)LOWORD(lp); pt.y = (short)HIWORD(lp); ScreenToClient(h, &pt);
        SmsMove(id, pt.y); return 0; }
    case WM_MOUSEMOVE: if (gLt.Active && gLt.Id == MOUSE_ID) SmsMove(MOUSE_ID, (short)HIWORD(lp)); return 0;
    case WM_MOUSEWHEEL: if (Scr() == SCR_SMS) SmsScrollTo(gSmsScroll - GET_WHEEL_DELTA_WPARAM(wp) * gL.H / 2400); return 0;
    case WM_CTLCOLOREDIT: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_KEY); return (LRESULT)gEdBrush;
    case WM_COMMAND: if (HIWORD(wp) == EN_CHANGE) { RECT ir = { gL.SmsInfo.L, gL.SmsInfo.T, gL.SmsInfo.Rt, gL.SmsInfo.B }; gSmsErr = 0; InvalidateRect(h, &ir, FALSE); } return 0;
    case WM_POINTERCAPTURECHANGED: TouchCancel(&gT, GET_POINTERID_WPARAM(wp)); HoldTimers(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONDOWN: SetCapture(h); FingerDown(MOUSE_ID, (short)LOWORD(lp), (short)HIWORD(lp)); return 0;
    case WM_LBUTTONUP: ReleaseCapture(); FingerUp(MOUSE_ID, (short)LOWORD(lp), (short)HIWORD(lp)); return 0;
    case WM_CHAR:                                       // a hardware or the touch keyboard works too
        if (Scr() != SCR_DIAL) { if (wp == 27 && gSms) SmsBack(); return 0; }
        { int i; for (i = 0; i < 12; i++) if ((WCHAR)KeyChar[i] == wp) Press(i); }
        if (wp == '+' && !gNumber[0]) { gNumber[0] = '+'; gNumber[1] = 0; InvalidateRect(h, NULL, FALSE); }
        if (wp == '\b') Press(B_BACK);
        if (wp == '\r') Press(B_CALL);
        if (wp == 27) Press(B_CLOSE);
        return 0;
    case WM_TIMER:
        if (wp == T_CLEAR) { KillTimer(h, T_CLEAR); gNumber[0] = 0; TouchHeld(&gT, B_BACK); }
        if (wp == T_PLUS) { KillTimer(h, T_PLUS); if (!gNumber[0]) { gNumber[0] = '+'; gNumber[1] = 0; } TouchHeld(&gT, B_KEY0 + 10); }
        if (wp == T_ENDED) { KillTimer(h, T_ENDED); gEnded = 0; }
        if (wp == T_SMSHOLD) { SmsHold(); return 0; }   // 1.6
        if (wp == T_TICK) ProxTick();                   // 1.7
        if (wp == T_TICK && gScreen == SCR_INCOMING && ++gWakeTicks % 4 == 0) WakeScreen();     // 1.3.2: every 2 s while it rings
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_HOTKEY: if (wp == HK_VOLDN || wp == HK_VOLUP) VolStep(wp == HK_VOLUP ? 1 : -1); return 0;
    case WM_APPCOMMAND: {                               // volume keys reach the window this way if the hot keys were not given
        int c = GET_APPCOMMAND_LPARAM(lp);
        if (gAwake && (c == APPCOMMAND_VOLUME_UP || c == APPCOMMAND_VOLUME_DOWN)) { VolStep(c == APPCOMMAND_VOLUME_UP ? 1 : -1); return TRUE; }
        break; }
    case WM_APP_LINE: Line((const char*)lp); HeapFree(GetProcessHeap(), 0, (void*)lp); return 0;
    case WM_APP_HPVOL: if (gHpWant < 0) gHpVol = (int)wp; InvalidateRect(h, NULL, FALSE); return 0;      // 1.7.9
    case WM_APP_HEADSET: gHeadset = (int)wp; BridgeUpdate(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_APP_NEAR: gNear = (int)wp; CoverSet(); return 0;     // 1.7
    case WM_POWERBROADCAST: if (wp == PBT_POWERSETTINGCHANGE) ProxDisplay((const POWERBROADCAST_SETTING*)lp); return TRUE;     // 1.7
    case WM_APP_LINK:
        gLink = (int)wp; gBridgeSent = -1; gUssdWait = 0; gBridge = 0;
        if (!gLink) { CALLS none = { 0 }; gModem = 0; NewCalls(&none); gEnded = 0; memset(gNet, 0, sizeof gNet); NetsChanged(); } else BridgeUpdate();
        InvalidateRect(h, NULL, FALSE); return 0;
    case WM_APP_SHOW: ShowFront(); SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); return 0;
    case WM_CLOSE: ShowWindow(h, SW_HIDE); return 0;    // stays running for incoming calls
    case WM_APP_TRAY: if (lp == NIN_BALLOONUSERCLICK) { ShowFront(); SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); if (gScreen == SCR_DIAL) SmsOpen(); return 0; }
                      if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK || lp == NIN_SELECT || lp == NIN_KEYSELECT) { ShowFront(); SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); } return 0;
    }
    if (m == gTaskbarCreated && gTaskbarCreated) { gTrayOn = 0; Tray(1); return 0; }     // 1.5
    return DefWindowProcW(h, m, wp, lp);
}

void __cdecl mainCRTStartup(void)
{
    WNDCLASSEXW wc; MSG msg; const WCHAR* cmd = GetCommandLineW(); int background = 0, i; HANDLE t;
    for (i = 0; cmd[i]; i++) if (cmd[i] == L'-' && cmd[i + 1] == L'-' && cmd[i + 2] == L'b') background = 1;
    CreateMutexW(NULL, TRUE, L"Local\\m52phone-ui");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(Class, NULL);
        if (other && !background) { AllowSetForegroundWindow(ASFW_ANY); PostMessageW(other, WM_APP_SHOW, 0, 0); }
        ExitProcess(0);
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    InitializeCriticalSection(&gPipeLock);
    gTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    MakeSounds();
    gAudioWake = CreateEventW(NULL, FALSE, FALSE, NULL);
    gRingWake = CreateEventW(NULL, FALSE, FALSE, NULL); gRingIdle = CreateEventW(NULL, TRUE, TRUE, NULL);      // 1.7.7
    memset(&wc, 0, sizeof wc); wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc; wc.hInstance = GetModuleHandleW(NULL); wc.hCursor = LoadCursorW(NULL, IDC_ARROW); wc.lpszClassName = Class;
    RegisterClassExW(&wc);
    gWnd = CreateWindowExW(0, Class, L"Телефон", WS_POPUP | WS_CLIPCHILDREN, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), NULL, NULL, wc.hInstance, NULL);
    if (!gWnd) ExitProcess(1);
    { RECT r; GetClientRect(gWnd, &r); Layout(&gL, r.right, r.bottom); }
    ProxStart(wc.hInstance);                            // 1.7
    SmsCreateEdits(gWnd);                               // 1.6
    SmsHistLoad();                                      // 1.6.1
    t = CreateThread(NULL, 0, PipeThread, NULL, 0, NULL);
    if (t) CloseHandle(t);
    t = CreateThread(NULL, 0, AudioThread, NULL, 0, NULL);        // 1.2: headset bridge
    if (t) CloseHandle(t);
    t = CreateThread(NULL, 0, RingThread, NULL, 0, NULL);         // 1.7.8: ring tone (1.7.7 never started it: no ring tone at all)
    if (t) CloseHandle(t);
    if (!background) { ShowWindow(gWnd, SW_SHOWNORMAL); SetForegroundWindow(gWnd); }
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    ExitProcess(0);
}
