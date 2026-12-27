// SPDX-License-Identifier: BSD-2-Clause
// m52phone-ui 1.7: the screen goes black at the ear, included by m52phone-ui.c.
// The proximity sensor (STK33911 behind the ADSP, qcSensors) is read through the Windows Sensor API on its own thread.
// Measured on the phone 20.12.2026 (Win11/proximity-test-20261220):
//   - a subscription kept open may stay silent, so the sensor is opened again about once a second, as in the Linux port;
//   - while something covers it, "near" comes 0.31-0.36 s after each opening; uncovered there is mostly no event at all;
//   - GetData blocks for 5 s and returns nothing: events only.
// So: near = a near event; far = a far event, or PROX_MISSES openings in a row without any event (ProxStep, phone_logic.h).
// The panel must stay powered (the sensor goes silent with it): a black topmost window is shown over everything, on the AMOLED
// panel black is dark (1.7.1: not enough, brightness 0 too, phone_dim.c), and the window takes the touches of the cheek. Only for the earpiece: not with the loud speaker or headphones.
// Safety: the power key (display off) ends the blanking until the call is over; a sensor thread stuck for 4 s uncovers the screen.
#include <sensorsapi.h>
#include <sensors.h>

#define WM_APP_NEAR (WM_APP + 5)        // wParam: 1 near, 0 far
#define PROX_OPEN_MS 650                // waiting for an event after an opening
#define PROX_GAP_MS 150                 // closed between two openings
#define PROX_STUCK_MS 4000

static const CLSID kSensMgrClsid = { 0x77A1C827, 0xFCD2, 0x4689, { 0x89, 0x15, 0x9D, 0x61, 0x3C, 0xC5, 0xFA, 0x3E } };
static const IID kSensMgrIid = { 0xBD77DB67, 0x45A8, 0x42DC, { 0x8D, 0x00, 0x6D, 0xCF, 0x15, 0xF8, 0x37, 0x7A } };
static const IID kSensEvIid = { 0x5D8DCC91, 0x4641, 0x47E7, { 0xB7, 0xC3, 0xB7, 0x4F, 0x48, 0xA6, 0xC3, 0x91 } };
static const IID kUnkIid = { 0, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID kProxType = { 0x5220DAE9, 0x3179, 0x4430, { 0x9F, 0x90, 0x06, 0x26, 0x6D, 0x2A, 0x34, 0xDE } };      // SENSOR_TYPE_HUMAN_PROXIMITY
static const PROPERTYKEY kPresence = { { 0x2299288A, 0x6D9E, 0x4B0B, { 0xB7, 0xEC, 0x35, 0x28, 0xF8, 0x9E, 0x40, 0xAF } }, 2 };   // SENSOR_DATA_TYPE_HUMAN_PRESENCE
static const GUID kDisplayStateUi = { 0x6FE69556, 0x704A, 0x47A0, { 0x8F, 0x24, 0xC2, 0x8D, 0x93, 0x6F, 0xDA, 0x47 } };  // GUID_CONSOLE_DISPLAY_STATE

static volatile LONG gProxOn, gProxEvent = -1, gProxBeat;       // wanted; last event (1 near, 0 far, -1 none); tick of the last round
static HANDLE gProxWake, gProxSeen;
static HWND gCover;
static int gNear, gCovered, gProxSkip;

static int SameGuid(const GUID* a, const GUID* b) { const unsigned *p = (const unsigned*)a, *q = (const unsigned*)b; return p[0] == q[0] && p[1] == q[1] && p[2] == q[2] && p[3] == q[3]; }

// ---- events of the sensor (a static object: the reference count does not matter) ----
static HRESULT STDMETHODCALLTYPE PxQuery(ISensorEvents* s, REFIID i, void** o)
{
    if (SameGuid(i, &kUnkIid) || SameGuid(i, &kSensEvIid)) { *o = s; return S_OK; }
    *o = NULL; return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE PxRef(ISensorEvents* s) { (void)s; return 2; }
static HRESULT STDMETHODCALLTYPE PxState(ISensorEvents* s, ISensor* n, SensorState st) { (void)s; (void)n; (void)st; return S_OK; }
static HRESULT STDMETHODCALLTYPE PxData(ISensorEvents* s, ISensor* n, ISensorDataReport* r)
{
    PROPVARIANT v;
    (void)s; (void)n;
    if (!r) return S_OK;
    PropVariantInit(&v);
    if (SUCCEEDED(ISensorDataReport_GetSensorValue(r, &kPresence, &v)) && v.vt == VT_BOOL) { InterlockedExchange(&gProxEvent, v.boolVal ? 1 : 0); SetEvent(gProxSeen); }
    PropVariantClear(&v);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE PxEvent(ISensorEvents* s, ISensor* n, REFGUID g, IPortableDeviceValues* v) { (void)s; (void)n; (void)g; (void)v; return S_OK; }
static HRESULT STDMETHODCALLTYPE PxLeave(ISensorEvents* s, REFSENSOR_ID i) { (void)s; (void)i; return S_OK; }
static ISensorEventsVtbl gPxVt = { PxQuery, PxRef, PxRef, PxState, PxData, PxEvent, PxLeave };
static ISensorEvents gPxSink = { &gPxVt };

static ISensor* ProxOpen(HRESULT* hr)
{
    ISensorManager* m = NULL; ISensorCollection* c = NULL; ISensor* s = NULL; ULONG n = 0;
    *hr = CoCreateInstance(&kSensMgrClsid, NULL, CLSCTX_INPROC_SERVER, &kSensMgrIid, (void**)&m);
    if (FAILED(*hr)) return NULL;
    *hr = ISensorManager_GetSensorsByType(m, &kProxType, &c);
    if (SUCCEEDED(*hr) && c) { ISensorCollection_GetCount(c, &n); if (n) *hr = ISensorCollection_GetAt(c, 0, &s); ISensorCollection_Release(c); }
    ISensorManager_Release(m);
    if (s && FAILED(*hr = ISensor_SetEventSink(s, &gPxSink))) { ISensor_Release(s); s = NULL; }
    return s;
}

static DWORD WINAPI ProxThread(void* arg)
{
    PROX p = { 0 }; int failed = 0;
    (void)arg;
    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) return 0;
    for (;;) {
        ISensor* s; HRESULT hr; DWORD start, past; int was = p.Near, seen = 0;
        InterlockedExchange(&gProxBeat, (LONG)GetTickCount());
        if (!gProxOn) { if (p.Near) PostMessageW(gWnd, WM_APP_NEAR, 0, 0); p.Near = p.Miss = 0; failed = 0; WaitForSingleObject(gProxWake, INFINITE); continue; }
        ResetEvent(gProxSeen); InterlockedExchange(&gProxEvent, -1);
        s = ProxOpen(&hr);
        if (!s) {
            if (!failed) { WCHAR w[64]; wsprintfW(w, L"proximity: not opened %08x", (unsigned)hr); BLog(w); failed = 1; }
            if (ProxStep(&p, -1) != was) PostMessageW(gWnd, WM_APP_NEAR, 0, 0);
            WaitForSingleObject(gProxWake, 2000); continue;
        }
        for (start = GetTickCount(); gProxOn && (past = GetTickCount() - start) < PROX_OPEN_MS;) {       // a change while it is open counts at once
            if (WaitForSingleObject(gProxSeen, PROX_OPEN_MS - past) != WAIT_OBJECT_0) break;
            { LONG e = InterlockedExchange(&gProxEvent, -1); if (e < 0) continue; seen = 1; PostMessageW(gWnd, WM_APP_NEAR, (WPARAM)ProxStep(&p, (int)e), 0); }     // told every time: the window may have forgotten it (speaker on and off)
        }
        ISensor_SetEventSink(s, NULL); ISensor_Release(s);
        if (gProxOn && !seen && ProxStep(&p, -1) != was) PostMessageW(gWnd, WM_APP_NEAR, (WPARAM)p.Near, 0);
        if (gProxOn) Sleep(PROX_GAP_MS);
    }
}

#include "phone_dim.c"                                  // 1.7.1

// ---- the black window (thread of the main window) ----
static void CoverSet(void)
{
    int on = gProxOn && gNear && !gProxSkip;
    if (!gCover || on == gCovered) return;
    gCovered = on;
    if (on) { TouchClear(&gT); SetWindowPos(gCover, HWND_TOPMOST, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), SWP_NOACTIVATE | SWP_SHOWWINDOW); }
    else ShowWindow(gCover, SW_HIDE);
    DimSet(on);                                         // 1.7.1
    BLog(on ? L"proximity: near, screen black" : L"proximity: screen back");
}
static void ProxUpdate(void)                            // after every change of the calls, the loud speaker or the headphones
{
    LONG on = ProxWanted(&gCalls, gSpeaker, gHeadset);
    if (!gCalls.Count) gProxSkip = 0;
    if (on != gProxOn) { InterlockedExchange(&gProxBeat, (LONG)GetTickCount()); gNear = 0; InterlockedExchange(&gProxOn, on); SetEvent(gProxWake); }
    CoverSet();
}
static void ProxTick(void)                              // every 0.5 s in a call
{
    if (gCovered && GetTickCount() - (DWORD)gProxBeat > PROX_STUCK_MS) { BLog(L"proximity: sensor stuck"); gProxSkip = 1; CoverSet(); }
}
static void ProxDisplay(const POWERBROADCAST_SETTING* s)        // the power key switched the display off
{
    if (s && SameGuid(&s->PowerSetting, &kDisplayStateUi) && s->DataLength >= 4 && !s->Data[0] && gCovered) { BLog(L"proximity: power key, off for this call"); gProxSkip = 1; CoverSet(); }
    else if (s && SameGuid(&s->PowerSetting, &kDisplayStateUi) && s->DataLength >= 4 && s->Data[0] == 1 && gProxSkip) { InterlockedExchange(&gDimAgain, 1); SetEvent(gDimWake); }     // 1.7.1: on again
}
static LRESULT CALLBACK CoverProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_POINTERDOWN: case WM_POINTERUP: case WM_POINTERUPDATE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_CLOSE: return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATEANDEAT;
    case WM_SETCURSOR: SetCursor(NULL); return TRUE;
    case WM_DISPLAYCHANGE: if (gCovered) SetWindowPos(h, HWND_TOPMOST, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), SWP_NOACTIVATE); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static void ProxStart(HINSTANCE inst)
{
    WNDCLASSEXW wc; HANDLE t;
    memset(&wc, 0, sizeof wc); wc.cbSize = sizeof wc;
    wc.lpfnWndProc = CoverProc; wc.hInstance = inst; wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 0)); wc.lpszClassName = L"m52phone-black";
    RegisterClassExW(&wc);
    // owned by the main window, so it stays above it whatever the main window does
    gCover = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"m52phone-black", L"", WS_POPUP, 0, 0, 1, 1, gWnd, NULL, inst, NULL);
    gProxWake = CreateEventW(NULL, FALSE, FALSE, NULL); gProxSeen = CreateEventW(NULL, FALSE, FALSE, NULL);
    DimStart();                                         // 1.7.1
    RegisterPowerSettingNotification(gWnd, &kDisplayStateUi, DEVICE_NOTIFY_WINDOW_HANDLE);
    t = CreateThread(NULL, 0, ProxThread, NULL, 0, NULL);
    if (t) CloseHandle(t);
}
