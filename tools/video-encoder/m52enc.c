// M52 encoder test: synthetic NV12 frames -> Media Foundation sink writer (hardware transforms, D3D11), no camera.
// usage: m52enc h264|hevc W H fps frames kbps out.mp4 log.txt [B-frames, Main profile, as the Camera app] [any: software encoder]      exit: 0 ok, 1 error, 9 stuck, 7 device removed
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
  for (;;) { Sleep(1000); if (Beat == last) { if (++same >= 25) { P(L"STUCK 25 s in: %s", Phase); ExitProcess(9); } } else { same = 0; last = Beat; } }
}
static void Step(const WCHAR *p) { Phase = p; InterlockedIncrement(&Beat); }
#define CK(x, n) do { Step(n); hr = (x); if (FAILED(hr)) { P(L"FAIL %s hr=%08X", n, hr); return 1; } } while (0)
static void Names(IMFAttributes *a, const WCHAR *t) {
  WCHAR n[256] = L"?", u[256] = L"-"; UINT32 l;
  IMFAttributes_GetString(a, &FriendlyName, n, 255, &l); IMFAttributes_GetString(a, &HwUrl, u, 255, &l);
  P(L"%s: %s | hardware: %s", t, n, u);
}
static UINT Num(const WCHAR *s) { UINT v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }
static int Run(int ac, WCHAR **av) {
  HRESULT hr; UINT w, h, fps, frames, kbps, i, x, y; BOOL hevc; GUID sub; UINT32 cnt = 0; IMFActivate **act = NULL;
  MFT_REGISTER_TYPE_INFO oi; ID3D11Device *dev; ID3D11DeviceContext *ctx; ID3D10Multithread *mt; IMFDXGIDeviceManager *mgr; UINT tok;
  IMFAttributes *at, *ep = NULL; UINT bf = 0; IMFSinkWriter *sw; IMFSinkWriterEx *ex; IMFMediaType *o, *in; DWORD si; D3D11_TEXTURE2D_DESC td; ID3D11Texture2D *tex[12]; BYTE *pix;
  D3D_FEATURE_LEVEL fl; ULONGLONG t; LARGE_INTEGER sz; HANDLE f;
  if (ac < 9) { P(L"bad arguments"); return 2; }
  if (ac > 9) bf = Num(av[9]);
  hevc = av[1][1] == 'e'; w = Num(av[2]); h = Num(av[3]); fps = Num(av[4]); frames = Num(av[5]); kbps = Num(av[6]);
  if (!w || !h || !fps || !frames || !kbps || (w | h) & 1) { P(L"bad numbers"); return 2; }
  sub = hevc ? MFVideoFormat_HEVC : MFVideoFormat_H264;
  P(L"== %s %ux%u %u fps, %u frames, %u kbps", hevc ? L"HEVC" : L"H.264", w, h, fps, frames, kbps);
  CK(CoInitializeEx(NULL, COINIT_MULTITHREADED), L"CoInitializeEx"); CK(MFStartup(MF_VERSION, MFSTARTUP_FULL), L"MFStartup");
  oi.guidMajorType = MFMediaType_Video; oi.guidSubtype = sub;
  CK(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, NULL, &oi, &act, &cnt), L"MFTEnumEx");
  P(L"hardware encoders: %u", cnt); for (i = 0; i < cnt; i++) Names((IMFAttributes *)act[i], L"  listed");
  CK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_VIDEO_SUPPORT | D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx), L"D3D11CreateDevice");
  CK(ID3D11Device_QueryInterface(dev, &IidMt, (void **)&mt), L"multithread"); ID3D10Multithread_SetMultithreadProtected(mt, TRUE);
  CK(MFCreateDXGIDeviceManager(&tok, &mgr), L"device manager"); CK(IMFDXGIDeviceManager_ResetDevice(mgr, (IUnknown *)dev, tok), L"ResetDevice");
  CK(MFCreateAttributes(&at, 4), L"attributes");
  IMFAttributes_SetUINT32(at, &MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, ac > 10 ? 0 : 1); IMFAttributes_SetUnknown(at, &MF_SINK_WRITER_D3D_MANAGER, (IUnknown *)mgr);
  CK(MFCreateSinkWriterFromURL(av[7], NULL, at, &sw), L"sink writer");
  CK(MFCreateMediaType(&o), L"type"); IMFMediaType_SetGUID(o, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(o, &MF_MT_SUBTYPE, &sub);
  IMFMediaType_SetUINT32(o, &MF_MT_AVG_BITRATE, kbps * 1000); IMFMediaType_SetUINT32(o, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
  IMFMediaType_SetUINT64(o, &MF_MT_FRAME_SIZE, ((UINT64)w << 32) | h); IMFMediaType_SetUINT64(o, &MF_MT_FRAME_RATE, ((UINT64)fps << 32) | 1);
  IMFMediaType_SetUINT64(o, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1);
  if (bf && !hevc) IMFMediaType_SetUINT32(o, &MF_MT_MPEG2_PROFILE, 77);
  CK(IMFSinkWriter_AddStream(sw, o, &si), L"AddStream");
  CK(MFCreateMediaType(&in), L"type"); IMFMediaType_SetGUID(in, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(in, &MF_MT_SUBTYPE, &MFVideoFormat_NV12);
  IMFMediaType_SetUINT32(in, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
  IMFMediaType_SetUINT64(in, &MF_MT_FRAME_SIZE, ((UINT64)w << 32) | h); IMFMediaType_SetUINT64(in, &MF_MT_FRAME_RATE, ((UINT64)fps << 32) | 1);
  IMFMediaType_SetUINT64(in, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1);
  if (bf) { CK(MFCreateAttributes(&ep, 1), L"attributes"); IMFAttributes_SetUINT32(ep, &BPics, bf); P(L"B-frames: %u", bf); }
  CK(IMFSinkWriter_SetInputMediaType(sw, si, in, ep), L"SetInputMediaType");
  if (SUCCEEDED(IMFSinkWriter_QueryInterface(sw, &IidSinkEx, (void **)&ex))) for (i = 0; i < 4; i++) {
    GUID cat; IMFTransform *tr; IMFAttributes *ta; if (FAILED(IMFSinkWriterEx_GetTransformForStream(ex, si, i, &cat, &tr))) break;
    if (SUCCEEDED(IMFTransform_GetAttributes(tr, &ta)) && ta) Names(ta, IsEqualGUID(&cat, &MFT_CATEGORY_VIDEO_ENCODER) ? L"USED encoder" : L"used helper"); else P(L"used transform without attributes (software)");
  }
  if (bf) { ICodecAPI *ca; VARIANT v; HRESULT s1, s2, s3; memset(&v, 0, sizeof v);
    hr = IMFSinkWriter_GetServiceForStream(sw, si, &NoGuid, &IidCodec, (void **)&ca); P(L"ICodecAPI hr=%08X", hr);
    if (SUCCEEDED(hr)) { s1 = ICodecAPI_IsSupported(ca, &BPics); s2 = ICodecAPI_IsModifiable(ca, &BPics); v.vt = VT_UI4; v.ulVal = bf; s3 = ICodecAPI_SetValue(ca, &BPics, &v);
      P(L"B-frames supported=%08X modifiable=%08X set=%08X", s1, s2, s3); memset(&v, 0, sizeof v); s1 = ICodecAPI_GetValue(ca, &BPics, &v); P(L"B-frames now hr=%08X value=%u", s1, v.ulVal); } }
  pix = VirtualAlloc(NULL, (SIZE_T)w * h * 3 / 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!pix) { P(L"no memory"); return 1; }
  memset(&td, 0, sizeof td); td.Width = w; td.Height = h; td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_NV12; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
  for (i = 0; i < 12; i++) {
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) pix[(SIZE_T)y * w + x] = (BYTE)(((x + i * 16) >> 3 ^ y >> 3) * 8 + 16 & 0xDF) | 16;
    for (y = 0; y < h / 2; y++) for (x = 0; x < w; x += 2) { BYTE *q = pix + (SIZE_T)(h + y) * w + x; q[0] = (BYTE)(64 + (x * 128) / w); q[1] = (BYTE)(64 + (y * 256) / h); }
    CK(ID3D11Device_CreateTexture2D(dev, &td, NULL, &tex[i]), L"CreateTexture2D");
    ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)tex[i], 0, NULL, pix, w, 0);
  }
  CK(IMFSinkWriter_BeginWriting(sw), L"BeginWriting"); P(L"writing"); t = GetTickCount64();
  for (i = 0; i < frames; i++) {
    IMFMediaBuffer *b; IMF2DBuffer *b2; IMFSample *s; DWORD len = w * h * 3 / 2;
    CK(MFCreateDXGISurfaceBuffer(&IidTex, (IUnknown *)tex[i % 12], 0, FALSE, &b), L"surface buffer");
    if (SUCCEEDED(IMFMediaBuffer_QueryInterface(b, &Iid2d, (void **)&b2))) { IMF2DBuffer_GetContiguousLength(b2, &len); IMF2DBuffer_Release(b2); }
    IMFMediaBuffer_SetCurrentLength(b, len);
    CK(MFCreateSample(&s), L"sample"); IMFSample_AddBuffer(s, b); IMFSample_SetSampleTime(s, (LONGLONG)i * 10000000 / fps); IMFSample_SetSampleDuration(s, 10000000 / fps);
    CK(IMFSinkWriter_WriteSample(sw, si, s), L"WriteSample"); IMFSample_Release(s); IMFMediaBuffer_Release(b);
    hr = ID3D11Device_GetDeviceRemovedReason(dev); if (hr != S_OK) { P(L"DEVICE REMOVED at frame %u hr=%08X", i, hr); return 7; }
    if (i % 30 == 29) P(L"frame %u", i + 1);
  }
  CK(IMFSinkWriter_Finalize(sw), L"Finalize"); t = GetTickCount64() - t;
  hr = ID3D11Device_GetDeviceRemovedReason(dev); if (hr != S_OK) { P(L"DEVICE REMOVED after Finalize hr=%08X", hr); return 7; }
  IMFSinkWriter_Release(sw); if (!t) t = 1;
  f = CreateFileW(av[7], GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); sz.QuadPart = 0; if (f != INVALID_HANDLE_VALUE) GetFileSizeEx(f, &sz);
  P(L"OK %u frames in %u ms = %u fps, file %u bytes", frames, (UINT)t, (UINT)(frames * 1000ULL / t), sz.LowPart); return 0;
}
void mainCRTStartup(void) {
  int ac, r; WCHAR **av = CommandLineToArgvW(GetCommandLineW(), &ac); T0 = GetTickCount64(); Out = GetStdHandle(STD_OUTPUT_HANDLE); Log = INVALID_HANDLE_VALUE;
  if (ac >= 9) { Log = CreateFileW(av[8], FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL); }
  CreateThread(NULL, 0, Dog, NULL, 0, NULL); r = Run(ac, av); P(L"exit %d", r); ExitProcess(r);
}
