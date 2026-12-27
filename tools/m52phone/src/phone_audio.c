// SPDX-License-Identifier: BSD-2-Clause
// m52phone-ui 1.2 (1.2.1: + bridge log): the headset bridge of a call between Windows devices, included by m52phone-ui.c.
// The voice of a modem call lives in the ADSP; m52audio 1.4 (Parameters\VoiceBridge, written by the service) lends two of its
// Windows devices to it, and this thread carries the sound like the bridge of the Linux port (m52xq-usb-call-bridge):
//   mode 1 and 2: "M52 Microphones" (now the other side of the call) -> the default playback device (headphones, headset)
//   mode 2:       the default recording device (microphone of the USB headset) -> "M52 Earpiece" (now into the call)
// The headphones are found by themselves: a default playback device that is not one of the M52 is headphones, a default
// recording device that is not one of the M52 is the microphone of a headset. WASAPI shared mode, 48 kHz 16 bit stereo
// (Windows converts), polled every 5 ms, 40 ms collected before playing, at most 200 ms kept.
// 1.2.1: bridge log %LOCALAPPDATA%\m52phone\bridge.log (UTF-16): devices opened or failed, every 5 s per path the frames
// recorded / of them silent / played, the loudest sample, dropped frames and times the playback ran dry. No sound is kept.
// 1.7.9: automatic gain for the headset microphone (AgcBlock); the volume buttons and keys set the Windows volume of the headphones.
// 1.7.7: the ring tone plays on the loud speaker of the M52 whatever the default device is (26.12 it rang in the earpiece);
// the mute button also silences the microphone of a headset (the driver only mutes its own microphone); while the bridge carries the
// headset microphone, "M52 Earpiece" is at 100 % and not muted (its Windows volume, 30 % on 26.12, also lowers the voice sent into the call).
#define COBJMACROS
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <endpointvolume.h>

#define WM_APP_HEADSET (WM_APP + 4)     // wParam: bit 0 headphones, bit 1 microphone of a headset

static const CLSID kEnumClsid = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
static const IID kEnumIid = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const IID kClientIid = { 0x1CB9AD4C, 0xDBFA, 0x4C32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } };
static const IID kCaptureIid = { 0xC8ADBD64, 0xE71E, 0x48A0, { 0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17 } };
static const IID kRenderIid = { 0xF294ACFC, 0x3146, 0x4483, { 0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2 } };
static const PROPERTYKEY kIfName = { { 0x026E516E, 0xB814, 0x414B, { 0x83, 0xCD, 0x85, 0x6D, 0x6F, 0xEF, 0x48, 0x22 } }, 2 };    // PKEY_DeviceInterface_FriendlyName
static const PROPERTYKEY kName = { { 0xA45C254E, 0xDF1C, 0x4EFD, { 0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0 } }, 14 };     // PKEY_Device_FriendlyName
static const PROPERTYKEY kForm = { { 0x1DA5D803, 0xD492, 0x4EDD, { 0x8C, 0x23, 0xE0, 0xC0, 0xFF, 0xEE, 0x7F, 0x0E } }, 0 };       // PKEY_AudioEndpoint_FormFactor
static const IID kVolIid = { 0x5CDF2C82, 0x841E, 0x4546, { 0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A } };
#define FORM_SPEAKERS 1
#define FORM_HANDSET 6

#define PRIME_FRAMES 1920               // 40 ms
#define TARGET_FRAMES 3840              // 80 ms in the playback buffer
#define MAX_FRAMES 9600                 // 200 ms: more is dropped (clocks of two devices drift)

static volatile LONG gAudioMode, gAudioWatch;           // set by the window: bridge mode to carry; look for headphones (a call)
static HANDLE gAudioWake;
#define WM_APP_HPVOL (WM_APP + 10)      // 1.7.9: wParam: volume of the headphones now, 0..10
static volatile LONG gHpWant = -1;      // 1.7.9: set by the window: volume level 0..10 wanted for the headphones, -1 none

typedef struct { IAudioClient* Ac; IAudioCaptureClient* Cap; IAudioRenderClient* Ren; UINT32 Size; } WSTREAM;
typedef struct { unsigned In, Silent, Out, Peak, Dry, DropSeen; } WSTAT;     // 1.2.1: since the last log line
typedef struct { WSTREAM In, Out; RING Ring; int Primed; WSTAT St; } WPATH;
static WPATH gDown, gUp;
static AGC gAgc; static unsigned gAgcPeak;              // 1.7.9
static HRESULT gOpenHr; static const WCHAR* gOpenStep;    // 1.2.1: why the last StreamOpen failed

// ---- 1.2.1: bridge log ----
static HANDLE gBLog = INVALID_HANDLE_VALUE;
static void BLog(const WCHAR* s)
{
    WCHAR line[640]; SYSTEMTIME t; DWORD n;
    if (gBLog == INVALID_HANDLE_VALUE) {
        WCHAR p[300]; LARGE_INTEGER size; DWORD k = GetEnvironmentVariableW(L"LOCALAPPDATA", p, 260);
        if (!k || k >= 260) return;
        lstrcpyW(p + k, L"\\m52phone"); CreateDirectoryW(p, NULL);
        lstrcpyW(p + lstrlenW(p), L"\\bridge.log");
        gBLog = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (gBLog != INVALID_HANDLE_VALUE && GetFileSizeEx(gBLog, &size) && size.QuadPart > 1024 * 1024) {      // keep it small
            CloseHandle(gBLog); gBLog = CreateFileW(p, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL); size.QuadPart = 0;
        }
        if (gBLog == INVALID_HANDLE_VALUE) return;
        if (GetFileSizeEx(gBLog, &size) && !size.QuadPart) WriteFile(gBLog, "\xFF\xFE", 2, &n, NULL);
        BLog(L"---- m52phone-ui 1.7.9");
    }
    GetLocalTime(&t);
    n = (DWORD)wsprintfW(line, L"%02u.%02u %02u:%02u:%02u.%03u ", t.wDay, t.wMonth, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    lstrcpynW(line + n, s, 600); n = (DWORD)lstrlenW(line); line[n++] = L'\r'; line[n++] = L'\n';
    WriteFile(gBLog, line, n * sizeof(WCHAR), &n, NULL);
}
static void DevName(IMMDevice* d, WCHAR* o, int max)
{
    IPropertyStore* ps = NULL; PROPVARIANT v;
    lstrcpyW(o, L"-");
    if (!d || FAILED(IMMDevice_OpenPropertyStore(d, STGM_READ, &ps))) return;
    PropVariantInit(&v);
    if (SUCCEEDED(IPropertyStore_GetValue(ps, &kName, &v)) && v.vt == VT_LPWSTR) lstrcpynW(o, v.pwszVal, max);
    PropVariantClear(&v);
    IPropertyStore_Release(ps);
}
static void PathStat(const WCHAR* name, WPATH* p)
{
    WCHAR w[200]; unsigned drop = p->Ring.Dropped - p->St.DropSeen;
    wsprintfW(w, L"%s in %u silent %u out %u peak %u dropped %u dry %u ring %u", name, p->St.In, p->St.Silent, p->St.Out, p->St.Peak, drop, p->St.Dry, RingCount(&p->Ring));
    if (p == &gUp) { wsprintfW(w + lstrlenW(w), L" gain x%u noise %u sent peak %u", (unsigned)(gAgc.Gain + 0.5f), (unsigned)gAgc.Noise, gAgcPeak); gAgcPeak = 0; }
    BLog(w);
    memset(&p->St, 0, sizeof p->St); p->St.DropSeen = p->Ring.Dropped;
}

static int HasM52(const WCHAR* s)       // "M52 Speaker", "M52 Microphones", "M52 Earpiece", "Микрофон (M52 Speaker)"
{
    int i;
    if (!s) return 0;
    for (i = 0; s[i]; i++) if (s[i] == L'M' && s[i + 1] == L'5' && s[i + 2] == L'2' && s[i + 3] == L' ') return 1;
    return 0;
}
// 1 if the device belongs to m52audio; *form gets its form factor (or -1)
static int IsM52(IMMDevice* d, int* form)
{
    IPropertyStore* ps = NULL; PROPVARIANT v; int m52 = 0;
    *form = -1;
    if (FAILED(IMMDevice_OpenPropertyStore(d, STGM_READ, &ps))) return 0;
    PropVariantInit(&v);
    if (SUCCEEDED(IPropertyStore_GetValue(ps, &kIfName, &v)) && v.vt == VT_LPWSTR) m52 = HasM52(v.pwszVal);
    PropVariantClear(&v);
    if (!m52 && SUCCEEDED(IPropertyStore_GetValue(ps, &kName, &v)) && v.vt == VT_LPWSTR) m52 = HasM52(v.pwszVal);
    PropVariantClear(&v);
    if (SUCCEEDED(IPropertyStore_GetValue(ps, &kForm, &v)) && v.vt == VT_UI4) *form = (int)v.ulVal;
    PropVariantClear(&v);
    IPropertyStore_Release(ps);
    return m52;
}
static IMMDevice* Default(IMMDeviceEnumerator* e, EDataFlow flow, int* m52)
{
    IMMDevice* d = NULL; int form;
    *m52 = 1;
    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(e, flow, eConsole, &d))) return NULL;
    *m52 = IsM52(d, &form);
    return d;
}
// The default device of a direction if it is not one of the M52 (headphones, headset), else NULL
static IMMDevice* Other(IMMDeviceEnumerator* e, EDataFlow flow)
{
    int m52; IMMDevice* d = Default(e, flow, &m52);
    if (d && m52) { IMMDevice_Release(d); d = NULL; }
    return d;
}
// The M52 device of a direction: recording "M52 Microphones", playback the one with the handset form factor ("M52 Earpiece").
static IMMDevice* FindM52Form(IMMDeviceEnumerator* e, EDataFlow flow, int want)
{
    IMMDeviceCollection* c = NULL; IMMDevice* found = NULL; UINT n = 0, i;
    if (FAILED(IMMDeviceEnumerator_EnumAudioEndpoints(e, flow, DEVICE_STATE_ACTIVE, &c))) return NULL;
    IMMDeviceCollection_GetCount(c, &n);
    for (i = 0; i < n && !found; i++) {
        IMMDevice* d = NULL; int form;
        if (FAILED(IMMDeviceCollection_Item(c, i, &d))) continue;
        if (IsM52(d, &form) && (flow == eCapture || form == want)) found = d; else IMMDevice_Release(d);
    }
    IMMDeviceCollection_Release(c);
    return found;
}
static IMMDevice* FindM52(IMMDeviceEnumerator* e, EDataFlow flow) { return FindM52Form(e, flow, FORM_HANDSET); }

// ---- 1.7.7: Windows volume of "M52 Earpiece" while the headset microphone goes through it into the call ----
static IAudioEndpointVolume* gEarVol; static float gEarOld; static BOOL gEarMuteOld;
static void EarFull(IMMDeviceEnumerator* e)
{
    WCHAR w[96]; HRESULT hr; IMMDevice* d = FindM52(e, eRender);
    if (!d) return;
    hr = IMMDevice_Activate(d, &kVolIid, CLSCTX_ALL, NULL, (void**)&gEarVol);
    IMMDevice_Release(d);
    if (FAILED(hr)) { gEarVol = NULL; wsprintfW(w, L"earpiece volume: no control %08x", (unsigned)hr); BLog(w); return; }
    if (FAILED(IAudioEndpointVolume_GetMasterVolumeLevelScalar(gEarVol, &gEarOld)) || FAILED(IAudioEndpointVolume_GetMute(gEarVol, &gEarMuteOld))) {
        BLog(L"earpiece volume: not readable, left alone"); IAudioEndpointVolume_Release(gEarVol); gEarVol = NULL; return;
    }
    hr = IAudioEndpointVolume_SetMasterVolumeLevelScalar(gEarVol, 1.0f, NULL);
    if (gEarMuteOld) IAudioEndpointVolume_SetMute(gEarVol, FALSE, NULL);
    wsprintfW(w, L"earpiece volume: %d%% mute %d -> 100%% %08x", (int)(gEarOld * 100 + 0.5f), (int)gEarMuteOld, (unsigned)hr); BLog(w);
}
static void EarBack(void)               // the volume from before, unless somebody changed it during the call
{
    float now = 0;
    if (!gEarVol) return;
    if (SUCCEEDED(IAudioEndpointVolume_GetMasterVolumeLevelScalar(gEarVol, &now)) && now > 0.99f) {
        IAudioEndpointVolume_SetMasterVolumeLevelScalar(gEarVol, gEarOld, NULL); BLog(L"earpiece volume: back");
    } else BLog(L"earpiece volume: changed meanwhile, left alone");
    if (gEarMuteOld) IAudioEndpointVolume_SetMute(gEarVol, TRUE, NULL);
    IAudioEndpointVolume_Release(gEarVol); gEarVol = NULL;
}

// Headphones (bit 0) and the microphone of a headset (bit 1) now
static WPARAM Detect(IMMDeviceEnumerator* e)
{
    int m52; WPARAM f = 0; IMMDevice* d;
    if ((d = Default(e, eRender, &m52))) { if (!m52) f |= 1; IMMDevice_Release(d); }
    if ((d = Default(e, eCapture, &m52))) { if (!m52) f |= 2; IMMDevice_Release(d); }
    return f;
}

static void StreamClose(WSTREAM* s)
{
    if (s->Ac) IAudioClient_Stop(s->Ac);
    if (s->Cap) IAudioCaptureClient_Release(s->Cap);
    if (s->Ren) IAudioRenderClient_Release(s->Ren);
    if (s->Ac) IAudioClient_Release(s->Ac);
    memset(s, 0, sizeof *s);
}
static int StreamOpen(WSTREAM* s, IMMDevice* d, int capture)      // releases d
{
    WAVEFORMATEX f = { WAVE_FORMAT_PCM, 2, 48000, 48000 * 4, 4, 16, 0 }; HRESULT hr;
    memset(s, 0, sizeof *s);
    if (!d) return 0;
    hr = IMMDevice_Activate(d, &kClientIid, CLSCTX_ALL, NULL, (void**)&s->Ac);
    IMMDevice_Release(d);
    gOpenStep = L"activate";
    if (FAILED(hr)) { s->Ac = NULL; gOpenHr = hr; return 0; }
    gOpenStep = L"initialize";
    hr = IAudioClient_Initialize(s->Ac, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 2000000, 0, &f, NULL);
    if (SUCCEEDED(hr)) hr = IAudioClient_GetBufferSize(s->Ac, &s->Size);
    if (SUCCEEDED(hr)) { gOpenStep = L"service"; hr = IAudioClient_GetService(s->Ac, capture ? &kCaptureIid : &kRenderIid, capture ? (void**)&s->Cap : (void**)&s->Ren); }
    if (SUCCEEDED(hr)) { gOpenStep = L"start"; hr = IAudioClient_Start(s->Ac); }
    if (FAILED(hr)) { gOpenHr = hr; StreamClose(s); return 0; }
    return 1;
}
static void PathClose(WPATH* p) { if (p == &gUp) EarBack(); StreamClose(&p->In); StreamClose(&p->Out); p->Ring.Get = p->Ring.Put = 0; p->Primed = 0; memset(&p->St, 0, sizeof p->St); p->St.DropSeen = p->Ring.Dropped; }
static int PathOpen(WPATH* p, IMMDevice* from, IMMDevice* to, const WCHAR* name)
{
    WCHAR a[100], b[100], w[400]; int ok, ok2; HRESULT h1;
    DevName(from, a, 100); DevName(to, b, 100);
    gOpenHr = 0; gOpenStep = L"no device";
    ok = StreamOpen(&p->In, from, 1); h1 = gOpenHr;
    if (!ok) { wsprintfW(w, L"%s open: recording [%s] failed at %s %08x", name, a, from ? gOpenStep : L"no device", (unsigned)h1); BLog(w); }
    gOpenHr = 0; gOpenStep = L"no device";
    ok2 = StreamOpen(&p->Out, to, 0);
    if (!ok2) { wsprintfW(w, L"%s open: playback [%s] failed at %s %08x", name, b, to ? gOpenStep : L"no device", (unsigned)gOpenHr); BLog(w); }
    if (ok && ok2) { wsprintfW(w, L"%s open: [%s] -> [%s] buffers %u/%u", name, a, b, p->In.Size, p->Out.Size); BLog(w); return 1; }
    PathClose(p);
    return 0;
}
// One round: everything recorded into the ring, then the playback buffer topped up to TARGET_FRAMES. 0 if a device is gone.
static int PathPump(WPATH* p)
{
    UINT32 next = 0, pad = 0, n; BYTE* data; DWORD flags; int quiet;
    for (;;) {
        if (FAILED(IAudioCaptureClient_GetNextPacketSize(p->In.Cap, &next))) return 0;
        if (!next) break;
        if (FAILED(IAudioCaptureClient_GetBuffer(p->In.Cap, &data, &n, &flags, NULL, NULL))) return 0;
        p->St.In += n;
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) p->St.Silent += n; else { unsigned k = PcmPeak((const short*)data, n); if (k > p->St.Peak) p->St.Peak = k; }
        quiet = (flags & AUDCLNT_BUFFERFLAGS_SILENT) || (p == &gUp && gMuted);     // 1.7.7: the mute button
        if (p == &gUp && !quiet) {                      // 1.7.9
            static short b[AGC_BLOCK * 2]; UINT32 at, k; unsigned m;
            for (at = 0; at < n; at += k) {
                k = n - at < AGC_BLOCK ? n - at : AGC_BLOCK;
                AgcBlock(&gAgc, (const short*)data + 2 * at, b, k); RingPut(&p->Ring, (const unsigned*)b, k);
                if ((m = PcmPeak(b, k)) > gAgcPeak) gAgcPeak = m;
            }
        } else RingPut(&p->Ring, quiet ? NULL : (const unsigned*)data, n);
        IAudioCaptureClient_ReleaseBuffer(p->In.Cap, n);
    }
    if (RingCount(&p->Ring) > MAX_FRAMES) RingKeep(&p->Ring, TARGET_FRAMES);
    if (FAILED(IAudioClient_GetCurrentPadding(p->Out.Ac, &pad))) return 0;
    if (!p->Primed) { if (RingCount(&p->Ring) < PRIME_FRAMES) return 1; p->Primed = 1; }
    if (pad >= TARGET_FRAMES || pad >= p->Out.Size) return 1;
    n = TARGET_FRAMES - pad;
    if (n > p->Out.Size - pad) n = p->Out.Size - pad;
    if (n > RingCount(&p->Ring)) n = RingCount(&p->Ring);
    if (!n) { if (!pad) { p->Primed = 0; p->St.Dry++; } return 1; } // ran dry: collect again
    if (FAILED(IAudioRenderClient_GetBuffer(p->Out.Ren, n, &data))) return 0;
    RingTake(&p->Ring, (unsigned*)data, n);
    IAudioRenderClient_ReleaseBuffer(p->Out.Ren, n, 0);
    p->St.Out += n;
    return 1;
}

// 1.7.9: volume of the headphones the call plays on: level 0..10, -1 only looks; the window is told the level
static void HpVolume(IMMDeviceEnumerator* e, int level)
{
    IAudioEndpointVolume* v = NULL; float f = 0; HRESULT hr; WCHAR w[80]; IMMDevice* d = Other(e, eRender);
    if (!d) return;
    hr = IMMDevice_Activate(d, &kVolIid, CLSCTX_ALL, NULL, (void**)&v);
    IMMDevice_Release(d);
    if (FAILED(hr)) { wsprintfW(w, L"headphones volume: no control %08x", (unsigned)hr); BLog(w); return; }
    if (level >= 0) {
        hr = IAudioEndpointVolume_SetMasterVolumeLevelScalar(v, (float)level / 10, NULL);
        if (level) IAudioEndpointVolume_SetMute(v, FALSE, NULL);
    }
    if (SUCCEEDED(IAudioEndpointVolume_GetMasterVolumeLevelScalar(v, &f))) {
        wsprintfW(w, L"headphones volume: %s%d%% %08x", level >= 0 ? L"set, now " : L"", (int)(f * 100 + 0.5f), (unsigned)hr); BLog(w);
        PostMessageW(gWnd, WM_APP_HPVOL, (WPARAM)(int)(f * 10 + 0.5f), 0);
    }
    IAudioEndpointVolume_Release(v);
}

static DWORD WINAPI AudioThread(void* arg)
{
    IMMDeviceEnumerator* e = NULL; LONG running = 0; DWORD lastLook = 0, failedAt = 0; LONG failedMode = 0; WPARAM seen = (WPARAM)-1; DWORD lastStat = 0;
    (void)arg;
    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)) || FAILED(CoCreateInstance(&kEnumClsid, NULL, CLSCTX_ALL, &kEnumIid, (void**)&e))) return 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    for (;;) {
        LONG mode = gAudioMode, watch = gAudioWatch;
        if (watch && GetTickCount() - lastLook >= 1000) {          // headphones plugged in or out during a call
            WPARAM f = Detect(e); lastLook = GetTickCount();
            if (f != seen) { WCHAR w[64]; wsprintfW(w, L"headset: headphones %u microphone %u", (unsigned)(f & 1), (unsigned)(f >> 1 & 1)); BLog(w); seen = f; PostMessageW(gWnd, WM_APP_HEADSET, f, 0); }
        }
        if (!watch) seen = (WPARAM)-1;
        if (mode != running) {
            if (running) { PathStat(L"down", &gDown); if (running == 2) PathStat(L"up", &gUp); }
            if (running) { WCHAR w[48]; wsprintfW(w, L"mode %d -> %d", (int)running, (int)mode); BLog(w); }
            PathClose(&gDown); PathClose(&gUp); running = 0;
            if (mode && (mode != failedMode || GetTickCount() - failedAt > 3000)) {
                { WCHAR w[48]; wsprintfW(w, L"open mode %d", (int)mode); BLog(w); }
                int ok = PathOpen(&gDown, FindM52(e, eCapture), Other(e, eRender), L"down");
                if (ok && mode == 2 && (ok = PathOpen(&gUp, Other(e, eCapture), FindM52(e, eRender), L"up")) != 0) { EarFull(e); AgcReset(&gAgc); gAgcPeak = 0; }
                if (ok) { HpVolume(e, -1); running = mode; failedMode = 0; lastStat = GetTickCount(); } else { PathClose(&gDown); PathClose(&gUp); failedMode = mode; failedAt = GetTickCount(); }
            }
        }
        if (running && (!PathPump(&gDown) || (running == 2 && !PathPump(&gUp)))) {      // a device went away: open again later
            BLog(L"a device went away, closed");
            PathClose(&gDown); PathClose(&gUp); failedMode = running; failedAt = GetTickCount(); running = 0; lastLook = 0;
        }
        { LONG want = InterlockedExchange(&gHpWant, -1); if (want >= 0 && running) HpVolume(e, (int)want); }      // 1.7.9
        if (running && GetTickCount() - lastStat >= 5000) { lastStat = GetTickCount(); PathStat(L"down", &gDown); if (running == 2) PathStat(L"up", &gUp); }
        WaitForSingleObject(gAudioWake, running ? 5 : mode || watch ? 500 : INFINITE);
    }
}

// ---- 1.7.7: ring tone on the loud speaker ----
static volatile LONG gRingWant; static HANDLE gRingWake, gRingIdle;
// Plays the ring tone (16 kHz mono, Windows converts) until gRingWant is 0. 0 if the speaker cannot be opened or went away.
static int RingPlay(IMMDeviceEnumerator* e, HRESULT* why)
{
    WAVEFORMATEX f = { WAVE_FORMAT_PCM, 1, RATE, RATE * 2, 2, 16, 0 }; IAudioClient* ac = NULL; IAudioRenderClient* rc = NULL;
    const short* tone = (const short*)(gRingWav + 44); UINT32 size = 0, pad, n, i, pos = 0; BYTE* b; HRESULT hr;
    IMMDevice* d = FindM52Form(e, eRender, FORM_SPEAKERS);
    *why = E_NOTIMPL;                   // no such device
    if (!d) return 0;
    hr = IMMDevice_Activate(d, &kClientIid, CLSCTX_ALL, NULL, (void**)&ac);
    IMMDevice_Release(d);
    if (FAILED(hr)) { *why = hr; return 0; }
    hr = IAudioClient_Initialize(ac, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 2000000, 0, &f, NULL);
    if (SUCCEEDED(hr)) hr = IAudioClient_GetBufferSize(ac, &size);
    if (SUCCEEDED(hr)) hr = IAudioClient_GetService(ac, &kRenderIid, (void**)&rc);
    if (SUCCEEDED(hr)) hr = IAudioClient_Start(ac);
    if (SUCCEEDED(hr)) BLog(L"ring tone: loud speaker");
    while (SUCCEEDED(hr) && gRingWant) {
        if (FAILED(hr = IAudioClient_GetCurrentPadding(ac, &pad))) break;
        if ((n = size - pad) != 0) {
            if (FAILED(hr = IAudioRenderClient_GetBuffer(rc, n, &b))) break;
            for (i = 0; i < n; i++) { ((short*)b)[i] = tone[pos]; if (++pos == RING_SAMPLES) pos = 0; }
            hr = IAudioRenderClient_ReleaseBuffer(rc, n, 0);
        }
        WaitForSingleObject(gRingWake, 50);
    }
    IAudioClient_Stop(ac);
    if (rc) IAudioRenderClient_Release(rc);
    IAudioClient_Release(ac);
    *why = hr;
    return SUCCEEDED(hr);
}
static DWORD WINAPI RingThread(void* arg)
{
    IMMDeviceEnumerator* e = NULL; HRESULT hr; WCHAR w[80];
    (void)arg;
    hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) hr = CoCreateInstance(&kEnumClsid, NULL, CLSCTX_ALL, &kEnumIid, (void**)&e);
    for (;;) {
        WaitForSingleObject(gRingWake, INFINITE);
        if (gRingWant && (!e || !RingPlay(e, &hr)) && gRingWant) {          // never a silent call: the default device as before 1.7.7
            wsprintfW(w, L"ring tone: loud speaker failed %08x, default device", (unsigned)hr); BLog(w);
            PlaySoundW((LPCWSTR)gRingWav, NULL, SND_MEMORY | SND_ASYNC | SND_LOOP | SND_NODEFAULT);
            while (gRingWant) WaitForSingleObject(gRingWake, 1000);
            PlaySoundW(NULL, NULL, 0);
        }
        if (!gRingWant) SetEvent(gRingIdle);
    }
}
static void RingOn(void) { if (!gRinging) { gRinging = 1; ResetEvent(gRingIdle); gRingWant = 1; SetEvent(gRingWake); } }
static void RingOff(void)               // back only when the speaker is free (at most 0.5 s): the voice of the call comes next
{
    if (gRinging) { gRinging = 0; gRingWant = 0; SetEvent(gRingWake); WaitForSingleObject(gRingIdle, 500); }
}
