// M52 encoder test with B-frames: synthetic NV12 D3D11 textures -> hardware H.264 encoder MFT driven directly (no sink writer, no camera, no output file).
// usage: m52encd W H fps frames kbps B-frames(9 leave alone) profile(77 Main, 100 High) log.txt [rate mode: 0 CBR, 1 peak VBR, 2 VBR, 3 quality, 9 leave alone] [GOP, 0 leave alone] [encoder DLL loaded directly, - for the installed one] [level, e.g. 51] [1: colour attributes as the Camera app]    exit: 0 ok, 1 error, 7 device removed, 9 stuck
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <d3d10.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mftransform.h>
#include <mferror.h>
#include <codecapi.h>
#include <strmif.h>
#pragma function(memset, memcpy, memcmp)
void *memset(void *d, int c, size_t n) { volatile BYTE *p = d; while (n--) *p++ = (BYTE)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { BYTE *p = d; const BYTE *q = s; while (n--) *p++ = *q++; return d; }
int memcmp(const void *a, const void *b, size_t n) { const volatile BYTE *p = a, *q = b; while (n--) { if (*p != *q) return *p - *q; p++; q++; } return 0; }
int _fltused = 0;
static const GUID IidSinkEx = {0x588d72ab,0x5bc1,0x496a,{0x87,0x14,0xb7,0x06,0x17,0x14,0x1b,0x25}};
static const GUID IidMt = {0x9b7e4e00,0x342c,0x4106,{0xa1,0x9f,0x4f,0x27,0x04,0xf6,0x89,0xf0}};
static const GUID Iid2d = {0x7dc9d5f9,0x9ed9,0x44ec,{0x9b,0xbf,0x06,0x00,0xbb,0x58,0x9f,0xbb}};
static const GUID IidTex = {0x6f15aaf2,0xd208,0x4e89,{0x9a,0xb4,0x48,0x95,0x35,0xd3,0x4f,0x9c}};
static const GUID FriendlyName = {0x314ffbae,0x5b41,0x4c95,{0x9c,0x19,0x4e,0x7d,0x58,0x6f,0xac,0xe3}};
static const GUID BPics = {0x8d390aac,0xdc5c,0x4200,{0xb5,0x7f,0x81,0x4d,0x04,0xba,0xba,0xb2}};
static const GUID IidCodec = {0x901db4c7,0x31ce,0x41a2,{0x85,0xdc,0x8f,0xa0,0xbf,0x41,0xb8,0xda}};
static const GUID NoGuid;
static const GUID HwUrl = {0x2fb866ac,0xb078,0x4942,{0xab,0x6c,0x00,0x3d,0x05,0xcd,0xa6,0x74}};
static const GUID Scen = {0xb28a6e64,0x3ff9,0x446a,{0x8a,0x4b,0x0d,0x7a,0x53,0x41,0x32,0x36}};
static HANDLE Log, Out; static volatile LONG Beat; static const WCHAR *volatile Phase = L"start";
static ULONGLONG T0;
static void P(const WCHAR *f, ...) {
  static WCHAR b[1025], c[1100]; static char u[3400]; DWORD n, w; va_list a; va_start(a, f); wvsprintfW(b, f, a); va_end(a);
  wsprintfW(c, L"%5u ms  ", (UINT)(GetTickCount64() - T0)); lstrcatW(c, b); lstrcatW(c, L"\r\n");
  n = WideCharToMultiByte(CP_UTF8, 0, c, -1, u, sizeof u, NULL, NULL); if (n) n--;
  if (Log != INVALID_HANDLE_VALUE) { WriteFile(Log, u, n, &w, NULL); FlushFileBuffers(Log); }
  WriteFile(Out, u, n, &w, NULL);
}
static DWORD WINAPI Dog(void *x) {
  LONG last = -1; int same = 0; (void)x;
  for (;;) { Sleep(1000); if (Beat == last) { if (++same >= 12) { P(L"STUCK 12 s in: %s", Phase); ExitProcess(9); } } else { same = 0; last = Beat; } }
}
static void Step(const WCHAR *p) { Phase = p; InterlockedIncrement(&Beat); }
#define CK(x, n) do { Step(n); hr = (x); if (FAILED(hr)) { P(L"FAIL %s hr=%08X", n, hr); return 1; } } while (0)
static void Names(IMFAttributes *a, const WCHAR *t) {
  WCHAR n[256] = L"?", u[256] = L"-"; UINT32 l;
  IMFAttributes_GetString(a, &FriendlyName, n, 255, &l); IMFAttributes_GetString(a, &HwUrl, u, 255, &l);
  P(L"%s: %s | hardware: %s", t, n, u);
}
static UINT Num(const WCHAR *s) { UINT v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }
static const GUID IidTr = {0xbf94c121,0x5b05,0x4e6f,{0x80,0x00,0xba,0x59,0x89,0x61,0x41,0x4d}};
static const GUID IidEv = {0x2cd0bd52,0xbcd5,0x4b89,{0xb6,0x2c,0xea,0xdc,0x0c,0x03,0x1e,0x7d}};
static const GUID CMode = {0x1c0608e9,0x370c,0x4710,{0x8a,0x58,0xcb,0x61,0x81,0xc4,0x24,0x23}};
static const GUID CMax = {0x9651eae4,0x39b9,0x4ebf,{0x85,0xef,0xd7,0xf4,0x44,0xec,0x74,0x65}};
static const GUID CMean = {0xf7222374,0x2144,0x4815,{0xb5,0x50,0xa3,0x7f,0x8e,0x12,0xee,0x52}};
static const GUID CGop = {0x95f31b26,0x95a4,0x41aa,{0x93,0x03,0x24,0x6a,0x7f,0xc6,0xee,0xf1}};
static void Set(ICodecAPI *c, const GUID *g, UINT v, const WCHAR *n) { VARIANT a, b; HRESULT s, r; memset(&a, 0, sizeof a); memset(&b, 0, sizeof b); a.vt = VT_UI4; a.ulVal = v;
  s = ICodecAPI_SetValue(c, g, &a); r = ICodecAPI_GetValue(c, g, &b); P(L"  %s = %u: set %08X, get %08X value %u", n, v, s, r, b.ulVal); }
static UINT Ue(const BYTE *p, UINT *bit) { UINT z = 0, v = 1; while (z < 31 && !(p[*bit >> 3] >> (7 - (*bit & 7)) & 1)) { z++; ++*bit; } ++*bit; while (z--) { v = v << 1 | (p[*bit >> 3] >> (7 - (*bit & 7)) & 1); ++*bit; } return v - 1; }
static char Pic(const BYTE *p, DWORD n) { DWORD i; for (i = 0; i + 16 < n; i++) if (!p[i] && !p[i+1] && p[i+2] == 1) { UINT t = p[i+3] & 31, b = 0, k; if (t != 1 && t != 5) continue; Ue(p + i + 4, &b); k = Ue(p + i + 4, &b) % 5; return k == 0 ? 'P' : k == 1 ? 'B' : k == 2 ? 'I' : '?'; } return '-'; }
static int Run(int ac, WCHAR **av) {
  HRESULT hr; UINT w, h, fps, frames, kbps, bf, prof, i, x, y, fed = 0, got = 0, nI = 0, nP = 0, nB = 0, k = 0; UINT32 cnt = 0; IMFActivate **act = NULL; MFT_REGISTER_TYPE_INFO oi; ID3D11Device *dev; ID3D11DeviceContext *ctx; ID3D10Multithread *mt; IMFDXGIDeviceManager *mgr; UINT tok;
  IMFTransform *tr; IMFAttributes *ta; IMFMediaEventGenerator *eg; ICodecAPI *ca; IMFMediaType *o, *in; D3D11_TEXTURE2D_DESC td; ID3D11Texture2D *tex[12]; BYTE *pix; D3D_FEATURE_LEVEL fl; ULONGLONG t, bytes = 0; WCHAR pat[41]; BOOL drain = FALSE;
  UINT mode = 9, gop = 0; if (ac < 9) { P(L"bad arguments"); return 2; } if (ac > 9) mode = Num(av[9]); if (ac > 10) gop = Num(av[10]);
  w = Num(av[1]); h = Num(av[2]); fps = Num(av[3]); frames = Num(av[4]); kbps = Num(av[5]); bf = Num(av[6]); prof = Num(av[7]);
  if (!w || !h || !fps || !frames || !kbps || !prof || (w | h) & 1) { P(L"bad numbers"); return 2; }
  P(L"== direct H.264 %ux%u %u fps, %u frames, %u kbps, B-frames %u, profile %u", w, h, fps, frames, kbps, bf, prof);
  CK(CoInitializeEx(NULL, COINIT_MULTITHREADED), L"CoInitializeEx"); CK(MFStartup(MF_VERSION, MFSTARTUP_FULL), L"MFStartup");
  CK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_VIDEO_SUPPORT | D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx), L"D3D11CreateDevice");
  CK(ID3D11Device_QueryInterface(dev, &IidMt, (void **)&mt), L"multithread"); ID3D10Multithread_SetMultithreadProtected(mt, TRUE);
  CK(MFCreateDXGIDeviceManager(&tok, &mgr), L"device manager"); CK(IMFDXGIDeviceManager_ResetDevice(mgr, (IUnknown *)dev, tok), L"ResetDevice");
  oi.guidMajorType = MFMediaType_Video; oi.guidSubtype = MFVideoFormat_H264;
  CK(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, NULL, &oi, &act, &cnt), L"MFTEnumEx"); if (!cnt) { P(L"no hardware encoder"); return 1; }
  if (ac > 11 && av[11][0] != 45) { HMODULE m; typedef HRESULT (WINAPI *GCO)(REFCLSID, REFIID, void **); GCO g; IClassFactory *cf; static const GUID C264 = {0x7790ee16,0x08e3,0x426d,{0xaa,0xda,0xf9,0x67,0x74,0x30,0x8e,0xa1}}, ICf = {1,0,0,{0xc0,0,0,0,0,0,0,0x46}};
    m = LoadLibraryW(av[11]); if (!m) { P(L"LoadLibrary error %u", GetLastError()); return 1; } g = (GCO)GetProcAddress(m, "DllGetClassObject"); if (!g) { P(L"no DllGetClassObject"); return 1; }
    CK(g(&C264, &ICf, (void **)&cf), L"class object"); CK(IClassFactory_CreateInstance(cf, NULL, &IidTr, (void **)&tr), L"CreateInstance"); P(L"encoder from %s", av[11]); }
  else { Names((IMFAttributes *)act[0], L"encoder"); CK(IMFActivate_ActivateObject(act[0], &IidTr, (void **)&tr), L"ActivateObject"); }
  CK(IMFTransform_GetAttributes(tr, &ta), L"GetAttributes");
  CK(IMFAttributes_SetUINT32(ta, &MF_TRANSFORM_ASYNC_UNLOCK, 1), L"unlock"); CK(IMFTransform_ProcessMessage(tr, MFT_MESSAGE_SET_D3D_MANAGER, (ULONG_PTR)mgr), L"D3D manager");
  CK(IMFTransform_QueryInterface(tr, &IidEv, (void **)&eg), L"event generator"); CK(IMFTransform_QueryInterface(tr, &IidCodec, (void **)&ca), L"ICodecAPI");
  if (ac > 14 && Num(av[14]) < 9) Set(ca, &Scen, Num(av[14]), L"scenario"); P(L"B-frames supported %08X", ICodecAPI_IsSupported(ca, &BPics)); P(L"before the output type:");
  if (mode < 9) Set(ca, &CMode, mode, L"rate mode"); if (mode < 3) Set(ca, &CMean, kbps * 1000, L"mean bitrate"); if (mode == 1) Set(ca, &CMax, kbps * 1000, L"max bitrate"); if (gop) Set(ca, &CGop, gop, L"GOP"); if (bf < 9) Set(ca, &BPics, bf, L"B-frames");
  CK(MFCreateMediaType(&o), L"type"); IMFMediaType_SetGUID(o, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(o, &MF_MT_SUBTYPE, &MFVideoFormat_H264);
  IMFMediaType_SetUINT32(o, &MF_MT_AVG_BITRATE, kbps * 1000); IMFMediaType_SetUINT32(o, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); IMFMediaType_SetUINT32(o, &MF_MT_MPEG2_PROFILE, prof);
  IMFMediaType_SetUINT64(o, &MF_MT_FRAME_SIZE, ((UINT64)w << 32) | h); IMFMediaType_SetUINT64(o, &MF_MT_FRAME_RATE, ((UINT64)fps << 32) | 1); IMFMediaType_SetUINT64(o, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1);
  if (ac > 12 && Num(av[12])) { IMFMediaType_SetUINT32(o, &MF_MT_MPEG2_LEVEL, Num(av[12])); P(L"level %u", Num(av[12])); }
  if (ac > 13 && Num(av[13])) { IMFMediaType_SetUINT32(o, &MF_MT_YUV_MATRIX, 2); IMFMediaType_SetUINT32(o, &MF_MT_TRANSFER_FUNCTION, 5); IMFMediaType_SetUINT32(o, &MF_MT_VIDEO_PRIMARIES, 5); IMFMediaType_SetUINT32(o, &MF_MT_VIDEO_NOMINAL_RANGE, 1); IMFMediaType_SetUINT32(o, &MF_MT_ALL_SAMPLES_INDEPENDENT, 0); P(L"colour attributes set"); }
  CK(IMFTransform_SetOutputType(tr, 0, o, 0), L"SetOutputType"); P(L"after the output type:"); if (bf < 9) Set(ca, &BPics, bf, L"B-frames");
  CK(MFCreateMediaType(&in), L"type"); IMFMediaType_SetGUID(in, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(in, &MF_MT_SUBTYPE, &MFVideoFormat_NV12); IMFMediaType_SetUINT32(in, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
  IMFMediaType_SetUINT64(in, &MF_MT_FRAME_SIZE, ((UINT64)w << 32) | h); IMFMediaType_SetUINT64(in, &MF_MT_FRAME_RATE, ((UINT64)fps << 32) | 1); IMFMediaType_SetUINT64(in, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1);
  CK(IMFTransform_SetInputType(tr, 0, in, 0), L"SetInputType"); P(L"after the input type:"); if (bf < 9) Set(ca, &BPics, bf, L"B-frames");
  pix = VirtualAlloc(NULL, (SIZE_T)w * h * 3 / 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!pix) { P(L"no memory"); return 1; }
  memset(&td, 0, sizeof td); td.Width = w; td.Height = h; td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_NV12; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
  for (i = 0; i < 12; i++) {
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) pix[(SIZE_T)y * w + x] = (BYTE)(((x + i * 16) >> 3 ^ y >> 3) * 8 + 16 & 0xDF) | 16;
    for (y = 0; y < h / 2; y++) for (x = 0; x < w; x += 2) { BYTE *q = pix + (SIZE_T)(h + y) * w + x; q[0] = (BYTE)(64 + (x * 128) / w); q[1] = (BYTE)(64 + (y * 256) / h); }
    CK(ID3D11Device_CreateTexture2D(dev, &td, NULL, &tex[i]), L"CreateTexture2D");
    ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)tex[i], 0, NULL, pix, w, 0);
  }
  CK(IMFTransform_ProcessMessage(tr, MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0), L"begin streaming"); CK(IMFTransform_ProcessMessage(tr, MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0), L"start of stream");
  { VARIANT v; memset(&v, 0, sizeof v); ICodecAPI_GetValue(ca, &CMode, &v); y = v.ulVal; memset(&v, 0, sizeof v); ICodecAPI_GetValue(ca, &CGop, &v); x = v.ulVal; memset(&v, 0, sizeof v); ICodecAPI_GetValue(ca, &BPics, &v); P(L"at start: rate mode %u, GOP %u, B-frames %u", y, x, v.ulVal); }
  P(L"encoding"); t = GetTickCount64();
  for (;;) {
    IMFMediaEvent *e; MediaEventType et; HRESULT st = S_OK;
    CK(IMFMediaEventGenerator_GetEvent(eg, 0, &e), L"wait for the encoder"); IMFMediaEvent_GetType(e, &et); IMFMediaEvent_GetStatus(e, &st); IMFMediaEvent_Release(e);
    hr = ID3D11Device_GetDeviceRemovedReason(dev); if (hr != S_OK) { P(L"DEVICE REMOVED fed %u got %u hr=%08X", fed, got, hr); return 7; }
    if (et == MEError) { P(L"ENCODER ERROR event status=%08X fed %u got %u", st, fed, got); return 1; }
    if (et == METransformNeedInput) {
      IMFMediaBuffer *b; IMF2DBuffer *b2; IMFSample *s; DWORD len = w * h * 3 / 2;
      if (fed == frames) { if (!drain) { drain = TRUE; CK(IMFTransform_ProcessMessage(tr, MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0), L"end of stream"); CK(IMFTransform_ProcessMessage(tr, MFT_MESSAGE_COMMAND_DRAIN, 0), L"drain"); } continue; }
      CK(MFCreateDXGISurfaceBuffer(&IidTex, (IUnknown *)tex[fed % 12], 0, FALSE, &b), L"surface buffer"); if (SUCCEEDED(IMFMediaBuffer_QueryInterface(b, &Iid2d, (void **)&b2))) { IMF2DBuffer_GetContiguousLength(b2, &len); IMF2DBuffer_Release(b2); } IMFMediaBuffer_SetCurrentLength(b, len);
      CK(MFCreateSample(&s), L"sample"); IMFSample_AddBuffer(s, b); IMFSample_SetSampleTime(s, (LONGLONG)fed * 10000000 / fps); IMFSample_SetSampleDuration(s, 10000000 / fps);
      CK(IMFTransform_ProcessInput(tr, 0, s, 0), L"ProcessInput"); IMFSample_Release(s); IMFMediaBuffer_Release(b); fed++;
    } else if (et == METransformHaveOutput) {
      MFT_OUTPUT_DATA_BUFFER ob; DWORD fl2 = 0; IMFMediaBuffer *b; BYTE *q; DWORD n; memset(&ob, 0, sizeof ob); Step(L"ProcessOutput"); hr = IMFTransform_ProcessOutput(tr, 0, 1, &ob, &fl2);
      if (hr == MF_E_TRANSFORM_STREAM_CHANGE) { IMFMediaType *n2; P(L"stream change"); CK(IMFTransform_GetOutputAvailableType(tr, 0, 0, &n2), L"new type"); CK(IMFTransform_SetOutputType(tr, 0, n2, 0), L"set new type"); continue; }
      if (FAILED(hr)) { P(L"FAIL ProcessOutput hr=%08X fed %u got %u", hr, fed, got); return 1; } if (!ob.pSample) { P(L"no sample"); return 1; }
      if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(ob.pSample, &b))) { if (SUCCEEDED(IMFMediaBuffer_Lock(b, &q, NULL, &n))) { char c = Pic(q, n); bytes += n; if (c == 'I') nI++; if (c == 'P') nP++; if (c == 'B') nB++; if (k < 40) pat[k++] = c; IMFMediaBuffer_Unlock(b); } IMFMediaBuffer_Release(b); }
      IMFSample_Release(ob.pSample); if (ob.pEvents) IMFCollection_Release(ob.pEvents); got++; if (got % 30 == 0) P(L"frame %u (fed %u)", got, fed);
    } else if (et == METransformDrainComplete) break;
  }
  t = GetTickCount64() - t; if (!t) t = 1; pat[k] = 0; P(L"pictures (coded order): %s", pat); P(L"I %u, P %u, B %u", nI, nP, nB);
  IMFTransform_ProcessMessage(tr, MFT_MESSAGE_NOTIFY_END_STREAMING, 0); Step(L"shutdown"); if (ac <= 11 || av[11][0] == 45) IMFActivate_ShutdownObject(act[0]);
  hr = ID3D11Device_GetDeviceRemovedReason(dev); if (hr != S_OK) { P(L"DEVICE REMOVED at the end hr=%08X", hr); return 7; }
  P(L"OK fed %u got %u in %u ms = %u fps, %u kB", fed, got, (UINT)t, (UINT)(got * 1000ULL / t), (UINT)(bytes >> 10)); return got == frames ? 0 : 1;
}
void mainCRTStartup(void) {
  int ac, r; WCHAR **av = CommandLineToArgvW(GetCommandLineW(), &ac); T0 = GetTickCount64(); Out = GetStdHandle(STD_OUTPUT_HANDLE); Log = INVALID_HANDLE_VALUE;
  if (ac >= 9) { Log = CreateFileW(av[8], FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL); }
  CreateThread(NULL, 0, Dog, NULL, 0, NULL); r = Run(ac, av); P(L"exit %d", r); ExitProcess(r);
}
