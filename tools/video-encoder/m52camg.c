// M52 camera 4K test: main camera -> source reader (D3D11 textures), optionally -> hardware H.264 sink writer. Based on m52enc.c.
// usage: m52cam read|enc W H seconds v|pv kbps out.mp4 log.txt   (v: video stream only, pv: with the 1080p preview stream, as the Camera app)
// exit: 0 ok, 1 error, 7 device removed, 9 stuck. Saves no picture except out.mp4 in "enc" mode.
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
static const GUID IidDx = {0xe7174cfa,0x1c9e,0x48b1,{0x88,0x66,0x62,0x62,0x26,0xbf,0xc2,0x58}};
static const GUID HwUrl = {0x2fb866ac,0xb078,0x4942,{0xab,0x6c,0x00,0x3d,0x05,0xcd,0xa6,0x74}};
static const GUID IidTr = {0xbf94c121,0x5b05,0x4e6f,{0x80,0x00,0xba,0x59,0x89,0x61,0x41,0x4d}};
static const GUID IidEv = {0x2cd0bd52,0xbcd5,0x4b89,{0xb6,0x2c,0xea,0xdc,0x0c,0x03,0x1e,0x7d}};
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
  for (;;) { Sleep(1000); if (Beat == last) { if (++same >= 15) { P(L"STUCK 15 s in: %s", Phase); ExitProcess(9); } } else { same = 0; last = Beat; } }
}
static void Step(const WCHAR *p) { Phase = p; InterlockedIncrement(&Beat); }
#define CK(x, n) do { Step(n); hr = (x); if (FAILED(hr)) { P(L"FAIL %s hr=%08X", n, hr); return 1; } } while (0)
static void Names(IMFAttributes *a, const WCHAR *t) {
  WCHAR n[256] = L"?", u[256] = L"-"; UINT32 l;
  IMFAttributes_GetString(a, &FriendlyName, n, 255, &l); IMFAttributes_GetString(a, &HwUrl, u, 255, &l);
  P(L"%s: %s | hardware: %s", t, n, u);
}
// direct mode: camera frames -> encoder MFT without the sink writer. 3: the camera texture itself, 4: a copy in our own texture
static IMFTransform *Enc; static IMFMediaEventGenerator *Eg; static UINT Cred, Fed, Got, Drop; static ULONGLONG Bytes;
static int Open(IMFDXGIDeviceManager *mgr, UINT w, UINT h, UINT kbps, IMFMediaType *in) {
  HRESULT hr; IMFActivate **act = NULL; UINT32 cnt = 0; MFT_REGISTER_TYPE_INFO oi; IMFAttributes *ta; IMFMediaType *o; oi.guidMajorType = MFMediaType_Video; oi.guidSubtype = MFVideoFormat_H264;
  CK(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, NULL, &oi, &act, &cnt), L"MFTEnumEx"); if (!cnt) { P(L"no hardware encoder"); return 1; }
  Names((IMFAttributes *)act[0], L"direct encoder"); CK(IMFActivate_ActivateObject(act[0], &IidTr, (void **)&Enc), L"ActivateObject"); CK(IMFTransform_GetAttributes(Enc, &ta), L"GetAttributes");
  CK(IMFAttributes_SetUINT32(ta, &MF_TRANSFORM_ASYNC_UNLOCK, 1), L"unlock"); CK(IMFTransform_ProcessMessage(Enc, MFT_MESSAGE_SET_D3D_MANAGER, (ULONG_PTR)mgr), L"D3D manager"); CK(IMFTransform_QueryInterface(Enc, &IidEv, (void **)&Eg), L"event generator");
  CK(MFCreateMediaType(&o), L"type"); IMFMediaType_SetGUID(o, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(o, &MF_MT_SUBTYPE, &MFVideoFormat_H264); IMFMediaType_SetUINT32(o, &MF_MT_AVG_BITRATE, kbps * 1000);
  IMFMediaType_SetUINT32(o, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); IMFMediaType_SetUINT32(o, &MF_MT_MPEG2_PROFILE, 77); IMFMediaType_SetUINT64(o, &MF_MT_FRAME_SIZE, ((UINT64)w << 32) | h);
  IMFMediaType_SetUINT64(o, &MF_MT_FRAME_RATE, ((UINT64)30 << 32) | 1); IMFMediaType_SetUINT64(o, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1);
  CK(IMFTransform_SetOutputType(Enc, 0, o, 0), L"SetOutputType"); hr = IMFTransform_SetInputType(Enc, 0, in, 0); if (FAILED(hr)) { P(L"camera type refused %08X, using a plain NV12 type", hr);
  CK(MFCreateMediaType(&in), L"type"); IMFMediaType_SetGUID(in, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(in, &MF_MT_SUBTYPE, &MFVideoFormat_NV12); IMFMediaType_SetUINT32(in, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
  IMFMediaType_SetUINT64(in, &MF_MT_FRAME_SIZE, ((UINT64)w << 32) | h); IMFMediaType_SetUINT64(in, &MF_MT_FRAME_RATE, ((UINT64)30 << 32) | 1); IMFMediaType_SetUINT64(in, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1);
  CK(IMFTransform_SetInputType(Enc, 0, in, 0), L"SetInputType"); }
  CK(IMFTransform_ProcessMessage(Enc, MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0), L"begin streaming"); CK(IMFTransform_ProcessMessage(Enc, MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0), L"start of stream"); return 0;
}
static int Pump(void) {
  for (;;) { HRESULT hr; IMFMediaEvent *e; MediaEventType et; HRESULT st = S_OK; hr = IMFMediaEventGenerator_GetEvent(Eg, MF_EVENT_FLAG_NO_WAIT, &e); if (hr == MF_E_NO_EVENTS_AVAILABLE) return 0; if (FAILED(hr)) { P(L"FAIL GetEvent hr=%08X fed %u got %u", hr, Fed, Got); return 1; }
    IMFMediaEvent_GetType(e, &et); IMFMediaEvent_GetStatus(e, &st); IMFMediaEvent_Release(e);
    if (et == MEError) { P(L"ENCODER ERROR event status=%08X fed %u got %u", st, Fed, Got); return 1; }
    if (et == METransformNeedInput) Cred++;
    if (et == METransformHaveOutput) { MFT_OUTPUT_DATA_BUFFER ob; DWORD f = 0, l = 0; memset(&ob, 0, sizeof ob); hr = IMFTransform_ProcessOutput(Enc, 0, 1, &ob, &f);
      if (hr == MF_E_TRANSFORM_STREAM_CHANGE) { IMFMediaType *n2; CK(IMFTransform_GetOutputAvailableType(Enc, 0, 0, &n2), L"new type"); CK(IMFTransform_SetOutputType(Enc, 0, n2, 0), L"set new type"); continue; }
      if (FAILED(hr)) { P(L"FAIL ProcessOutput hr=%08X fed %u got %u", hr, Fed, Got); return 1; }
      if (ob.pSample) { IMFSample_GetTotalLength(ob.pSample, &l); Bytes += l; IMFSample_Release(ob.pSample); } if (ob.pEvents) IMFCollection_Release(ob.pEvents); if (!Got++) P(L"first encoded frame, %u bytes, fed %u", l, Fed); } }
}
static int Feed(ID3D11Device *dev, ID3D11DeviceContext *ctx, IMFSample *s, LONGLONG ts, BOOL copy) {
  static ID3D11Texture2D *tex[12]; HRESULT hr; IMFSample *q = s; if (Pump()) return 1; if (!Cred) { Drop++; return 0; }
  if (copy) { IMFMediaBuffer *b, *nb; IMFDXGIBuffer *db; IMF2DBuffer *b2; ID3D11Texture2D *tx; UINT sub = 0, k = Fed % 12; DWORD len = 0; D3D11_TEXTURE2D_DESC d;
    CK(IMFSample_GetBufferByIndex(s, 0, &b), L"buffer"); CK(IMFMediaBuffer_QueryInterface(b, &IidDx, (void **)&db), L"DXGI buffer"); CK(IMFDXGIBuffer_GetResource(db, &IidTex, (void **)&tx), L"texture"); IMFDXGIBuffer_GetSubresourceIndex(db, &sub);
    if (!tex[k]) { ID3D11Texture2D_GetDesc(tx, &d); d.MipLevels = d.ArraySize = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; d.MiscFlags = 0; d.CPUAccessFlags = 0; CK(ID3D11Device_CreateTexture2D(dev, &d, NULL, &tex[k]), L"CreateTexture2D"); }
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)tex[k], 0, 0, 0, 0, (ID3D11Resource *)tx, sub, NULL); ID3D11Texture2D_Release(tx); IMFDXGIBuffer_Release(db); IMFMediaBuffer_Release(b);
    CK(MFCreateDXGISurfaceBuffer(&IidTex, (IUnknown *)tex[k], 0, FALSE, &nb), L"surface buffer"); if (SUCCEEDED(IMFMediaBuffer_QueryInterface(nb, &Iid2d, (void **)&b2))) { IMF2DBuffer_GetContiguousLength(b2, &len); IMF2DBuffer_Release(b2); } IMFMediaBuffer_SetCurrentLength(nb, len); if (!Fed) P(L"  copy length %u bytes", len);
    CK(MFCreateSample(&q), L"sample"); IMFSample_AddBuffer(q, nb); IMFMediaBuffer_Release(nb); IMFSample_SetSampleDuration(q, 333333); }
  IMFSample_SetSampleTime(q, ts); CK(IMFTransform_ProcessInput(Enc, 0, q, 0), L"ProcessInput"); if (q != s) IMFSample_Release(q); Cred--; Fed++; return Pump();
}
static UINT Num(const WCHAR *s) { UINT v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }
static const WCHAR *Link = L"\\\\?\\DISPLAY#QCOM_AVStream_7280#3&eda6426&0&UID32768#{e5323777-f976-4f5b-9b55-b94699c46e44}\\{5584F823-3830-4CFD-947F-78DE17A8B14C}";
static int Run(int ac, WCHAR **av) {
  HRESULT hr; UINT w, h, secs, kbps, i, j, n = 0, np = 0; BOOL enc, pv, dir; ID3D11Device *dev; ID3D11DeviceContext *ctx; ID3D10Multithread *mt; IMFDXGIDeviceManager *mgr; UINT tok; D3D_FEATURE_LEVEL fl;
  IMFAttributes *at, *ra; IMFMediaSource *src; IMFSourceReader *rd; IMFMediaType *ty, *vt = NULL, *pt = NULL, *o; UINT vs = 99, ps = 99; IMFSinkWriter *sw = NULL; DWORD si = 0; ULONGLONG t, lastT = 0, maxGap = 0; LONGLONG first = -1, lastTs = 0;
  if (ac < 9) { P(L"bad arguments"); return 2; }
  enc = av[1][0] == 'e'; w = Num(av[2]); h = Num(av[3]); secs = Num(av[4]); pv = av[5][0] == 'p'; kbps = Num(av[6]);
  P(L"== camera %s %ux%u, %u s, %s, %u kbps", enc ? L"+ encoder" : L"only", w, h, secs, pv ? L"preview + video" : L"video only", kbps);
  CK(CoInitializeEx(NULL, COINIT_MULTITHREADED), L"CoInitializeEx"); CK(MFStartup(MF_VERSION, MFSTARTUP_FULL), L"MFStartup");
  CK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_VIDEO_SUPPORT | D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx), L"D3D11CreateDevice");
  CK(ID3D11Device_QueryInterface(dev, &IidMt, (void **)&mt), L"multithread"); ID3D10Multithread_SetMultithreadProtected(mt, TRUE);
  CK(MFCreateDXGIDeviceManager(&tok, &mgr), L"device manager"); CK(IMFDXGIDeviceManager_ResetDevice(mgr, (IUnknown *)dev, tok), L"ResetDevice");
  CK(MFCreateAttributes(&at, 4), L"attributes"); IMFAttributes_SetGUID(at, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
  IMFAttributes_SetString(at, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, Link);
  CK(MFCreateDeviceSource(at, &src), L"device source");
  CK(MFCreateAttributes(&ra, 4), L"attributes"); IMFAttributes_SetUnknown(ra, &MF_SOURCE_READER_D3D_MANAGER, (IUnknown *)mgr); IMFAttributes_SetUINT32(ra, &MF_READWRITE_DISABLE_CONVERTERS, 1);
  CK(MFCreateSourceReaderFromMediaSource(src, ra, &rd), L"source reader");
  for (i = 0; i < 6; i++) for (j = 0; ; j++) { UINT64 z = 0, r = 0; GUID g; UINT f; hr = IMFSourceReader_GetNativeMediaType(rd, i, j, &ty); if (FAILED(hr)) break;
    IMFMediaType_GetUINT64(ty, &MF_MT_FRAME_SIZE, &z); IMFMediaType_GetUINT64(ty, &MF_MT_FRAME_RATE, &r); IMFMediaType_GetGUID(ty, &MF_MT_SUBTYPE, &g); f = (UINT)r ? (UINT)((r >> 32) / (UINT)r) : 0;
    if (i == 2 && f >= 29 && (UINT)(z >> 32) >= 1920) P(L"  stream %u type %u: %ux%u %u fps %c%c%c%c", i, j, (UINT)(z >> 32), (UINT)z, f, g.Data1 & 255, g.Data1 >> 8 & 255, g.Data1 >> 16 & 255, g.Data1 >> 24);
    if (g.Data1 == MFVideoFormat_NV12.Data1 && f >= 29 && f <= 30) {
      if (i == 0 && !pt && z == (((UINT64)1920 << 32) | 1080)) { ps = 0; pt = ty; continue; }
      if (i == 2 && !vt && z == (((UINT64)w << 32) | h)) { vs = i; vt = ty; continue; } }
    IMFMediaType_Release(ty); }
  if (!vt) { P(L"no such video type"); return 1; } if (pv && !pt) { P(L"no preview type"); return 1; }
  CK(IMFSourceReader_SetStreamSelection(rd, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE), L"deselect"); CK(IMFSourceReader_SetStreamSelection(rd, vs, TRUE), L"select video"); CK(IMFSourceReader_SetCurrentMediaType(rd, vs, NULL, vt), L"set video type");
  if (pv) { CK(IMFSourceReader_SetStreamSelection(rd, ps, TRUE), L"select preview"); CK(IMFSourceReader_SetCurrentMediaType(rd, ps, NULL, pt), L"set preview type"); }
  P(L"video stream %u, preview %s", vs, pv ? L"on" : L"off");
  dir = enc && ac > 9 && (av[9][0] == 51 || av[9][0] == 52); if (dir) { P(L"direct encoder, %s", av[9][0] == 52 ? L"frames COPIED to our texture" : L"camera texture as is"); if (Open(mgr, w, h, kbps, vt)) return 1; }
  if (enc && !dir) { IMFSinkWriterEx *ex; CK(MFCreateAttributes(&at, 4), L"attributes"); IMFAttributes_SetUINT32(at, &MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, 1); IMFAttributes_SetUnknown(at, &MF_SINK_WRITER_D3D_MANAGER, (IUnknown *)mgr); IMFAttributes_SetUINT32(at, &MF_SINK_WRITER_DISABLE_THROTTLING, 0);
    if (ac > 9 && av[9][0] == 49) { CK(IMFAttributes_SetUINT32(at, &MF_READWRITE_DISABLE_CONVERTERS, 1), L"no converters"); P(L"sink writer converters OFF: camera frames go straight to the encoder"); }
    CK(MFCreateSinkWriterFromURL(av[7], NULL, at, &sw), L"sink writer"); CK(MFCreateMediaType(&o), L"type"); IMFMediaType_SetGUID(o, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(o, &MF_MT_SUBTYPE, &MFVideoFormat_H264);
    IMFMediaType_SetUINT32(o, &MF_MT_AVG_BITRATE, kbps * 1000); IMFMediaType_SetUINT32(o, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); IMFMediaType_SetUINT32(o, &MF_MT_MPEG2_PROFILE, 77);
    IMFMediaType_SetUINT64(o, &MF_MT_FRAME_SIZE, ((UINT64)w << 32) | h); IMFMediaType_SetUINT64(o, &MF_MT_FRAME_RATE, ((UINT64)30 << 32) | 1); IMFMediaType_SetUINT64(o, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1);
    CK(IMFSinkWriter_AddStream(sw, o, &si), L"AddStream"); CK(IMFSinkWriter_SetInputMediaType(sw, si, vt, NULL), L"SetInputMediaType");
    if (SUCCEEDED(IMFSinkWriter_QueryInterface(sw, &IidSinkEx, (void **)&ex))) for (i = 0; i < 4; i++) { GUID cat; IMFTransform *tr; IMFAttributes *ta; if (FAILED(IMFSinkWriterEx_GetTransformForStream(ex, si, i, &cat, &tr))) break;
      if (SUCCEEDED(IMFTransform_GetAttributes(tr, &ta)) && ta) Names(ta, IsEqualGUID(&cat, &MFT_CATEGORY_VIDEO_ENCODER) ? L"USED encoder" : L"used helper"); }
    CK(IMFSinkWriter_BeginWriting(sw), L"BeginWriting"); }
  P(L"reading"); t = GetTickCount64();
  while (GetTickCount64() - t < secs * 1000ULL) { DWORD ix, f; LONGLONG ts; IMFSample *s; ULONGLONG now;
    CK(IMFSourceReader_ReadSample(rd, (DWORD)MF_SOURCE_READER_ANY_STREAM, 0, &ix, &f, &ts, &s), L"ReadSample");
    if (f) P(L"stream %u flags %x", ix, f); if (f & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM)) return 1; if (!s) continue;
    if (ix == vs) { now = GetTickCount64(); if (n && now - lastT > maxGap) maxGap = now - lastT; lastT = now;
      if (!n) { IMFMediaBuffer *b; IMFDXGIBuffer *db; ID3D11Texture2D *tx; D3D11_TEXTURE2D_DESC d; first = ts; P(L"first video frame after %u ms", (UINT)(now - t)); { DWORD tl = 0; IMFSample_GetTotalLength(s, &tl); P(L"  frame length %u bytes", tl); }
        if (SUCCEEDED(IMFSample_GetBufferByIndex(s, 0, &b))) { if (SUCCEEDED(IMFMediaBuffer_QueryInterface(b, &IidDx, (void **)&db))) { if (SUCCEEDED(IMFDXGIBuffer_GetResource(db, &IidTex, (void **)&tx))) { ID3D11Texture2D_GetDesc(tx, &d); P(L"  D3D texture %ux%u array %u fmt %u bind %x misc %x", d.Width, d.Height, d.ArraySize, d.Format, d.BindFlags, d.MiscFlags); ID3D11Texture2D_Release(tx); } IMFDXGIBuffer_Release(db); } else { DWORD l = 0; IMFMediaBuffer_GetCurrentLength(b, &l); P(L"  system memory buffer, %u bytes", l); } IMFMediaBuffer_Release(b); } }
      n++; lastTs = ts; if (dir && Feed(dev, ctx, s, ts - first, av[9][0] == 52)) { hr = ID3D11Device_GetDeviceRemovedReason(dev); P(L"device reason %08X", hr); return hr == S_OK ? 1 : 7; } if (sw) { IMFSample_SetSampleTime(s, ts - first); CK(IMFSinkWriter_WriteSample(sw, si, s), L"WriteSample"); }
      if (n % 30 == 0) P(L"video frame %u (preview %u), fed %u encoded %u dropped %u", n, np, Fed, Got, Drop); } else np++;
    IMFSample_Release(s); hr = ID3D11Device_GetDeviceRemovedReason(dev); if (hr != S_OK) { P(L"DEVICE REMOVED at frame %u hr=%08X", n, hr); return 7; } }
  P(L"RESULT video %u, preview %u frames, longest gap %u ms, camera time %u ms", n, np, (UINT)maxGap, (UINT)((lastTs - first) / 10000));
  if (dir) { Sleep(300); if (Pump()) return 1; P(L"DIRECT fed %u encoded %u dropped %u, %u kB", Fed, Got, Drop, (UINT)(Bytes >> 10)); if (!Got) return 1; }
  if (sw) { CK(IMFSinkWriter_Finalize(sw), L"Finalize"); P(L"file closed"); IMFSinkWriter_Release(sw); }
  Step(L"close camera"); IMFSourceReader_Release(rd); IMFMediaSource_Shutdown(src); IMFMediaSource_Release(src);
  hr = ID3D11Device_GetDeviceRemovedReason(dev); if (hr != S_OK) { P(L"DEVICE REMOVED at the end hr=%08X", hr); return 7; }
  return n ? 0 : 1;
}
void mainCRTStartup(void) {
  int ac, r; WCHAR **av = CommandLineToArgvW(GetCommandLineW(), &ac); T0 = GetTickCount64(); Out = GetStdHandle(STD_OUTPUT_HANDLE); Log = INVALID_HANDLE_VALUE;
  if (ac >= 9) { Log = CreateFileW(av[8], FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL); }
  CreateThread(NULL, 0, Dog, NULL, 0, NULL); r = Run(ac, av); P(L"exit %d", r); ExitProcess(r);
}
