// M52 4K recording through MFCaptureEngine (the same Windows mechanism the Camera app uses), pieces switched on one by one.
// usage: m52cape W H seconds kbps flags out.mp4 log.txt x    flags: v video only, p preview to RGB32 with rotation, a microphone, l level 51 and colours as the Camera app
// exit: 0 ok, 1 error, 7 device removed, 8 capture engine error, 9 stuck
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
#include <mfcaptureengine.h>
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
static UINT Num(const WCHAR *s) { UINT v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }
static const WCHAR *Link = L"\\\\?\\DISPLAY#QCOM_AVStream_7280#3&eda6426&0&UID32768#{e5323777-f976-4f5b-9b55-b94699c46e44}\\{5584F823-3830-4CFD-947F-78DE17A8B14C}";
static const GUID IidTr = {0xbf94c121,0x5b05,0x4e6f,{0x80,0x00,0xba,0x59,0x89,0x61,0x41,0x4d}};
static const GUID IidUnk = {0,0,0,{0xc0,0,0,0,0,0,0,0x46}}, IidCb = {0xaeda51c0,0x9025,0x4983,{0x90,0x12,0xde,0x59,0x7b,0x88,0xb0,0x89}}, IidScb = {0x52150b82,0xab39,0x4467,{0x98,0x0f,0xe4,0x8b,0xf0,0x82,0x2e,0xcd}};
static const GUID IidFac = {0x8f02d140,0x56fc,0x4302,{0xa7,0x05,0x3a,0x97,0xc7,0x8b,0xe7,0x79}}, IidEng = {0xa6bba433,0x176b,0x48b2,{0xb3,0x75,0x53,0xaa,0x03,0x47,0x32,0x07}};
static const GUID IidRec = {0x3323b55a,0xf92a,0x4fe2,{0x8e,0xdc,0xe9,0xbf,0xc0,0x63,0x4d,0x77}}, IidPrv = {0x77346cfd,0x5b49,0x4d73,{0xac,0xe0,0x5b,0x52,0xa8,0x59,0xf2,0xe0}};
static const struct { const WCHAR *n; GUID g; } Props[] = {
{L"AVEncCommonFormatConstraint",{0x57cbb9b8,0x116f,0x4951,{0xb4,0x0c,0xc2,0xa0,0x35,0xed,0x8f,0x17}}},
{L"AVEncCommonRateControlMode",{0x1c0608e9,0x370c,0x4710,{0x8a,0x58,0xcb,0x61,0x81,0xc4,0x24,0x23}}},
{L"AVEncCommonLowLatency",{0x9d3ecd55,0x89e8,0x490a,{0x97,0x0a,0x0c,0x95,0x48,0xd5,0xa5,0x6e}}},
{L"AVEncCommonRealTime",{0x143a0ff6,0xa131,0x43da,{0xb8,0x1e,0x98,0xfb,0xb8,0xec,0x37,0x8e}}},
{L"AVEncCommonQuality",{0xfcbf57a3,0x7ea5,0x4b0c,{0x96,0x44,0x69,0xb4,0x0c,0x39,0xc3,0x91}}},
{L"AVEncCommonQualityVsSpeed",{0x98332df8,0x03cd,0x476b,{0x89,0xfa,0x3f,0x9e,0x44,0x2d,0xec,0x9f}}},
{L"AVEncCommonTranscodeEncodingProfile",{0x6947787C,0xF508,0x4EA9,{0xB1,0xE9,0xA1,0xFE,0x3A,0x49,0xFB,0xC9}}},
{L"AVEncCommonMeanBitRate",{0xf7222374,0x2144,0x4815,{0xb5,0x50,0xa3,0x7f,0x8e,0x12,0xee,0x52}}},
{L"AVEncCommonMeanBitRateInterval",{0xbfaa2f0c,0xcb82,0x4bc0,{0x84,0x74,0xf0,0x6a,0x8a,0x0d,0x02,0x58}}},
{L"AVEncCommonMaxBitRate",{0x9651eae4,0x39b9,0x4ebf,{0x85,0xef,0xd7,0xf4,0x44,0xec,0x74,0x65}}},
{L"AVEncCommonMinBitRate",{0x101405b2,0x2083,0x4034,{0xa8,0x06,0xef,0xbe,0xdd,0xd7,0xc9,0xff}}},
{L"AVEncCommonBufferSize",{0x0db96574,0xb6a4,0x4c8b,{0x81,0x06,0x37,0x73,0xde,0x03,0x10,0xcd}}},
{L"AVEncCommonBufferInLevel",{0xd9c5c8db,0xfc74,0x4064,{0x94,0xe9,0xcd,0x19,0xf9,0x47,0xed,0x45}}},
{L"AVEncCommonBufferOutLevel",{0xccae7f49,0xd0bc,0x4e3d,{0xa5,0x7e,0xfb,0x57,0x40,0x14,0x00,0x69}}},
{L"AVEncVideoOutputFrameRate",{0xea85e7c3,0x9567,0x4d99,{0x87,0xc4,0x02,0xc1,0xc2,0x78,0xca,0x7c}}},
{L"AVEncVideoOutputFrameRateConversion",{0x8c068bf4,0x369a,0x4ba3,{0x82,0xfd,0xb2,0x51,0x8f,0xb3,0x39,0x6e}}},
{L"AVLowLatencyMode",{0x9c27891a,0xed7a,0x40e1,{0x88,0xe8,0xb2,0x27,0x27,0xa0,0x24,0xee}}},
{L"AVEncVideoInputChromaResolution",{0xbb0cec33,0x16f1,0x47b0,{0x8a,0x88,0x37,0x81,0x5b,0xee,0x17,0x39}}},
{L"AVEncVideoInputChromaSubsampling",{0xa8e73a39,0x4435,0x4ec3,{0xa6,0xea,0x98,0x30,0x0f,0x4b,0x36,0xf7}}},
{L"AVEncH264CABACEnable",{0xee6cad62,0xd305,0x4248,{0xa5,0xe,0xe1,0xb2,0x55,0xf7,0xca,0xf8}}},
{L"AVEncVideoContentType",{0x66117aca,0xeb77,0x459d,{0x93,0xc,0xa4,0x8d,0x9d,0x6,0x83,0xfc}}},
{L"AVEncVideoEncodeQP",{0x2cb5696b,0x23fb,0x4ce1,{0xa0,0xf9,0xef,0x5b,0x90,0xfd,0x55,0xca}}},
{L"AVEncVideoMinQP",{0xee22c6a,0xa37c,0x4568,{0xb5,0xf1,0x9d,0x4c,0x2b,0x3a,0xb8,0x86}}},
{L"AVEncVideoForceKeyFrame",{0x398c1b98,0x8353,0x475a,{0x9e,0xf2,0x8f,0x26,0x5d,0x26,0x3,0x45}}},
{L"AVEncH264SPSID",{0x50f38f51,0x2b79,0x40e3,{0xb3,0x9c,0x7e,0x9f,0xa0,0x77,0x5,0x1}}},
{L"AVEncH264PPSID",{0xbfe29ec2,0x56c,0x4d68,{0xa3,0x8d,0xae,0x59,0x44,0xc8,0x58,0x2e}}},
{L"AVEncAdaptiveMode",{0x4419b185,0xda1f,0x4f53,{0xbc,0x76,0x9,0x7d,0xc,0x1e,0xfb,0x1e}}},
{L"AVScenarioInfo",{0xb28a6e64,0x3ff9,0x446a,{0x8a,0x4b,0x0d,0x7a,0x53,0x41,0x32,0x36}}},
{L"AVEncMPVGOPSizeMin",{0x7155cf20,0xd440,0x4852,{0xad,0x0f,0x9c,0x4a,0xbf,0xe3,0x7a,0x6a}}},
{L"AVEncMPVGOPSizeMax",{0xfe7de4c4,0x1936,0x4fe2,{0xbd,0xf7,0x1f,0x18,0xca,0x1d,0x00,0x1f}}},
{L"AVEncVideoGradualIntraRefresh",{0x8f347dee,0xcb0d,0x49ba,{0xb4,0x62,0xdb,0x69,0x27,0xee,0x21,0x01}}},
{L"AVEncVideoNumGOPsPerIDR",{0x83bc5bdb,0x5b89,0x4521,{0x8f,0x66,0x33,0x15,0x1c,0x37,0x31,0x76}}},
{L"AVEncCommonAllowFrameDrops",{0xd8477dcb,0x9598,0x48e3,{0x8d,0x0c,0x75,0x2b,0xf2,0x06,0x09,0x3e}}},
{L"AVEncVideoSelectLayer",{0xeb1084f5,0x6aaa,0x4914,{0xbb,0x2f,0x61,0x47,0x22,0x7f,0x12,0xe7}}},
{L"AVEncVideoTemporalLayerCount",{0x19caebff,0xb74d,0x4cfd,{0x8c,0x27,0xc2,0xf9,0xd9,0x7d,0x5f,0x52}}},
{L"AVEncVideoUsage",{0x1f636849,0x5dc1,0x49f1,{0xb1,0xd8,0xce,0x3c,0xf6,0x2e,0xa3,0x85}}},
{L"AVEncVideoSupportedControls",{0xd3f40fdd,0x77b9,0x473d,{0x81,0x96,0x06,0x12,0x59,0xe6,0x9c,0xff}}},
{L"AVEncVideoEncodeFrameTypeQP",{0xaa70b610,0xe03f,0x450c,{0xad,0x07,0x07,0x31,0x4e,0x63,0x9c,0xe7}}},
{L"AVEncSliceControlMode",{0xe9e782ef,0x5f18,0x44c9,{0xa9,0x0b,0xe9,0xc3,0xc2,0xc1,0x7b,0x0b}}},
{L"AVEncSliceControlSize",{0x92f51df3,0x07a5,0x4172,{0xae,0xfe,0xc6,0x9c,0xa3,0xb6,0x0e,0x35}}},
{L"AVEncVideoMaxNumRefFrame",{0x964829ed,0x94f9,0x43b4,{0xb7,0x4d,0xef,0x40,0x94,0x4b,0x69,0xa0}}},
{L"AVEncVideoMeanAbsoluteDifference",{0xe5c0c10f,0x81a4,0x422d,{0x8c,0x3f,0xb4,0x74,0xa4,0x58,0x13,0x36}}},
{L"AVEncVideoMaxQP",{0x3daf6f66,0xa6a7,0x45e0,{0xa8,0xe5,0xf2,0x74,0x3f,0x46,0xa3,0xa2}}},
{L"AVEncVideoLTRBufferControl",{0xa4a0e93d,0x4cbc,0x444c,{0x89,0xf4,0x82,0x6d,0x31,0x0e,0x92,0xa7}}},
{L"AVEncVideoROIEnabled",{0xd74f7f18,0x44dd,0x4b85,{0xab,0xa3,0x5,0xd9,0xf4,0x2a,0x82,0x80}}},
{L"AVEncMPVGOPSize",{0x95f31b26,0x95a4,0x41aa,{0x93,0x03,0x24,0x6a,0x7f,0xc6,0xee,0xf1}}},
{L"AVEncMPVGOPOpen",{0xb1d5d4a6,0x3300,0x49b1,{0xae,0x61,0xa0,0x99,0x37,0xab,0x0e,0x49}}},
{L"AVEncMPVDefaultBPictureCount",{0x8d390aac,0xdc5c,0x4200,{0xb5,0x7f,0x81,0x4d,0x04,0xba,0xba,0xb2}}},
{L"AVEncMPVProfile",{0xdabb534a,0x1d99,0x4284,{0x97,0x5a,0xd9,0x0e,0x22,0x39,0xba,0xa1}}},
{L"AVEncMPVLevel",{0x6ee40c40,0xa60c,0x41ef,{0x8f,0x50,0x37,0xc2,0x24,0x9e,0x2c,0xb3}}},
{L"AVEncMPVFrameFieldMode",{0xacb5de96,0x7b93,0x4c2f,{0x88,0x25,0xb0,0x29,0x5f,0xa9,0x3b,0xf4}}},
{L"AVEncMPVAddSeqEndCode",{0xa823178f,0x57df,0x4c7a,{0xb8,0xfd,0xe5,0xec,0x88,0x87,0x70,0x8d}}},
{L"AVEncMPVGOPSInSeq",{0x993410d4,0x2691,0x4192,{0x99,0x78,0x98,0xdc,0x26,0x03,0x66,0x9f}}},
{L"AVEncMPVSceneDetection",{0x552799f1,0xdb4c,0x405b,{0x8a,0x3a,0xc9,0x3f,0x2d,0x06,0x74,0xdc}}},
{L"AVPriorityControl",{0x54ba3dc8,0xbdde,0x4329,{0xb1,0x87,0x20,0x18,0xbc,0x5c,0x2b,0xa1}}}};
static const GUID Scen = {0xb28a6e64,0x3ff9,0x446a,{0x8a,0x4b,0x0d,0x7a,0x53,0x41,0x32,0x36}}, Refs = {0x964829ed,0x94f9,0x43b4,{0xb7,0x4d,0xef,0x40,0x94,0x4b,0x69,0xa0}};
static HANDLE EvI, EvR, EvS, EvP, EvQ; static volatile LONG Prev, Bad; static volatile HRESULT ErrHr;
static HRESULT WINAPI CQi(void *t, REFIID r, void **o) { if (IsEqualGUID(r, &IidUnk) || IsEqualGUID(r, &IidCb) || IsEqualGUID(r, &IidScb)) { *o = t; return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG WINAPI CRef(void *t) { (void)t; return 2; }
static HRESULT WINAPI OnEv(void *t, IMFMediaEvent *e) { GUID g; HRESULT st = S_OK; (void)t; IMFMediaEvent_GetExtendedType(e, &g); IMFMediaEvent_GetStatus(e, &st);
  if (IsEqualGUID(&g, &MF_CAPTURE_ENGINE_INITIALIZED)) { ErrHr = st; SetEvent(EvI); } else if (IsEqualGUID(&g, &MF_CAPTURE_ENGINE_RECORD_STARTED)) { P(L"event RECORD_STARTED %08X", st); SetEvent(EvR); }
  else if (IsEqualGUID(&g, &MF_CAPTURE_ENGINE_RECORD_STOPPED)) { P(L"event RECORD_STOPPED %08X", st); ErrHr = st; SetEvent(EvS); } else if (IsEqualGUID(&g, &MF_CAPTURE_ENGINE_PREVIEW_STARTED)) { P(L"event PREVIEW_STARTED %08X", st); SetEvent(EvP); }
  else if (IsEqualGUID(&g, &MF_CAPTURE_SINK_PREPARED)) SetEvent(EvQ);
  else if (IsEqualGUID(&g, &MF_CAPTURE_ENGINE_ERROR)) { if (!InterlockedExchange(&Bad, 1)) { ErrHr = st; P(L"event ENGINE ERROR %08X", st); } } return S_OK; }
static HRESULT WINAPI OnSm(void *t, IMFSample *s) { (void)t; if (s) InterlockedIncrement(&Prev); return S_OK; }
static void *VE[] = {CQi, CRef, CRef, OnEv}, *VS[] = {CQi, CRef, CRef, OnSm}; static void **ObE = VE, **ObS = VS;
#define WAIT(ev, ms, n) do { Step(n); if (WaitForSingleObject(ev, ms) != WAIT_OBJECT_0) { P(L"NO EVENT: %s, device reason %08X", n, ID3D11Device_GetDeviceRemovedReason(dev)); return 9; } } while (0)
static void Dump(ICodecAPI *ca) { UINT i; for (i = 0; i < sizeof Props / sizeof Props[0]; i++) { VARIANT v; HRESULT hr; memset(&v, 0, sizeof v); if (ICodecAPI_IsSupported(ca, &Props[i].g) != S_OK) continue; hr = ICodecAPI_GetValue(ca, &Props[i].g, &v); if (FAILED(hr)) P(L"    %s = error %08X", Props[i].n, hr); else P(L"    %s = %u (type %u)", Props[i].n, v.ulVal, v.vt); } }
static BOOL Has(const WCHAR *s, WCHAR c) { while (*s) if (*s++ == c) return TRUE; return FALSE; }
static int Run(int ac, WCHAR **av) {
  HRESULT hr; UINT w, h, secs, kbps, i, j, tok; const WCHAR *fl; ID3D11Device *dev; ID3D11DeviceContext *ctx; ID3D10Multithread *mt; IMFDXGIDeviceManager *mgr; D3D_FEATURE_LEVEL lv; IMFAttributes *at; IMFMediaSource *src; IMFMediaType *ty, *vt = NULL, *pt = NULL, *o;
  IMFCaptureEngineClassFactory *cf; IMFCaptureEngine *en; IMFCaptureSource *cs; IMFCaptureSink *sk; IMFCaptureRecordSink *rs; IMFCapturePreviewSink *ps; DWORD rsi = 0, ns = 0, vs = 99, vp = 99, si;
  if (ac < 9) { P(L"bad arguments"); return 2; } w = Num(av[1]); h = Num(av[2]); secs = Num(av[3]); kbps = Num(av[4]); fl = av[5];
  P(L"== capture engine %ux%u, %u s, %u kbps, flags %s", w, h, secs, kbps, fl);
  EvQ = CreateEventW(NULL, FALSE, FALSE, NULL); EvI = CreateEventW(NULL, FALSE, FALSE, NULL); EvR = CreateEventW(NULL, FALSE, FALSE, NULL); EvS = CreateEventW(NULL, FALSE, FALSE, NULL); EvP = CreateEventW(NULL, FALSE, FALSE, NULL);
  CK(CoInitializeEx(NULL, COINIT_MULTITHREADED), L"CoInitializeEx"); CK(MFStartup(MF_VERSION, MFSTARTUP_FULL), L"MFStartup");
  CK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_VIDEO_SUPPORT | D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, &lv, &ctx), L"D3D11CreateDevice");
  CK(ID3D11Device_QueryInterface(dev, &IidMt, (void **)&mt), L"multithread"); ID3D10Multithread_SetMultithreadProtected(mt, TRUE);
  CK(MFCreateDXGIDeviceManager(&tok, &mgr), L"device manager"); CK(IMFDXGIDeviceManager_ResetDevice(mgr, (IUnknown *)dev, tok), L"ResetDevice");
  CK(MFCreateAttributes(&at, 4), L"attributes"); IMFAttributes_SetGUID(at, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID); IMFAttributes_SetString(at, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, Link);
  CK(MFCreateDeviceSource(at, &src), L"device source");
  CK(CoCreateInstance(&CLSID_MFCaptureEngineClassFactory, NULL, CLSCTX_INPROC_SERVER, &IidFac, (void **)&cf), L"class factory"); CK(IMFCaptureEngineClassFactory_CreateInstance(cf, &CLSID_MFCaptureEngine, &IidEng, (void **)&en), L"capture engine");
  CK(MFCreateAttributes(&at, 4), L"attributes"); IMFAttributes_SetUnknown(at, &MF_CAPTURE_ENGINE_D3D_MANAGER, (IUnknown *)mgr); if (!Has(fl, 'a')) IMFAttributes_SetUINT32(at, &MF_CAPTURE_ENGINE_USE_VIDEO_DEVICE_ONLY, 1);
  CK(IMFCaptureEngine_Initialize(en, (IMFCaptureEngineOnEventCallback *)&ObE, at, NULL, (IUnknown *)src), L"Initialize"); WAIT(EvI, 12000, L"INITIALIZED"); if (FAILED(ErrHr)) { P(L"FAIL initialized %08X", ErrHr); return 1; }
  CK(IMFCaptureEngine_GetSource(en, &cs), L"GetSource"); CK(IMFCaptureSource_GetDeviceStreamCount(cs, &ns), L"stream count");
  for (i = 0; i < ns; i++) { MF_CAPTURE_ENGINE_STREAM_CATEGORY c = 0; IMFCaptureSource_GetDeviceStreamCategory(cs, i, &c); P(L"  stream %u category %u", i, c);
    for (j = 0; ; j++) { UINT64 z = 0, r = 0; GUID g; UINT f; hr = IMFCaptureSource_GetAvailableDeviceMediaType(cs, i, j, &ty); if (hr != S_OK) break; IMFMediaType_GetUINT64(ty, &MF_MT_FRAME_SIZE, &z); IMFMediaType_GetUINT64(ty, &MF_MT_FRAME_RATE, &r); IMFMediaType_GetGUID(ty, &MF_MT_SUBTYPE, &g); f = (UINT)r ? (UINT)((r >> 32) / (UINT)r) : 0;
      if (g.Data1 == MFVideoFormat_NV12.Data1 && f >= 29 && f <= 30) { if (c == 1 && !vt && z == (((UINT64)w << 32) | h)) { vt = ty; vs = i; continue; } if (c == 0 && !pt && z == (((UINT64)1920 << 32) | 1080)) { pt = ty; vp = i; continue; } }
      IMFMediaType_Release(ty); } }
  if (!vt) { P(L"no such video type"); return 1; } CK(IMFCaptureSource_SetCurrentDeviceMediaType(cs, vs, vt), L"set video type");
  if (Has(fl, 'p')) { if (!pt) { P(L"no preview type"); return 1; } CK(IMFCaptureSource_SetCurrentDeviceMediaType(cs, vp, pt), L"set preview type");
    CK(IMFCaptureEngine_GetSink(en, MF_CAPTURE_ENGINE_SINK_TYPE_PREVIEW, &sk), L"preview sink"); CK(IMFCaptureSink_QueryInterface(sk, &IidPrv, (void **)&ps), L"preview sink"); CK(MFCreateMediaType(&o), L"type"); IMFMediaType_SetGUID(o, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(o, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
    IMFMediaType_SetUINT64(o, &MF_MT_FRAME_SIZE, ((UINT64)1080 << 32) | 1920); IMFMediaType_SetUINT64(o, &MF_MT_FRAME_RATE, ((UINT64)30 << 32) | 1); IMFMediaType_SetUINT64(o, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1); IMFMediaType_SetUINT32(o, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); IMFMediaType_SetUINT32(o, &MF_MT_ALL_SAMPLES_INDEPENDENT, 1);
    CK(IMFCapturePreviewSink_AddStream(ps, vp, o, NULL, &si), L"preview AddStream"); CK(IMFCapturePreviewSink_SetSampleCallback(ps, si, (IMFCaptureEngineOnSampleCallback *)&ObS), L"preview callback"); hr = IMFCapturePreviewSink_SetRotation(ps, si, 90); P(L"preview rotation 90: %08X", hr);
    CK(IMFCaptureEngine_StartPreview(en), L"StartPreview"); WAIT(EvP, 12000, L"PREVIEW_STARTED"); for (i = 0; i < 8 && !Prev && !Bad; i++) { Sleep(1000); Step(L"first preview frame"); } P(L"preview frames %u", (UINT)Prev); }
  CK(IMFCaptureEngine_GetSink(en, MF_CAPTURE_ENGINE_SINK_TYPE_RECORD, &sk), L"record sink"); CK(IMFCaptureSink_QueryInterface(sk, &IidRec, (void **)&rs), L"record sink"); CK(IMFCaptureRecordSink_SetOutputFileName(rs, av[6]), L"file name");
  CK(MFCreateMediaType(&o), L"type"); IMFMediaType_SetGUID(o, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(o, &MF_MT_SUBTYPE, &MFVideoFormat_H264); IMFMediaType_SetUINT32(o, &MF_MT_AVG_BITRATE, kbps * 1000); IMFMediaType_SetUINT32(o, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); IMFMediaType_SetUINT32(o, &MF_MT_MPEG2_PROFILE, 77);
  IMFMediaType_SetUINT64(o, &MF_MT_FRAME_SIZE, ((UINT64)w << 32) | h); IMFMediaType_SetUINT64(o, &MF_MT_FRAME_RATE, ((UINT64)30 << 32) | 1); IMFMediaType_SetUINT64(o, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1);
  if (Has(fl, 'l')) { IMFMediaType_SetUINT32(o, &MF_MT_MPEG2_LEVEL, 51); IMFMediaType_SetUINT32(o, &MF_MT_YUV_MATRIX, 2); IMFMediaType_SetUINT32(o, &MF_MT_TRANSFER_FUNCTION, 5); IMFMediaType_SetUINT32(o, &MF_MT_VIDEO_PRIMARIES, 5); IMFMediaType_SetUINT32(o, &MF_MT_VIDEO_ROTATION, 0); }
  { IMFAttributes *ea = NULL; if (Has(fl, 'e')) { CK(MFCreateAttributes(&ea, 2), L"attributes"); IMFAttributes_SetUINT32(ea, &Scen, 0); P(L"scenario 0 passed with the stream"); } CK(IMFCaptureRecordSink_AddStream(rs, vs, o, ea, &si), L"record AddStream video"); rsi = si; }
  if (Has(fl, 'a')) { CK(MFCreateMediaType(&o), L"type"); IMFMediaType_SetGUID(o, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio); IMFMediaType_SetGUID(o, &MF_MT_SUBTYPE, &MFAudioFormat_AAC); IMFMediaType_SetUINT32(o, &MF_MT_AUDIO_NUM_CHANNELS, 2); IMFMediaType_SetUINT32(o, &MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); IMFMediaType_SetUINT32(o, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16); IMFMediaType_SetUINT32(o, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
    CK(IMFCaptureRecordSink_AddStream(rs, (DWORD)MF_CAPTURE_ENGINE_PREFERRED_SOURCE_STREAM_FOR_AUDIO, o, NULL, &si), L"record AddStream audio"); }
  if (Has(fl, 'q') || Has(fl, 'b') || Has(fl, 's') || Has(fl, 'r')) { ICodecAPI *ca = NULL; CK(IMFCaptureRecordSink_Prepare(rs), L"Prepare"); WAIT(EvQ, 12000, L"SINK_PREPARED"); { static const GUID IidSw = {0x3137f1cd,0xfe5e,0x4805,{0xa5,0xd8,0xfb,0x47,0x74,0x48,0xcb,0x3d}}; static const DWORD Ix[] = {0, 1, 0xffffffff, 0xfffffffe}; IMFSinkWriter *w2 = NULL; IMFTransform *tf = NULL; hr = E_FAIL; P(L"record stream index %u", rsi);
      for (i = 0; i < 4 && !ca; i++) { hr = IMFCaptureRecordSink_GetService(rs, Ix[i], &NoGuid, &IidCodec, (IUnknown **)&ca); P(L"  service %08X codec: %08X", Ix[i], hr); if (ca) break;
        hr = IMFCaptureRecordSink_GetService(rs, Ix[i], &NoGuid, &IidTr, (IUnknown **)&tf); P(L"  service %08X transform: %08X", Ix[i], hr); if (SUCCEEDED(hr) && tf) { hr = IMFTransform_QueryInterface(tf, &IidCodec, (void **)&ca); if (ca) break; }
        hr = IMFCaptureRecordSink_GetService(rs, Ix[i], &NoGuid, &IidSw, (IUnknown **)&w2); P(L"  service %08X writer: %08X", Ix[i], hr); if (SUCCEEDED(hr) && w2) { hr = IMFSinkWriter_GetServiceForStream(w2, 0, &NoGuid, &IidCodec, (void **)&ca); P(L"  codec from the writer: %08X", hr); } } }
    if (SUCCEEDED(hr) && ca) { if (Has(fl, 'b')) { VARIANT v; memset(&v, 0, sizeof v); v.vt = VT_UI4; v.ulVal = 0; hr = ICodecAPI_SetValue(ca, &BPics, &v); P(L"set B-frames 0: %08X", hr); } if (Has(fl, 's')) { VARIANT v; memset(&v, 0, sizeof v); v.vt = VT_UI4; v.ulVal = 0; hr = ICodecAPI_SetValue(ca, &Scen, &v); P(L"set scenario 0: %08X", hr); } if (Has(fl, 'r')) { VARIANT v; memset(&v, 0, sizeof v); v.vt = VT_UI4; v.ulVal = 1; hr = ICodecAPI_SetValue(ca, &Refs, &v); P(L"set reference frames 1: %08X", hr); } Dump(ca); ICodecAPI_Release(ca); } }
  CK(IMFCaptureEngine_StartRecord(en), L"StartRecord"); WAIT(EvR, 14000, L"RECORD_STARTED");
  for (i = 0; i < secs && !Bad; i++) { Sleep(1000); Step(L"recording"); hr = ID3D11Device_GetDeviceRemovedReason(dev); if (hr != S_OK) { P(L"DEVICE REMOVED %u s after the start hr=%08X", i + 1, hr); return 7; } }
  P(L"recorded %u s, preview frames %u, engine error %u", i, (UINT)Prev, (UINT)Bad); if (Bad) { P(L"device reason %08X", ID3D11Device_GetDeviceRemovedReason(dev)); return 8; }
  CK(IMFCaptureEngine_StopRecord(en, TRUE, FALSE), L"StopRecord"); WAIT(EvS, 14000, L"RECORD_STOPPED"); hr = ID3D11Device_GetDeviceRemovedReason(dev); P(L"RESULT stop %08X, device %08X, engine error %u", ErrHr, hr, (UINT)Bad);
  if (Has(fl, 'p')) IMFCaptureEngine_StopPreview(en); IMFMediaSource_Shutdown(src); return hr != S_OK ? 7 : Bad ? 8 : FAILED(ErrHr) ? 1 : 0;
}
void mainCRTStartup(void) {
  int ac, r; WCHAR **av = CommandLineToArgvW(GetCommandLineW(), &ac); T0 = GetTickCount64(); Out = GetStdHandle(STD_OUTPUT_HANDLE); Log = INVALID_HANDLE_VALUE;
  if (ac >= 9) { Log = CreateFileW(av[7], FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL); }
  CreateThread(NULL, 0, Dog, NULL, 0, NULL); r = Run(ac, av); P(L"exit %d", r); ExitProcess(r);
}
