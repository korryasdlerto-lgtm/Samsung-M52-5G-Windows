// Host test: the driver source against a fake GLINK, ADSP, system MMU, amplifier, pin registers and (from the m52mic and m52ear tests) audio block,
// both SoundWire buses, RX macro and codec of microphones and earpiece. Build: see run.sh
#include <wchar.h>
#include <sys/mman.h>
#include "../speaker.c"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
enum { OK, NO_GLINK, NO_AMP, OTHER_CHIP, OPEN_FAIL, NO_CONNECT, ADSP_NOT_READY, VOTE1_REFUSED, VOTE2_REFUSED, VOTE_SILENT, PINS_STUCK, CLOCK_REFUSED, CONFIG_REFUSED, START_REFUSED,
  AMP_SECOND_TRY, AMP_NO_CLOCK, AMP_MISMATCH, AMP_NACK, AMP_HANG, WRITE_REFUSED, WRITE_SILENT, GONE_IN_PLAY, AMP_READ_DEAD_AT_OFF, STOP_REFUSED, STRAY_PACKETS,
  NO_SMMU, OTHER_SMMU, IOMMU_MODE, OTHER_BANK, NO_PAGES, SPACE_FAIL, ASSOC_BUSY, ACTIVATE_FAIL, RANGE_FAIL, BACK_FAIL, BAD_ADDRESS, STREAM_BYPASS, STREAM_OTHER_BANK, STREAM_MISSING, BANK_OFF, BANK_FAULT,
  MAP_REFUSED, MAP_SILENT, OPENW_REFUSED, OPENW_SILENT, COPP_REFUSED, COPP_BAD, ROUTE_REFUSED, FORMAT_REFUSED, RUN_REFUSED, DONE_STATUS, DONE_ORDER, CLOSE_SILENT, UNMAP_SILENT, UNBACK_FAIL, FAST_CLOCK, SLOW_CLOCK, JITTER, PAGE_RING, GUARD_SET,
  MIC_OK, MIC_WITH_SPEAKER, MIC_TOP_STUCK, MIC_NO_CODEC, MIC_CONFIG_REFUSED, MIC_READ_SILENT, MIC_GONE, MIC_CLOSE_SILENT, MIC_GUARD,
  EAR_OK, EAR_WITH_MIC, EAR_NO_RX_DEVICE, EAR_CONFIG_REFUSED, EAR_WRITE_SILENT, EAR_GONE, EAR_GUARD,
  VOICE_OK, VOICE_WITH_ALL, VOICE_V2, VOICE_START_REFUSED, VOICE_PARAM_REFUSED, VOICE_ACCEPTED, VOICE_MUTE, VOICE_SPEAKER, VOICE_BRIDGE, VOICE_BRIDGE_REFUSED,
  NS_OK, NS_MAP_REFUSED, NS_REG_REFUSED, NS_REG_SILENT, NS_CREATE_REFUSED, NS_CAL_REFUSED, NS_CAL_SILENT, NS_SWITCH_REFUSED, NS_GUARD, NS_BAD_DATA, NS_ACCEPTED, MODES };
int derefs; IRP fake_irp; jmp_buf thread_end; static int mode, closed, votes, portOn, clockOn, i2c, tries, mapped, maxGain; static ULONGLONG now = 1000000000;
// 1.5.1: START = seconds of the pause (the scenarios were written for 180: earlier points are squeezed, later ones moved), LATE = second at which the part named by LATEPART gets ready
static int delay = 180, late, latePart; static ULONG earlyFails, firstOn, delaySeen; enum { P_CONNECT = 1, P_OPEN, P_STATE, P_CODEC };
static ULONGLONG AT(int t) { return t < 180 ? t * 10000000ULL * delay / 180 : (t - 180 + delay) * 10000000ULL; }
static int notYet(int part) { return latePart == part && now < late * 10000000ULL; }
static ULONG tooMany(ULONG fails) { return delay == 180 ? fails == 3 : !fails; }      // failures of the first three minutes are not counted
 static int micStart = -1, earStart = -1; static ULONG micLastError, micGuard, micTop, earLastError, earGuard; static int voiceCall, voiceMute, voiceStart = -1; static int voiceSpeaker = -1, volEar = -1, volSpk = -1, voiceBridge = -1; static int bDlCfg, bDl, bDlCopp, bDlMap, bRec, bUlCfg, bUl, bUlCopp, bUlMap, bPlay, bOns; static long bDlHeard, bUlHeard, bUlLost; static ULONG voiceFailsReg; static ULONG stage, startResult, guard, lastError, pin[4][2] = {{0x3c1, 0}, {0x5, 0}, {0x3c1, 1}, {0x80000005, 0}}, pin0[4]; static USHORT reg[256];
static int smPower, smSpace, smAssoc, smActive, smRange, smBacked, pages, freed, adspMap, strm, copp, routed, fmt, running, pend, played, kept; static ULONGLONG due; static short *pool; static int mdlObj; static UCHAR global[0x1000], bank[0x1000];
static void *H = (void *)0x77; static UCHAR space[0x4000]; static int powered(void) { return votes == 3 && !g.RemoteGone; }
// 1.5.0: made up topology and calibration data in the format of the real ones (those belong to Samsung and are not part of the source)
static int nsOn, nsGuard, nsGuards, nsActive, nsMapped, nsReg, nsRegs, vNs, vCal, vNsSessions, vSwitches, vPaused; static ULONG nsTopo[1157], nsCal[2][882]; static int nsCalN;
static void nsMake(void) { nsTopo[0] = 78; nsTopo[1] = 2; for (int i = 2; i < 1157; i++) nsTopo[i] = i * 0x01010101u;
  for (int s = 0; s < 2; s++) { int at = 0; nsCalN = 0; while (at < 882) { int z = nsCalN == 20 ? 371 : 4; if (882 - at - 4 - z < 5) z = 882 - at - 4; nsCal[s][at] = 0x10ee7 + nsCalN; nsCal[s][at + 1] = 0x8000; nsCal[s][at + 2] = 0x10e00 + s; nsCal[s][at + 3] = z * 4; for (int k = 0; k < z; k++) nsCal[s][at + 4 + k] = at * 77 + k + s; at += 4 + z; nsCalN++; } assert(at == 882); } }
void RtlInitUnicodeString(UNICODE_STRING *u, PCWSTR s) { u->Buffer = s; }
NTSTATUS ZwSetValueKey(HANDLE h, UNICODE_STRING *n, ULONG t, ULONG ty, void *d, ULONG z) { (void)t; (void)ty; assert(h == (void *)2 && z <= 2048 && !g.Lock && !g.StreamLock); ULONG v = *(ULONG *)d;
  if (!wcscmp(n->Buffer, L"EarlyFails")) earlyFails = v; if (!wcscmp(n->Buffer, L"FirstOnMs")) firstOn = v; if (!wcscmp(n->Buffer, L"StartDelaySeen")) delaySeen = v;
  if (!wcscmp(n->Buffer, L"Stage")) stage = v; if (!wcscmp(n->Buffer, L"MemoryKept")) kept = v; if (!wcscmp(n->Buffer, L"StartResult")) startResult = v; if (!wcscmp(n->Buffer, L"Guard")) guard = v; if (!wcscmp(n->Buffer, L"LastError")) lastError = v;
  if (!wcscmp(n->Buffer, L"MicStartResult")) micStart = (int)v; if (!wcscmp(n->Buffer, L"MicLastError")) micLastError = v; if (!wcscmp(n->Buffer, L"MicGuard")) micGuard = v; if (!wcscmp(n->Buffer, L"MicTopFails")) micTop = v;
  if (!wcscmp(n->Buffer, L"EarStartResult")) earStart = (int)v; if (!wcscmp(n->Buffer, L"EarLastError")) earLastError = v; if (!wcscmp(n->Buffer, L"EarGuard")) earGuard = v;
  if (!wcscmp(n->Buffer, L"VoiceStartResult")) voiceStart = (int)v; if (!wcscmp(n->Buffer, L"VoiceFails")) voiceFailsReg = v;
  if (!wcscmp(n->Buffer, L"NsGuard")) { assert(h == (void *)4 || h); nsGuard = (int)v; nsGuards += v != 0; } if (!wcscmp(n->Buffer, L"VoiceNsActive")) nsActive = (int)v; return 0; }
NTSTATUS ZwOpenKey(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o) { (void)a; (void)o; *h = (void *)4; return 0; }
void ZwClose(HANDLE h) { (void)h; }
ULONGLONG KeQueryInterruptTime(void) { return now; }
void KeStallExecutionProcessor(ULONG us) { assert(us <= 50); now += us * 10; }
NTSTATUS KeDelayExecutionThread(int a, int b, LARGE_INTEGER *t) { (void)a; (void)b; assert(t->QuadPart < 0 && !g.Lock); now += (ULONGLONG)-t->QuadPart; return 0; }
// --- amplifier: values chosen so that the correct sequence ends in the registers read in Linux
static int total; static int hang(void) { return mode == AMP_HANG && total > 300; }
static void chipReset(void) { memset(reg, 0, sizeof reg); reg[0] = 0x0201; reg[1] = 0x2e88; reg[3] = mode == OTHER_CHIP ? 0x2a78 : 0x1a78; reg[0x20] = 0xf89d; reg[0x21] = 0xc000; reg[0x22] = 0x0400; reg[0x23] = 2; reg[0x26] = 0xf00f; reg[0xfb] = 0x1234; reg[0x10] = 0x17; tries++; }
static void chipWrite(UCHAR r, USHORT v) { assert(r != 3); if (r == 0 && v == 2) { chipReset(); return; } assert(r == 0x0f || r == 0xa0 || r == 0xa1 || reg[0xa0] == (0x1234 ^ 0x5a) || r == 0); reg[r] = v;
  if (r == 0x52 && mode == AMP_MISMATCH) reg[r] = 0x461c; int clk = portOn && clockOn && !(reg[0] & 1) && (reg[1] & 4) && mode != AMP_NO_CLOCK && !(mode == AMP_SECOND_TRY && tries < 3); reg[0x10] = clk ? 0x56 : 0x16;
  if (reg[0] & 8) { int gain = reg[0x52] >> 5 & 255; assert(clk && powered() && reg[0x20] == 0x2883 && reg[0x21] == 0xc1f0 && reg[0x22] == 0x045c && reg[0x23] == 0x19 && reg[0x70] == 0xb7fa); if (gain > maxGain) maxGain = gain; } }
static int dead(void) { return mode == AMP_READ_DEAD_AT_OFF && total > 300 && !running; }
static NTSTATUS bus(IO_STATUS_BLOCK *io, ULONG n) { i2c++; io->Information = n; io->Status = 0; if (mode == AMP_NACK && i2c > 20 && i2c % 7 == 0) { io->Status = (NTSTATUS)0xC000000E; io->Information = 0; } return STATUS_PENDING; }
NTSTATUS ZwWriteFile(HANDLE h, HANDLE e, void *x, void *y, IO_STATUS_BLOCK *io, void *b, ULONG n, LARGE_INTEGER *o, ULONG *k) { UCHAR *p = b; (void)e; (void)x; (void)y; (void)k; assert(h == (void *)6 && n == 3 && o && !o->QuadPart && !g.Stuck); bus(io, 3); if (!io->Status && !(hang())) chipWrite(p[0], (USHORT)(p[1] << 8 | p[2])); return STATUS_PENDING; }
NTSTATUS ZwWaitForSingleObject(HANDLE h, int a, LARGE_INTEGER *t) { (void)h; (void)a; assert(t->QuadPart == -30000000); return hang() ? STATUS_TIMEOUT : 0; }
NTSTATUS ZwQueryValueKey(HANDLE h, UNICODE_STRING *n, int c, void *o, ULONG z, ULONG *l) { KEY_VALUE_PARTIAL_INFORMATION *v = o; (void)h; (void)c;
  if (!wcscmp(n->Buffer, L"StartDelay")) { if (getenv("DELAYVALUE")) { v->DataLength = 4; *(ULONG *)v->Data = (ULONG)strtoul(getenv("DELAYVALUE"), NULL, 0); *l = 16; return 0; } if (delay == 40) return (NTSTATUS)0xC0000034; v->DataLength = 4; *(ULONG *)v->Data = (ULONG)delay; *l = 16; return 0; }
  if (!wcsncmp(n->Buffer, L"VoiceNs", 7) || !wcscmp(n->Buffer, L"NsGuard")) { const void *d = NULL; ULONG k = 4, one = 1, bad = 0;
    if (mode >= NS_OK) { if (!wcscmp(n->Buffer, L"VoiceNs")) { if (nsOn) d = &one; } else if (!wcscmp(n->Buffer, L"NsGuard")) { if (mode == NS_GUARD) d = &one; }
      else if (!wcscmp(n->Buffer, L"VoiceNsTopology")) { d = nsTopo; k = sizeof nsTopo; } else if (!wcscmp(n->Buffer, L"VoiceNsEar")) { d = nsCal[0]; k = sizeof nsCal[0]; }
      else if (!wcscmp(n->Buffer, L"VoiceNsSpeaker")) { d = nsCal[1]; k = sizeof nsCal[1] - (mode == NS_BAD_DATA ? 4 : 0); } else assert(!wcscmp(n->Buffer, L"VoiceNsEarPa")); }
    (void)bad; if (!d) return (NTSTATUS)0xC0000034; assert(z >= k + 12); v->DataLength = k; memcpy(v->Data, d, k); *l = 12 + k; return 0; }
  assert((!wcscmp(n->Buffer, L"Guard") || !wcscmp(n->Buffer, L"MicGuard") || !wcscmp(n->Buffer, L"EarGuard") || !wcscmp(n->Buffer, L"VoiceCall") || !wcscmp(n->Buffer, L"VoiceMute") || !wcscmp(n->Buffer, L"VoiceSpeaker") || !wcscmp(n->Buffer, L"VoiceVolumeEar") || !wcscmp(n->Buffer, L"VoiceVolumeSpeaker") || !wcscmp(n->Buffer, L"VoiceBridge")) && z >= 16);
  { int x = !wcscmp(n->Buffer, L"VoiceSpeaker") ? voiceSpeaker : !wcscmp(n->Buffer, L"VoiceVolumeEar") ? volEar : !wcscmp(n->Buffer, L"VoiceVolumeSpeaker") ? volSpk : !wcscmp(n->Buffer, L"VoiceBridge") ? voiceBridge : -2;
    if (x == -1) return (NTSTATUS)0xC0000034; if (x >= 0) { v->DataLength = 4; *(ULONG *)v->Data = (ULONG)x; *l = 16; return 0; } }
  if (!wcscmp(n->Buffer, L"VoiceMute")) { if (mode != VOICE_MUTE && mode != VOICE_BRIDGE && mode != VOICE_BRIDGE_REFUSED && mode < NS_OK) return (NTSTATUS)0xC0000034; v->DataLength = 4; *(ULONG *)v->Data = (ULONG)voiceMute; *l = 16; return 0; }
  if (!wcscmp(n->Buffer, L"VoiceCall")) { if (!voiceCall && mode < VOICE_OK) return (NTSTATUS)0xC0000034; v->DataLength = 4; *(ULONG *)v->Data = (ULONG)voiceCall; *l = 16; return 0; }
  if (!(mode == GUARD_SET && !wcscmp(n->Buffer, L"Guard")) && !(mode == MIC_GUARD && !wcscmp(n->Buffer, L"MicGuard")) && !(mode == EAR_GUARD && !wcscmp(n->Buffer, L"EarGuard"))) return (NTSTATUS)0xC0000034; v->DataLength = 4; *(ULONG *)v->Data = 1; *l = 16; return 0; }
NTSTATUS ZwCreateFile(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, IO_STATUS_BLOCK *io, void *s, ULONG b, ULONG c, ULONG d, ULONG e, void *f, ULONG k) { (void)a; (void)io; (void)s; (void)b; (void)c; (void)d; (void)f; (void)k; assert(!e); *h = !wcscmp(o->n->Buffer, L"\\Device\\RESOURCE_HUB") ? (void *)5 : (void *)6; return 0; }
NTSTATUS ZwDeviceIoControlFile(HANDLE h, HANDLE ev, void *x, void *y, IO_STATUS_BLOCK *io, ULONG code, void *in, ULONG n, void *out, ULONG z) { (void)ev; (void)x; (void)y; (void)n; (void)z; assert(!g.Stuck);
  if (code == IOCTL_RH_QUERY_CONNECTION_PROPERTIES) { RH_QUERY_CONNECTION_PROPERTIES_OUTPUT_BUFFER *o = out; UCHAR d[40] = {0x8e,25,0,2,0,1,2,0,0,1,6,0,0x80,0x1a,6,0,mode == NO_AMP ? 0x35 : 0x34,0}; assert(h == (void *)5); strcpy((char *)d + 18, "\\_SB.I2C2"); o->Version = 1; o->PropertiesLength = 28; memcpy(o->ConnectionProperties, d, 28); io->Status = 0; return 0; }
  SPB_TRANSFER_LIST_ENTRY *e = ((SPB_TRANSFER_LIST *)in)->Transfers; assert(h == (void *)6 && code == IOCTL_SPB_EXECUTE_SEQUENCE); bus(io, 3); if (dead()) io->Status = (NTSTATUS)0xC000000E;
  if (!io->Status) { USHORT v = reg[*(UCHAR *)e[0].Buffer]; UCHAR *p = e[1].Buffer; p[0] = (UCHAR)(v >> 8); p[1] = (UCHAR)v; } return STATUS_PENDING; }
// --- microphones (from the m52mic test): audio block registers, SoundWire bus, codec. An access without power or clock would hang the phone.
static const ULONG mphys[BLOCKS] = {0xf153000, 0x33c0000, 0x33c1000, 0x33c2000, 0x33ce000, 0x355a000, 0x3370000, 0x3220000, 0x32a9000, 0x3230000, 0x33c3000, 0x33c4000, 0x33c5000, 0x3200000, 0x3210000};
static int big(int b) { return b == B_SWR || b == B_SWRX; }
static UCHAR mspace[BLOCKS][0x2000]; static ULONG mmem[BLOCKS][0x800], mmem0[BLOCKS][0x800]; static UCHAR creg[0x10000];
static int mclocks, mmaps, mmapped, resets, fifoN, curBank, mafe, mafeCfg, madspMap, mstrm, mcopp, mrouted, menc, mrunning, mpend, mdelivered, mover, mtotal; static ULONGLONG freeAt, mdue; static ULONG fifo, intStatus, mframes;
static ULONG rdq[MIC_SLOTS][5], rdtok[MIC_SLOTS]; static int rdn;
static UCHAR rreg[0x400]; static int rfifoN, rbank, paOnces; static ULONG rfifo, rint;     // RX device of the codec on the RX bus
#define MM(b, o) mmem[b][(o) / 4]
static int swrClock(void) { return (MM(B_TX, 8) & 3) == 1 && MM(B_TX, 0) & 1 && MM(B_TX, 4) & 1 && MM(B_VA, 0) & 1 && (MM(B_VA, 4) & 3) == 1 && MM(B_VA, 0x80) & 2; }
static int mpins(void) { for (int i = 0; i < 4; i++) if ((mmem[B_PIN0 + i][0] & 0x3ff) != (i ? 6u : 4u)) return 0; return (mmem[B_SLEW][0] & 0xff) == 0x55; }
static int swrBus(void) { return swrClock() && mpins() && !(MM(B_CGCR, 0xa8) & 2) && MM(B_SWR, 4) == 3 && MM(B_SWR, 0x1044) == 2 && (MM(B_SWR, 0x101c) & 0xff) == 0xf && MM(B_SWR, 0x500) == 1 && MM(B_SWR, 0x314) == 0x80000007 && (MM(B_SWR, 0x1048) >> 17 & 31) == 31; }
static int resetFree(void) { return (MM(B_TLMM, 0) & 0x3ff) == 0x200 && MM(B_TLMM, 4) & 2; }
static int codec(void) { return swrBus() && resetFree() && resets && now >= freeAt + 20000 && mode != MIC_NO_CODEC && !notYet(P_CODEC); }
static void codecReset(void) { memset(creg, 0, sizeof creg); memset(rreg, 0, sizeof rreg); creg[0x3403] = 0x0d; creg[0x3404] = 1; creg[0x3022] = 0x10;
  creg[0x300b] = 0x48; creg[0x30a4] = 0x04; creg[0x30a8] = 0x70; creg[0x30af] = 0xe0; creg[0x30bf] = 0x80; creg[0x30d1] = 0x06; creg[0x30ec] = 0x80; creg[0x3098] = 0x3a; }
// --- earpiece side (from the m52ear test): RX macro clock, RX pins, RX bus, RX device, stream, macro and codec values of the working Linux sequence
static int rxClock(void) { return MM(B_VA, 0) & 1 && (MM(B_VA, 4) & 3) == 1 && MM(B_VA, 0x80) & 2 && (MM(B_RXM, 0x108) & 3) == 1 && (MM(B_RXM, 0x100) & 3) == 3 && (MM(B_RXM, 0x104) & 3) == 1; }
static int rpins(void) { for (int i = 0; i < 3; i++) if ((mmem[B_PIN3 + i][0] & 0x3ff) != (i ? 6u : 4u)) return 0; return mpins() && (mmem[B_SLEW][0] & 0x3fff) == 0x1555; }
static int rxBus(void) { return rxClock() && rpins() && !(MM(B_CGCR, 0xa0) & 2) && MM(B_SWRX, 4) == 3 && MM(B_SWRX, 0x1044) == 2 && (MM(B_SWRX, 0x101c) & 0xff) == 0xf && MM(B_SWRX, 0x500) == 1 && MM(B_SWRX, 0x314) == 0x80000007 && (MM(B_SWRX, 0x1048) >> 17 & 31) == 31; }
static int rdev(void) { return rxBus() && resetFree() && resets && now >= freeAt + 20000 && mode != EAR_NO_RX_DEVICE; }
static int streamR(void) { int b = rbank; return rreg[0x120 + 0x10 * b] == 1 && rreg[0x122 + 0x10 * b] == 3 && rreg[0x124 + 0x10 * b] == 0 && rreg[0x128 + 0x10 * b] == 1 && !(rreg[0x102] & 15)
  && rreg[0x103] == 1 && rreg[0xe0 + 0x10 * b] == 1 && MM(B_SWRX, 0x1124 + 0x40 * b) == 0x01000003 && MM(B_SWRX, 0x1128 + 0x40 * b) == 1 && MM(B_SWRX, 0x1134 + 0x40 * b) == 0xf0 && MM(B_SWRX, 0x112c) == 1
  && rreg[0x220 + 0x10 * b] == 1 && rreg[0x222 + 0x10 * b] == 0x3f && rreg[0x224 + 0x10 * b] == 0 && rreg[0x228 + 0x10 * b] == 0 && !(rreg[0x202] & 15) && rreg[0x203] == 7
  && MM(B_SWRX, 0x1224 + 0x40 * b) == 0x0100003f && MM(B_SWRX, 0x1228 + 0x40 * b) == 0 && MM(B_SWRX, 0x1234 + 0x40 * b) == 0x63 && MM(B_SWRX, 0x1238 + 0x40 * b) == 0 && MM(B_SWRX, 0x122c) == 7; }
static int macroSet(void) { return rxClock() && (MM(B_RXM, 0x180) & 15) == 5 && (MM(B_RXM, 0x400) & 0x4f) == 0x04 && (MM(B_RXM, 0x404) & 0x48) == 0x48 && (MM(B_RXM, 0x408) & 3) == 3 && (MM(B_RXM, 0x40c) & 3) == 3
  && (MM(B_RXM, 0x410) & 3) == 3 && (MM(B_RXM, 0x434) & 7) == 2 && MM(B_RXM, 0x440) & 1 && MM(B_RXM, 0x200) & 1 && MM(B_RXM, 0x220) == 0xc0 && !(MM(B_RXM, 0x21c) & 15) && (MM(B_RXM, 0x20c) & 0x3f) == 0x39 && !(MM(B_RXM, 0x208) & 7); }
static int macroOn(void) { return macroSet() && (MM(B_RXM, 0x400) & 0x30) == 0x20; }     // unmuted, interpolator clock on
static int codecOn(void) { return (creg[0x3008] & 0xcf) == 0xcd && (creg[0x3009] & 0x0c) == 4 && creg[0x300a] & 0x80 && (creg[0x300b] == (0x80 | EAR_GAIN << 2) || (vNs && creg[0x300b] == 0x80)) && (creg[0x3408] & 3) == 3
  && creg[0x3409] & 1 && creg[0x344e] & 4 && !(creg[0x3450] & 1) && (creg[0x3465] & 7) == 3 && !(creg[0x30a4] & 4) && (creg[0x3098]) == 0x3a && !(creg[0x3099] & 2) && creg[0x3138] & 0x20
  && (creg[0x30bf] & 0xf0) == 0xc0 && (creg[0x30d1] & 0x0e) == 2 && (creg[0x30a8] & 0xf0) == 0x80 && (creg[0x30af] & 0xe0) == 0xe0 && creg[0x30c7] == 0xaa && creg[0x3128] & 0x10
  && (creg[0x3103] & 0xce) == 0xce && (creg[0x3001] & 0xc0) == 0x80 && !(creg[0x340d] & 0x40); }
static int eafe, eafeCfg; static int codec(void);
static int earOn(void) { return codec() && rdev() && streamR() && eafe && macroOn() && codecOn(); }
static int streamOn(void) { int b = curBank; return creg[0x120 + 0x10 * b] == 1 && creg[0x122 + 0x10 * b] == 1 && creg[0x124 + 0x10 * b] == 0 && creg[0x128 + 0x10 * b] == 1 && !(creg[0x102] & 15) && !creg[0x103]
  && creg[0xe0 + 0x10 * b] == 1 && MM(B_SWR, 0x1124 + 0x40 * b) == 0x01000001 && MM(B_SWR, 0x1128 + 0x40 * b) == 1 && MM(B_SWR, 0x1134 + 0x40 * b) == 0xf0 && MM(B_SWR, 0x112c) == 0
  && creg[0x220 + 0x10 * b] == 1 && creg[0x222 + 0x10 * b] == 1 && creg[0x224 + 0x10 * b] == 1 && creg[0x228 + 0x10 * b] == 0 && !(creg[0x202] & 15) && !creg[0x203]
  && MM(B_SWR, 0x1224 + 0x40 * b) == 0x01000101 && MM(B_SWR, 0x1228 + 0x40 * b) == 0 && MM(B_SWR, 0x1234 + 0x40 * b) == 0xf0 && MM(B_SWR, 0x122c) == 0; }
static int vSpkNow(void); static int pathOn(void) { return codec() && streamOn() && mafe && creg[0x3022] == 0x50 && (creg[0x300e] & 0x1f) == 16 && (creg[0x3409] & 0xf0) == 0xf0 && (creg[0x3408] & 0x18) == 0x18 && creg[0x3417] & 1 && (creg[0x3410] & 15) == 3
  && (creg[0x3457] & 3) == 2 && !(creg[0x300f] & 0x40) && (creg[0x3103] & 0xce) == 0xce && (creg[0x3001] & 0xc0) == 0x80 && creg[0x3405] == 0 && (MM(B_TX, 0x100) & 15) == (vNs && vSpkNow() ? 5 : 1) && (MM(B_TX, 0x104) & 3) == 1
  && (MM(B_TX, 0x400) & 0x3f) == 0x24 && (MM(B_TX, 0x404) & 0x86) == (vNs && vSpkNow() ? 0x80 : 0) && (MM(B_TX, 0x40c) == 10 || (MM(B_TX, 0x40c) == 22 && g.VoiceOn)) && (MM(B_TX, 0x42c) & 0x3f) == 0xa; }
static int topOn(void) { return pathOn() && creg[0x3025] == 0x50 && (creg[0x3010] & 0x1f) == 16 && (creg[0x3411] & 15) == 3 && !(creg[0x3011] & 0x40) && !(creg[0x3127] & 0x40) && creg[0x3409] & 0x40
  && (MM(B_TX, 0x108) & 15) == (vNs && vSpkNow() ? 1 : 5) && (MM(B_TX, 0x10c) & 3) == 1 && (MM(B_TX, 0x480) & 0x3f) == 0x24 && (MM(B_TX, 0x484) & 0x86) == (vNs && vSpkNow() ? 0 : 0x80) && (MM(B_TX, 0x48c) == 10 || (vNs && MM(B_TX, 0x48c) == MM(B_TX, 0x40c))) && (MM(B_TX, 0x4ac) & 0x3f) == 0xa && !(MM(B_TX, 0xc0) & 0xe); }
static int mwhere(volatile ULONG *r, ULONG *o) { size_t d = (size_t)((UCHAR *)r - mspace[0]); int b = (int)(d / 0x2000); *o = (ULONG)(d % 0x2000);
  assert(b < BLOCKS && mmaps >> b & 1 && !(*o & 3) && *o < (big(b) ? 0x2000u : 0x1000u)); if (b != B_TLMM) assert(votes == 3 && !g.RemoteGone);
  if (b == B_VA || b == B_TX || b == B_SWR || b == B_CGCR || b == B_RXM || b == B_SWRX) assert(mclocks == 3); if (b == B_SWR) assert(swrClock()); if (b == B_SWRX) assert(rxClock()); return b; }
static void cwrite(USHORT r, UCHAR v) { assert(r != 0x3403 && r != 0x3404); if ((r == 0x3022 || r == 0x3025) && (v & 0xc0) == 0x40) assert(mafe && streamOn());   // micbias only once the port runs
  if (r == 0x300a && v & 0x80 && !(creg[0x300a] & 0x80)) { assert(eafe && streamR() && macroSet() && (MM(B_RXM, 0x400) & 0x30) == 0x10); paOnces++; }        // EAR PA only after prepare, still muted
  creg[r] = v; }
static ULONG rxRead(ULONG o, ULONG v)
{
  switch (o) {
  case 0x000: return 0x01060000;
  case 0x014: return rxBus();
  case 0x100: return 8 << 10 | 8 << 15;
  case 0x200: return rint;
  case 0x30c: return (ULONG)rfifoN << 16;
  case 0x318: assert(rfifoN); rfifoN = 0; return rfifo;
  case 0x104c: return (ULONG)rbank;
  case 0x1090: return rdev() ? 4 : 0; }
  if (o >= 0x530 && o < 0x590) { ULONG n = (o - 0x530) / 8; if (!rdev() || n != 1) return 0; return o & 4 ? 0x5678000d : 0x01170224; }
  return v;
}
static int rxWrite(ULONG o, ULONG v)            // 1: handled
{
  if (o == 0x208) { rint &= ~v; return 1; }
  if (o == 0x308) { assert(v == 1); rfifoN = 0; return 1; }
  if (o == 0x300) { ULONG dev = v >> 20 & 15, id = v >> 16 & 15; USHORT rg = (USHORT)v; UCHAR d = (UCHAR)(v >> 24); assert(rdev());
    if (dev == 15) { int to = rg == 0x70; assert(id == 15 && (rg == 0x60 || rg == 0x70) && d == 0xf && (MM(B_SWRX, 0x101c + 0x40 * to) & 0xff) == 0xf); rbank = to; rint |= 1 << 10; }
    else { assert(dev == 1 && id < 15 && rg < 0x400); rreg[rg] = d; }
    return 1; }
  if (o == 0x304) { ULONG id = v >> 16 & 15; assert(rdev() && v >> 24 == 1 && (v >> 20 & 15) == 1 && !rfifoN && id < 15 && (USHORT)v < 0x400); rfifo = id << 8 | rreg[(USHORT)v]; rfifoN = 1; return 1; }
  if (o == 0x1124 || o == 0x1164 || o == 0x1224 || o == 0x1264) assert(!(v >> 24) || (v >> 24) == 1);
  return 0;
}
static ULONG micRead(volatile ULONG *r) { ULONG o; int b = mwhere(r, &o); ULONG v = mmem[b][o / 4];
  if (b == B_TLMM && o == 4) return (v & ~1u) | (MM(B_TLMM, 0) & 0x200 && v & 2);
  if (b == B_SWRX) return rxRead(o, v);
  if (b != B_SWR) return v;
  switch (o) {
  case 0x000: return 0x01060000;
  case 0x014: return swrBus();
  case 0x100: return 8 << 10 | 8 << 15;
  case 0x200: return intStatus;
  case 0x30c: return (ULONG)fifoN << 16;
  case 0x318: assert(fifoN); fifoN = 0; return fifo;
  case 0x104c: return (ULONG)curBank;
  case 0x1090: return codec() ? 4 : 0; }
  if (o >= 0x530 && o < 0x590) { ULONG n = (o - 0x530) / 8; if (!codec() || n != 1) return 0; return o & 4 ? 0x5678000d : 0x01170223; }
  return v; }
static void micWrite(volatile ULONG *r, ULONG v) { ULONG o; int b = mwhere(r, &o);
  if (b == B_TLMM) { assert(o <= 4); if (o == 4 && v & 2 && !(MM(B_TLMM, 4) & 2)) { assert(MM(B_TLMM, 0) & 0x200); resets++; freeAt = now; codecReset(); } }
  if (mode == MIC_TOP_STUCK && b == B_TX && o == 0x4ac) return;         // as on the phone: SEC7 of decimator 1 keeps its value
  if (b == B_SWRX && rxWrite(o, v)) return;
  if (b == B_SWR) {
    if (o == 0x208) { intStatus &= ~v; return; }
    if (o == 0x308) { assert(v == 1); fifoN = 0; return; }
    if (o == 0x300) { ULONG dev = v >> 20 & 15, id = v >> 16 & 15; USHORT rg = (USHORT)v; UCHAR d = (UCHAR)(v >> 24); assert(codec());
      if (dev == 15) { int to = rg == 0x70; assert(id == 15 && (rg == 0x60 || rg == 0x70) && d == 0xf && (MM(B_SWR, 0x101c + 0x40 * to) & 0xff) == 0xf); curBank = to; intStatus |= 1 << 10; }
      else { assert(dev == 1 && id < 15); cwrite(rg, d); }
      return; }
    if (o == 0x304) { ULONG id = v >> 16 & 15; assert(codec() && v >> 24 == 1 && (v >> 20 & 15) == 1 && !fifoN && id < 15); fifo = id << 8 | creg[(USHORT)v]; fifoN = 1; return; }
    if (o == 0x1124 || o == 0x1164 || o == 0x1224 || o == 0x1264) assert(!(v >> 24) || (v >> 24) == 1); }
  mmem[b][o / 4] = b == B_TLMM && o == 4 ? v & ~1u : v; }
static void same(void) { for (int b = 0; b < BLOCKS; b++) if (!big(b)) assert(!memcmp(mmem[b], mmem0[b], sizeof mmem[b])); }
static int inMic(volatile ULONG *r) { return (UCHAR *)r >= mspace[0] && (UCHAR *)r < mspace[0] + sizeof mspace; }
// --- pins: an access without power would reset the phone
void *MmMapIoSpaceEx(PHYSICAL_ADDRESS a, SIZE_T n, ULONG p) { if (a.QuadPart == 0x15000000 || a.QuadPart == 0x15096000) { assert(n == 0x1000 && p == 0x202 && smPower); return a.QuadPart == 0x15000000 ? global : bank; }
  for (int b = 0; b < BLOCKS; b++) if (mphys[b] == a.QuadPart) { assert(p == 0x204 && n == (big(b) ? 0x2000u : 0x1000u) && !(mmaps >> b & 1)); mmaps |= 1 << b; mmapped++; return mspace[b]; }
  assert(a.QuadPart == 0x33c6000 && n == 0x4000 && p == 0x204); mapped++; return space; }
void MmUnmapIoSpace(void *p, SIZE_T n) { if (p == global || p == bank) { assert(n == 0x1000); return; }
  for (int b = 0; b < BLOCKS; b++) if (p == mspace[b]) { assert(n == (big(b) ? 0x2000u : 0x1000u) && mmaps >> b & 1); mmaps &= ~(1 << b); mmapped--; return; }
  assert(p == space && n == 0x4000); mapped--; }
static ULONG *pr(volatile ULONG *r) { size_t o = (size_t)((UCHAR *)r - space); assert(powered() && mapped && o < 0x4000 && (o & 0xfff) <= 4); return &pin[o >> 12][(o & 4) >> 2]; }
static ULONG mmu(size_t o, int b) { assert(smPower); if (b) { assert(o <= 0x64); return o == 0 ? (smActive && mode != BANK_OFF ? 0xe9 : 0xe8) : o == 0x20 ? 0x81234000 : o == 0x24 ? 0x170001 : o == 0x58 ? (mode == BANK_FAULT ? 0x402 : 0x400) : o == 0x60 ? 0xfebfe9bf : 0; }
  if (o == 0x20) return 0x7c0f3e50; if (o == 0x24) return 0x60000c57; assert((o >= 0x800 && o < 0x940) || (o >= 0xc00 && o < 0xd40)); int i = (o & 0x3ff) / 4;
  if (o < 0xc00) return i == 7 && mode != STREAM_MISSING ? 0x80001801 : i == 8 ? 0x80031804 : i == 9 ? 0x00001801 : 0x80000000 | (0x300 + i); return i == 7 ? (mode == STREAM_BYPASS ? 0x10000 : mode == STREAM_OTHER_BANK ? 0x17 : 0x16) : 0x20000; }
ULONG READ_REGISTER_ULONG(volatile ULONG *r) { UCHAR *p = (UCHAR *)r; if (inMic(r)) return micRead(r); if (p >= global && p < global + 0x1000) return mmu(p - global, 0); if (p >= bank && p < bank + 0x1000) return mmu(p - bank, 1); return *pr(r); }
void WRITE_REGISTER_ULONG(volatile ULONG *r, ULONG v) { if (inMic(r)) { micWrite(r, v); return; } if (mode == PINS_STUCK && r == (void *)(space + 0x3000)) { pr(r); return; } *pr(r) = v; }
// --- ADSP: the exact packets, written down from the Linux structures
static void feed(const void *d, SIZE_T n) { void *p = malloc(n ? n : 1); memcpy(p, d, n); g.Cfg.Rx(H, g.Cfg.Priv, &g, p, n, INTENT_SIZE); }
static void finish(void);
static void script(void);
static void is(const ULONG *p, SIZE_T n, const ULONG *w, SIZE_T k) { assert(n == k && !memcmp(p, w, k)); }
static ULONG wq[16][8], wtok[16]; static short copy[16][480]; static int wsent, sounds, fades, quiet, under, sessions; static ULONGLONG period = 100000;
static PEX_TIMER theTimer = (void *)0x99; static void (*timerFn)(PEX_TIMER, PVOID); static ULONGLONG timerAt = ~0ULL, scriptAt; static SPK_STREAM st; static short ring[2 * 1024]; static ULONG frames = 960; static KEVENT ev; static ULONGLONG filled;
PEX_TIMER ExAllocateTimer(void (*f)(PEX_TIMER, PVOID), void *c, ULONG a) { (void)c; assert(a == 4); timerFn = f; return theTimer; }
BOOLEAN ExSetTimer(PEX_TIMER t, LONGLONG d, LONGLONG p, void *x) { assert(t == theTimer && d < 0 && d >= -200000 && !p && !x); timerAt = now - d; return 0; }
ULONGLONG KeQueryInterruptTimePrecise(ULONG64 *c) { *c = now; return now; }
static short sample(ULONGLONG n) { return (short)(n * 7919 % 60001 - 30000); }
static void fill(void) { for (; filled < st.Pos / 4 + frames; filled++) { short *p = ring + filled % frames * 2; p[0] = (short)(sample(filled) + 5); p[1] = (short)(sample(filled) - 5); } }   // the Windows audio engine: always two steps ahead
// What the driver hands over must be exactly the next step of the stream, the fade in of a step, or the fade out / silence.
static void judge(const short *b) { static short last; ULONGLONG n = st.Pos / 4 - 480; int i;
  if (st.Running && st.Ticked && wsent - g.Sent != 1) { for (i = 0; i < 480 && b[i] == sample(n + i); i++) ; if (i == 480) sounds++; else { for (i = 0; i < 480; i++) assert(b[i] == (short)(sample(n + i) * i / 480) || !b[i]); fades++; } }
  else { for (i = 0; i < 480; i++) assert(abs(b[i]) <= abs(last)); quiet++; }
  last = b[479]; }
static void finish(void) { ULONG w[9] = {0}; APR_HDR *a = (void *)w; int i = played % 16; due += period; if (mode == JITTER) due += (total % 3 - 1) * 60000;
  if (!pend) { under++; return; }
  assert(smBacked && smActive && smPower && adspMap && strm && copp && routed && fmt && !freed && (hang() || reg[0] & 8)); assert(!memcmp(copy[i], pool + (0x10000 + i * 1024) / 2, 960));     // not touched while the ADSP had it
  pend--; played++; total++;
  if (mode == WRITE_SILENT && total == 300) { running = 0; return; } if (mode == GONE_IN_PLAY && total == 300) { portOn = clockOn = votes = running = strm = copp = adspMap = 0; g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); return; }
  a->Field = 0x250; a->Size = 36; a->SrcSvc = a->DstSvc = 7; a->SrcDomain = 4; a->DstDomain = 5; a->SrcPort = a->DstPort = 0x101; a->Token = wtok[mode == DONE_ORDER && total == 300 ? (i + 1) % 16 : i]; a->Opcode = 0x10d99; w[5] = wq[i][0]; w[6] = 1; w[7] = 0xb1; w[8] = mode == DONE_STATUS && total == 300 ? 9 : 0; feed(w, 36); }
// --- microphones on the ADSP side: a read request is answered 20 ms after the previous one with the next 960 frames
static int eadspMap, estrm, ecopp, erouted, efmt, erunning, epend, esent, eplayed, etotal, esessions, eunder; static long eheard, edeaf, esounds, efades; static ULONGLONG edue;
static ULONG eq[EAR_SLOTS][8], etok[EAR_SLOTS]; static short ecopy[EAR_SLOTS][960];
static SPK_STREAM cst; static UCHAR cring[7680]; static KEVENT cev; static ULONGLONG ctaken; static int cprev; static long heardL, heardR, cgaps, coverrun;
static void lose(void) { portOn = clockOn = votes = running = strm = copp = adspMap = 0; routed = fmt = 0; mclocks = mafe = mafeCfg = mrunning = mstrm = mcopp = mrouted = menc = madspMap = mpend = 0;
  eafe = eafeCfg = erunning = estrm = ecopp = erouted = efmt = eadspMap = epend = 0; bDlCfg = bDl = bDlCopp = bDlMap = bRec = bUlCfg = bUl = bUlCopp = bUlMap = bPlay = 0; g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); }
static void mdeliver(void) { ULONG w[16] = {0}; APR_HDR *a = (void *)w; int i = mdelivered % MIC_SLOTS; mdue += 200000;
  if (!mpend) { mover++; mframes += 960; return; }                          // the ADSP has no buffer: these frames are lost
  assert(smBacked && smActive && smPower && madspMap && mstrm && ((mcopp && mrouted) || (bDlCopp && bDlMap)) && menc && mafe && mclocks == 3);
  if (mode == MIC_READ_SILENT && mtotal >= 100) return;
  if (mode == MIC_GONE && mtotal == 300) { lose(); return; }
  { short *b = pool + (rdq[i][0] - 0x10000000) / 2; int dl = bDlMap && !mrouted, on = dl ? bRec : pathOn(), top = !dl && topOn(); if (dl && bRec) bDlHeard++;     // 1.4.0: the other side of the call, mono
    for (int f = 0; f < 960; f++, mframes++) { short l = on && (mdelivered || f) ? (short)(mframes * 7 % 30000 + 1) : 0; b[2 * f] = l; b[2 * f + 1] = top ? (short)-l : 0; } }
  mpend--; mdelivered++; mtotal++;
  a->Field = 0x250; a->Size = 64; a->SrcSvc = a->DstSvc = 7; a->SrcDomain = 4; a->DstDomain = 5; a->SrcPort = a->DstPort = 0x201; a->Token = rdtok[i]; a->Opcode = 0x10d9a;
  w[5] = 0; w[6] = rdq[i][0]; w[7] = 1; w[8] = 0xb2; w[9] = 3840; w[10] = 0; feed(w, 64); }
// --- earpiece on the ADSP side: one 10 ms buffer taken every 10 ms; sound is "heard" only while the whole Linux path is set up
static SPK_STREAM est; static short ering[2 * 960]; static KEVENT eev; static ULONGLONG efilled;
static short esample(ULONGLONG n) { return (short)(n * 7907 % 50001 - 25000); }
static void efill(void) { for (; efilled < est.Pos / 4 + 960; efilled++) { short *p = ering + efilled % 960 * 2; p[0] = (short)(esample(efilled) + 3); p[1] = (short)(esample(efilled) - 3); } }
static void eplay(int on) { if (on) efill(); SpkRun(&est, (BOOLEAN)on); }
// What the driver hands over: both channels the same, the next step of the stream, its fade in, silence, or the fade out.
static void ejudge(const short *b) { static short last; ULONGLONG n = est.Pos / 4 - 480; int i, nz = 0;
  for (i = 0; i < 480; i++) { assert(b[2 * i] == b[2 * i + 1]); nz |= b[2 * i]; }
  if (est.Running && est.Ticked) { for (i = 0; i < 480 && b[2 * i] == esample(n + i); i++) ; if (i == 480) esounds++; else { for (i = 0; i < 480; i++) assert(b[2 * i] == (short)(esample(n + i) * i / 480) || !b[2 * i]); efades++; } }
  else for (i = 0; i < 480; i++) assert(abs(b[2 * i]) <= abs(last));
  if (nz) last = b[958]; }
static void edeliver(void) { ULONG w[9] = {0}; APR_HDR *a = (void *)w; int i = eplayed % EAR_SLOTS, nz = 0; edue += period;
  if (!epend) { eunder++; return; }
  assert(smBacked && smActive && smPower && eadspMap && estrm && ((ecopp && erouted) || (bUlCopp && bUlMap)) && efmt && eafe && mclocks == 3);
  if (mode == EAR_WRITE_SILENT && etotal >= 100) return;
  if (mode == EAR_GONE && etotal == 300) { lose(); return; }
  assert(!memcmp(ecopy[i], pool + (EAR_AT + i * EAR_SLOT) / 2, SPK_STEP));      // not touched while the ADSP had it
  for (int f = 0; f < 960; f++) nz |= ecopy[i][f];
  if (nz) { if (bUlMap && !erouted) { if (bPlay) bUlHeard++; else bUlLost++; } else if (earOn()) eheard++; else edeaf++; }     // 1.4.0: into the call
  epend--; eplayed++; etotal++;
  a->Field = 0x250; a->Size = 36; a->SrcSvc = a->DstSvc = 7; a->SrcDomain = 4; a->DstDomain = 5; a->SrcPort = a->DstPort = 0x301; a->Token = etok[i]; a->Opcode = 0x10d99;
  w[5] = eq[i][0]; w[6] = 1; w[7] = 0xb3; w[8] = 0; feed(w, 36); }
// What Windows reads: the counter of the left channel goes on without a jump, right is minus left (top microphone) or silent.
static void heard(void) { assert(cst.Pos % 3840 == 0); if (cst.Pos - ctaken > cst.Size) { coverrun++; ctaken = cst.Pos - cst.Size; cprev = 0; }
  for (; ctaken < cst.Pos; ctaken += 4) { short *f = (short *)(cring + ctaken % cst.Size); int L = f[0], Rt = f[1];
    if (L) { if (cprev && L != (cprev - 1 + 7) % 30000 + 1) cgaps++; heardL++; } if (Rt) { assert(Rt == -L); heardR++; } cprev = L; } }
static GLINK_OPEN *lateState;
// Time passes only while the driver waits: next of ADSP clock, timer, user action, timeout.
NTSTATUS KeWaitForSingleObject(void *e, int a, int b, int c, LARGE_INTEGER *t) { KEVENT *k = e; ULONGLONG end = t ? now + (ULONGLONG)-t->QuadPart : ~0ULL; (void)a; (void)b; (void)c; assert(!g.Lock && !g.StreamLock); if (e == &g.Setup) return 0; assert(e == &g.Work);
  for (;;) { ULONGLONG n = end; if (ev.set || (mode == PAGE_RING && st.Running)) { ev.set = 0; fill(); } if (cev.set) { cev.set = 0; heard(); } if (eev.set) { eev.set = 0; efill(); } if (k->set) { k->set = 0; return 0; }
    if (running && due < n) n = due; if (mrunning && mdue < n) n = mdue; if (erunning && edue < n) n = edue; if (timerAt < n) n = timerAt; if (scriptAt < n) n = scriptAt; if (lateState && late * 10000000ULL < n) n = late * 10000000ULL; if (n > now) now = n;
    if (lateState && !notYet(P_CONNECT)) { GLINK_OPEN *x = lateState; lateState = NULL; x->State((void *)0x77, x->Priv, EV_CONNECTED); } else if (scriptAt <= now) script(); else if (running && due <= now) finish(); else if (mrunning && mdue <= now) mdeliver(); else if (erunning && edue <= now) edeliver(); else if (timerAt <= now) { timerAt = ~0ULL; timerFn(theTimer, NULL); } else { assert(t); return STATUS_TIMEOUT; } } }
static int isEar(const APR_HDR *q, const ULONG *p) { ULONG o = q->Opcode;
  return (o == 0x100ef && (p[0] & 0xffff) == 0xb030) || ((o == 0x100e5 || o == 0x100e6) && p[0] == 0xb030) || (o == 0x10d92 && p[2] == 0x10000000 + EAR_AT)
    || (o == 0x10d94 && p[0] == 0xb3) || q->DstPort == 0x301 || q->SrcPort == 0xb030 || (o == 0x10325 && (p[2] & 0xffff) == 3); }
static ULONG earTx(const APR_HDR *q, const ULONG *p, SIZE_T z, ULONG *w) { APR_HDR *a = (void *)w; ULONG err = 0, o = q->Opcode;
  { int svc = o == 0x10325 || o == 0x10326 || o == 0x10327 ? 8 : o == 0x100ef || o == 0x100e5 || o == 0x100e6 ? 4 : 7, port = svc == 7 && o != 0x10d92 && o != 0x10d94 ? 0x301 : o == 0x10326 || o == 0x10327 ? 0xb030 : 0;
    assert(q->DstSvc == svc && q->SrcPort == port && q->DstPort == (o == 0x10327 ? 7 : port)); }
  switch (o) {
  case 0x100ef: { ULONG e[16] = {0xb030 | 48 << 16, 0, 0, 0, 0x1020c, 0x102b8, 36, 1, 48000, 16, 2 | 3 << 16}; is(p, z, e, 64); assert(streamR() && mclocks == 3); if (mode == EAR_CONFIG_REFUSED) err = 2; else eafeCfg = 1; break; }
  case 0x100e5: assert(z == 4 && eafeCfg && streamR()); eafe = 1; break;
  case 0x100e6: assert(z == 4 && !ecopp && !(creg[0x300a] & 0x80)); eafe = eafeCfg = 0; break;
  case 0x10d92: { ULONG e[5] = {3 | 1 << 16, 0, 0x10000000 + EAR_AT, 1, EAR_SIZE}; is(p, z, e, 20); assert(smBacked && smActive && smPower && !eadspMap && eafe); eadspMap = 1; a->Opcode = 0x10d93; a->Size = 24; w[5] = 0xb3; break; }
  case 0x10db3: { ULONG e[4] = {0, 16 << 16, 0x10c68, 0x10da5}; is(p, z, e, 16); assert(eadspMap && !estrm); estrm = 1; esent = eplayed = epend = 0; break; }
  case 0x10326: { ULONG e[7] = {1 << 16, 0xb030, 0x10312, 2 | 16 << 16, 48000, 0x0201, 0}; is(p, z, e, 28); assert(eafe && estrm && !ecopp); ecopp = 1; a->Opcode = 0x10329; a->Size = 28; w[5] = 0; w[6] = 7; break; }
  case 0x10325: { ULONG e[4] = {0, 1, 3 | 1 << 16, 7}; is(p, z, e, 16); assert(ecopp && estrm); erouted = 1; break; }
  case 0x10d98: { ULONG e[6] = {20, 2 | 16 << 16, 48000, 1, 0x0201, 0}; is(p, z, e, 24); assert(erouted); efmt = 1; break; }
  case 0x10dab: { int i = esent % EAR_SLOTS; assert(z == 32 && efmt && p[0] == 0x10000000u + EAR_AT + i * EAR_SLOT && p[1] == 1 && p[2] == 0xb3 && p[3] == SPK_STEP && p[4] == (ULONG)esent && !p[5] && !p[6] && !p[7] && epend <= MAX_QUEUE && (q->Token >> 16) == 0x4d3a);
    memcpy(eq[i], p, 32); memcpy(ecopy[i], pool + (EAR_AT + i * EAR_SLOT) / 2, SPK_STEP); etok[i] = q->Token; esent++; epend++; if (erunning) ejudge(ecopy[i]); return ~0u; }
  case 0x10daa: { ULONG e[3] = {0}; is(p, z, e, 12); assert(epend == TARGET && efmt && earOn() && !erunning); erunning = 1; esessions++; edue = now + period; break; }
  case 0x10bcd: assert(!z && estrm && MM(B_RXM, 0x400) & 0x10); erunning = epend = erouted = efmt = estrm = 0; break;      // muted first
  case 0x10327: assert(!z && ecopp && (!estrm || bUl)); ecopp = erouted = 0; break;     // 1.4.0: under a running stream only for the bridge
  case 0x10d94: assert(z == 4 && !estrm && eadspMap && smBacked); eadspMap = 0; break;
  default: abort(); }
  return err; }
static int isMic(const APR_HDR *q, const ULONG *p) { ULONG o = q->Opcode;
  return (o == 0x100f3 && (p[8] == 0x30c || p[8] == 0x30d)) || (o == 0x100ef && (p[0] & 0xffff) == 0xb037) || ((o == 0x100e5 || o == 0x100e6) && p[0] == 0xb037) || (o == 0x10d92 && p[2] == 0x10014000)
    || (o == 0x10d94 && p[0] == 0xb2) || q->DstPort == 0x201 || q->SrcPort == 0xb037 || (o == 0x10325 && p[0] == 1); }
static ULONG micTx(const APR_HDR *q, const ULONG *p, SIZE_T z, ULONG *w) { APR_HDR *a = (void *)w; ULONG err = 0, o = q->Opcode;
  { int svc = o == 0x10325 || o == 0x10326 || o == 0x10327 ? 8 : o == 0x100f3 || o == 0x100ef || o == 0x100e5 || o == 0x100e6 ? 4 : 7, port = svc == 7 && o != 0x10d92 && o != 0x10d94 ? 0x201 : o == 0x10326 || o == 0x10327 ? 0xb037 : 0;
    assert(q->DstSvc == svc && q->SrcPort == port && q->DstPort == (o == 0x10327 ? 6 : port)); }
  switch (o) {
  case 0x100f3: { ULONG i = p[8] - 0x30c, on = p[11] != 0, e[12] = {32, 0, 0, 0, 0x1028f, 0x10290, 20, 1, 0x30c + i, on ? 19200000 : 0, 1, on}; is(p, z, e, 48); assert(votes == 3);
    if (on) { assert(!(mclocks >> i & 1)); mclocks |= 1 << i; } else { assert(!mmapped && !mafe && !eafe); mclocks &= ~(1 << i); } break; }
  case 0x100ef: { ULONG e[16] = {0xb037 | 48 << 16, 0, 0, 0, 0x1020c, 0x102b8, 36, 1, 48000, 16, 2 | 3 << 16}; is(p, z, e, 64); assert(streamOn()); if (mode == MIC_CONFIG_REFUSED) err = 2; else mafeCfg = 1; break; }
  case 0x100e5: assert(z == 4 && mclocks == 3 && mafeCfg); mafe = 1; break;
  case 0x100e6: assert(z == 4 && mafe && !mcopp); mafe = mafeCfg = 0; break;
  case 0x10d92: { ULONG e[5] = {3 | 1 << 16, 0, 0x10014000, 1, 32768}; is(p, z, e, 20); assert(smBacked && smActive && smPower && !madspMap); madspMap = 1; a->Opcode = 0x10d93; a->Size = 24; w[5] = 0xb2; break; }
  case 0x10db4: { ULONG e[5] = {0, 0, 0x10c68, 0x10da5, 16}; is(p, z, e, 20); assert(madspMap && !mstrm); mstrm = 1; rdn = mdelivered = mpend = 0; break; }
  case 0x10326: { ULONG e[7] = {2 << 16, 0xb037, 0x10312, 2 | 16 << 16, 48000, 0x0201, 0}; is(p, z, e, 28); assert(mafe && !mcopp); mcopp = 1; a->Opcode = 0x10329; a->Size = 28; w[5] = 0; w[6] = 6; break; }
  case 0x10325: { ULONG e[4] = {1, 1, 2 | 1 << 16, 6}; is(p, z, e, 16); assert(mcopp && mstrm); mrouted = 1; break; }
  case 0x10c10: { ULONG e[9] = {0x10da3, 28, 0, 20, 2 | 16 << 16, 48000, 1, 0x0201, 0}; is(p, z, e, 36); assert(mstrm && mrouted); menc = 1; break; }
  case 0x10dac: { int i = rdn % MIC_SLOTS; assert(z == 20 && menc && p[0] == 0x10014000u + i * 4096 && p[1] == 1 && p[2] == 0xb2 && p[3] == 3840 && p[4] == (ULONG)rdn && mpend < MIC_SLOTS && (q->Token >> 16) == 0x4d38);
    memcpy(rdq[i], p, 20); rdtok[i] = q->Token; rdn++; mpend++; return ~0u; }
  case 0x10daa: { ULONG e[3] = {0}; is(p, z, e, 12); assert(mpend == MIC_SLOTS && menc && mcopp && !mrunning); mrunning = 1; mdue = now + 200000; break; }
  case 0x10bcd: assert(!z && mstrm); mrunning = mpend = mrouted = menc = 0; if (mode == MIC_CLOSE_SILENT) return ~0u; mstrm = 0; break;
  case 0x10327: assert(!z && mcopp && (!mstrm || bDl || mode == MIC_CLOSE_SILENT)); mcopp = mrouted = 0; break;
  case 0x10d94: assert(z == 4 && !mstrm && madspMap && smBacked); madspMap = 0; break;
  default: abort(); }
  return err; }
// --- voice services of the ADSP (MVM 9, CVS 10, CVP 11): the exact packets of the Linux q6voice sequence, written down from q6voice.h
enum { HMVM = 368, HCVS = 300, HCVP = 256 };
static int vAccepted, vSpk, vSpkSessions; static int vMvm, vDual, vCvs, vCvp, vV2, vChan, vMedia, vCommit, vMix, vMfc, vEn, vAtt, vSmute, vStart, vDmute, vSessions, vCreates, vStops, vRefusedV3;
static int vCalAt, vCalN, vParams;   /* 1.5.0 */
static int vNames2;   /* 1.4.2: sessions made with the name of the second SIM */
static void vName(const ULONG *p, SIZE_T z) { char e[20] = "11C05000", e2[20] = "11DC5000"; assert(z == 20 && !memcmp(p, voiceCall == 2 ? e2 : e, 20)); if (voiceCall == 2) vNames2++; }
static ULONG voiceTx(const APR_HDR *q, const ULONG *p, SIZE_T z, ULONG *w) { APR_HDR *a = (void *)w; const UCHAR *b = (const UCHAR *)p; ULONG err = 0, o = q->Opcode; int svc = q->DstSvc;
  int h = svc == 9 ? HMVM : svc == 10 ? HCVS : HCVP, made = svc == 9 ? vMvm : svc == 10 ? vCvs : vCvp;
  assert(q->SrcPort == 0 && q->DstPort == (made ? h : 0) && eafe && mafe && g.EarOn && g.MicOn);
  if (vSpk && vCvp) assert(portOn && g.On && clockOn);          // 1.3.3: the loud speaker port runs under a voice path on it      // the ports run; a session is created with port 0, then addressed by its handle
  a->SrcPort = (USHORT)h;
  switch (svc * 0x1000000 + o) {
  case 9 * 0x1000000 + 0x110ff: vName(p, z); assert(!vMvm && !vCvs && !vCvp); vMvm = 1; vCreates++; break;
  case 9 * 0x1000000 + 0x11327: assert(vMvm && z == 1 && b[0] == 1 && !vDual); vDual = 1; break;
  case 10 * 0x1000000 + 0x11140: vName(p, z); assert(vDual && !vCvs); vCvs = 1; break;
  case 11 * 0x1000000 + 0x13169: case 11 * 0x1000000 + 0x112bf: {
    UCHAR e[44] = { 2, 0, 0x37, 0xb0, 0x70, 0x0f, 1, 0, 0x30, 0xb0, 0x77, 0x0f, 1, 0, 0x5e, 0x13, 1, 0, 0x7c, 0x0f, 1, 0, 0xff, 0xff };
    vSpk = b[8] == 0x16; if (vSpk) { e[8] = 0x16; e[9] = 0x10; assert(portOn && g.On); }
    vNs = b[7] == 0x10; if (vNs) { UCHAR t[4] = { 0x0a, 0x11, 0, 0x10 }, x[4] = { 0, 0x10, 0, 0x10 }; memcpy(e + 4, t, 4); memcpy(e + 10, x, 4); assert(nsReg && !nsMapped); }
    if (vNs && mode == NS_CREATE_REFUSED) { vNs = 0; a->SrcPort = 0; err = 2; break; } vCalAt = vCalN = vCal = 0;
    assert(z == 44 && !memcmp(b, e, 44) && vCvs && !vCvp);
    if (o == 0x13169) { if (mode == VOICE_V2) { vRefusedV3 = 1; a->SrcPort = 0; err = 0x0d; break; } } else assert(mode == VOICE_V2 && vRefusedV3);
    vCvp = 1; vV2 = o == 0x112bf; break; }
  case 11 * 0x1000000 + 0x1133d: { ULONG mh, sz, mod, par; ULONGLONG ad; USHORT ps, rs; memcpy(&mh, b, 4); memcpy(&ad, b + 4, 8); memcpy(&sz, b + 12, 4); memcpy(&mod, b + 16, 4); memcpy(&par, b + 20, 4); memcpy(&ps, b + 24, 2); memcpy(&rs, b + 26, 2);
    const UCHAR *d = b + 28; assert(vCvp && (!vEn || vPaused == 2) && !mh && !ad && !rs && sz == 12u + ps && z == 16 + sz);
    if (mod == 0x1316e && (par == 0x1328f || par == 0x1328e || par == 0x13290)) { int i = par == 0x1328f ? 0 : par == 0x1328e ? 1 : 2; ULONG ch = i == 1 ? vNs ? 2 : 1 : vSpk ? 1 : 2; UCHAR e[40] = { 0 }; memcpy(e, &ch, 4); e[4] = i != 1 && vSpk ? 24 : 16; e[8] = 1; if (ch == 2) e[9] = 2;
      assert(ps == 40 && !memcmp(d, e, 40) && !(vChan >> i & 1) && vChan == (1 << i) - 1); vChan |= 1 << i; if (mode == VOICE_PARAM_REFUSED && i == 1) err = 1; break; }
    if (mod == 0x1316e && (par == 0x13254 || par == 0x13253)) { int i = par == 0x13253; UCHAR e[44] = { 0x30, 0xb0, 0, 0, 2, 0, 16, 0, 0x80, 0xbb, 0, 0, 1, 2 }; if (i) { e[0] = 0x37; e[4] = vNs ? 2 : 1; e[13] = vNs ? 2 : 0; } else if (vSpk) { e[0] = 0x16; e[1] = 0x10; e[4] = 1; e[6] = 24; e[13] = 0; }
      assert(!vV2 && ps == 44 && !memcmp(d, e, 44) && vChan == 7 && !(vMedia >> i & 1) && vMedia == (1 << i) - 1); vMedia |= 1 << i; break; }
    if (mod == 0x10912 && par == 0x10342) { USHORT e[10] = { 0, 0, 2, 1, 1, 2, 1, 0x4000, 0x4000, 0 }; assert(ps == 20 && !memcmp(d, e, 20) && (vCommit || vV2) && !vMix && !vSpk); vMix = 1; break; }
    if (mod == 0x10912 && par == 0x10913) { UCHAR e[72] = { 0x80, 0xbb, 0, 0, 16, 0, 2, 0, 1, 0, 2, 0 }; assert(ps == 72 && !memcmp(d, e, 72) && vMix && !vMfc); vMfc = 1; break; }
    abort(); }
  case 11 * 0x1000000 + 0x13245: { const ULONG *c = nsCal[vSpk] + vCalAt; ULONG k = 16 + c[3];      // 1.5.0: calibration, one record per command, in the order of the data
    assert(vNs && vCommit && !vMix && (!vEn || vPaused == 2) && !vCal && vCalAt < 882 && !p[0] && !p[1] && !p[2] && p[3] == k && z == 16 + k && !memcmp(p + 4, c, k));
    vCalAt += k / 4; vCalN++; if (vCalAt == 882) vCal = 1; vParams++; if (mode == NS_CAL_SILENT && vCalN == 21) return ~0u; if (mode == NS_CAL_REFUSED || vCalN == 7 || vCalN == 41) err = 1; break; }
  case 9 * 0x1000000 + 0x1137d: assert(!z && vStart && !bRec && !bPlay); vStart = 0; vPaused = 1; break;
  case 11 * 0x1000000 + 0x1316a: { UCHAR e[18] = { 0x37, 0xb0, 0x70, 0x0f, 1, 0, 0x30, 0xb0, 0x77, 0x0f, 1, 0, 0x7c, 0x0f, 1, 0, 0xff, 0xff }; int n2 = b[5] == 0x10, sp = b[6] == 0x16;
    if (n2) { UCHAR t[4] = { 0x0a, 0x11, 0, 0x10 }, x[4] = { 0, 0x10, 0, 0x10 }; memcpy(e + 2, t, 4); memcpy(e + 8, x, 4); assert(nsReg); } if (sp) { e[6] = 0x16; e[7] = 0x10; assert(portOn && g.On); }
    assert(z == 18 && !memcmp(b, e, 18) && vPaused == 1 && vEn && vAtt && (n2 || vNs)); if (mode == NS_SWITCH_REFUSED) { err = 1; break; }
    vSpk = sp; vNs = n2; vPaused = 2; vChan = vMedia = vCommit = vMix = vMfc = vDmute = vCal = vCalAt = vCalN = 0; break; }
  case 11 * 0x1000000 + 0x13198: assert(!z && !vV2 && vMedia == 3 && !vCommit); vCommit = 1; break;
  case 11 * 0x1000000 + 0x100c6: assert(!z && (vSpk ? !vMix && !vMfc && vCommit : vMix && vMfc) && !vEn && (!vNs || vCal)); vEn = 1; break;
  case 9 * 0x1000000 + 0x1123e: { USHORT c = HCVP; assert(z == 2 && !memcmp(p, &c, 2) && vEn && !vAtt); vAtt = 1; break; }
  case 10 * 0x1000000 + 0x1138b: { USHORT e[3] = { 0, 0, 20 }; assert(z == 6 && !memcmp(p, e, 6) && vAtt && !vStart); vSmute = 1; break; }
  case 9 * 0x1000000 + 0x11190: assert(!z && vAtt && vSmute && !vStart && vPaused != 1 && vCommit | vV2 && (!vNs || vCal) && (vSpk ? !vMix : vMfc)); if (mode == VOICE_START_REFUSED) { err = 1; break; } vStart = 1; vNsSessions += vNs; if (vPaused) { vPaused = 0; vSwitches++; break; } vSessions++; vSpkSessions += vSpk; break;
  case 11 * 0x1000000 + 0x1138b: { USHORT e[3] = { (USHORT)(vDmute ? 1 : 0), 0, 20 }; assert(z == 6 && !memcmp(p, e, 6) && vStart && vDmute == (vDmute ? 1 : 0)); vDmute |= vDmute ? 2 : 1; break; }
  case 9 * 0x1000000 + 0x11192: assert(!z && (vStart || vPaused) && !bRec && !bPlay && !bDlMap && !bUlMap); vStart = 0; vStops++; break;     // 1.4.0: the bridge goes first
  case 10 * 0x1000000 + 0x112be: { UCHAR e[14] = { 0x79, 0x0f, 1, 0, 0x78, 0x0f, 1, 0, 0xff, 0xff, 0x7a, 0x0f, 1, 0 };     // packed vss_irecord_cmd_start_t
    assert(z == 14 && !memcmp(b, e, 14) && vStart && !vSpk && bDlMap && !bRec); bRec = 1; bOns++; break; }
  case 10 * 0x1000000 + 0x11237: assert(!z && bRec && !bPlay); bRec = 0; break;
  case 10 * 0x1000000 + 0x112bd: { USHORT e = 0x8005; /* 1.4.1: the pseudo port by name */ assert(z == 2 && !memcmp(b, &e, 2) && vStart && bRec && bUlMap && !bPlay); if (mode == VOICE_BRIDGE_REFUSED) { err = 1; break; } bPlay = 1; break; }
  case 10 * 0x1000000 + 0x11239: assert(!z && bPlay); bPlay = 0; break;
  case 9 * 0x1000000 + 0x1123f: { USHORT c = HCVP; assert(z == 2 && !memcmp(p, &c, 2) && vAtt && !vStart); vAtt = 0; break; }
  case 11 * 0x1000000 + 0x110e1: assert(!z && vEn && !vAtt); vEn = 0; break;
  case 11 * 0x1000000 + 0x1003c: assert(!z && vCvp && !vEn && !vAtt); vSpk = vNs = vCal = vPaused = 0; vCvp = vChan = vMedia = vCommit = vMix = vMfc = vDmute = vV2 = 0; vRefusedV3 = 0; break;
  case 10 * 0x1000000 + 0x1003c: assert(!z && vCvs && !vCvp); vCvs = vSmute = 0; break;
  case 9 * 0x1000000 + 0x1003c: assert(!z && vMvm && !vCvs && !vCvp && !vAtt && !vStart); vMvm = vDual = 0; break;
  default: abort(); }
  return err; }
static int vSpkNow(void) { return vSpk; }
static int voiceGone(void) { return !vMvm && !vCvs && !vCvp && !vStart && !vAtt && !vEn; }
// --- 1.4.0 headset bridge: AFE pseudo ports VOICE_RECORD_RX 0x8003 / VOICE_PLAYBACK_TX 0x8005, their ADM copps (ids 9 and 10) and the matrix
static int voiceCreated(void) { return vCvp; }
static int isBridge(const APR_HDR *q, const ULONG *p) { ULONG o = q->Opcode, port = o == 0x100ef ? p[0] & 0xffff : o == 0x100e5 || o == 0x100e6 ? p[0] : q->SrcPort;
  return port == 0x8003 || port == 0x8005 || (o == 0x10325 && ((p[3] & 0xffff) == 9 || (p[3] & 0xffff) == 10)); }
static ULONG bridgeTx(const APR_HDR *q, const ULONG *p, SIZE_T z, ULONG *w) { APR_HDR *a = (void *)w; ULONG o = q->Opcode;
  switch (o) {
  case 0x100ef: { int u = (p[0] & 0xffff) == 0x8005; ULONG e[16] = { (u ? 0x8005 : 0x8003) | 48 << 16, 0, 0, 0, 0x1020c, 0x10219, 36, 1, 16 | 1 << 16, 1 << 16, 48000 };
    assert(q->DstSvc == 4 && !q->SrcPort && !q->DstPort); is(p, z, e, 64); assert(vStart && !vSpk && (u ? !bUl && bRec : !bDl)); if (u) bUlCfg = 1; else bDlCfg = 1; break; }
  case 0x100e5: { int u = p[0] == 0x8005; assert(q->DstSvc == 4 && !q->SrcPort && z == 4 && (u ? bUlCfg && !bUl : bDlCfg && !bDl)); if (u) bUl = 1; else bDl = 1; break; }
  case 0x100e6: { int u = p[0] == 0x8005; assert(q->DstSvc == 4 && !q->SrcPort && z == 4 && (u ? bUl && !bUlCopp : bDl && !bDlCopp && !bUl)); if (u) bUl = bUlCfg = 0; else bDl = bDlCfg = 0; break; }
  case 0x10326: { int u = q->SrcPort == 0x8005; ULONG e[7] = { (u ? 1u : 2u) << 16, u ? 0x8005 : 0x8003, 0x10312, 1 | 16 << 16, 48000, 1, 0 };
    assert(q->DstSvc == 8 && q->DstPort == q->SrcPort); is(p, z, e, 28); assert(u ? bUl && !bUlCopp && !ecopp : bDl && !bDlCopp && !mcopp);
    if (u) bUlCopp = 1; else bDlCopp = 1; a->Opcode = 0x10329; a->Size = 28; w[5] = 0; w[6] = u ? 10 : 9; break; }
  case 0x10325: { int u = (p[3] & 0xffff) == 10; ULONG e[4] = { u ? 0 : 1, 1, (u ? 3 : 2) | 1 << 16, u ? 10 : 9 };
    assert(q->DstSvc == 8 && !q->SrcPort && !q->DstPort); is(p, z, e, 16); assert(u ? bUlCopp && estrm && !erouted : bDlCopp && mstrm && !mrouted); if (u) bUlMap = 1; else bDlMap = 1; break; }
  case 0x10327: { int u = q->SrcPort == 0x8005; assert(!z && q->DstSvc == 8 && q->DstPort == (u ? 10 : 9) && (u ? bUlCopp && !bPlay : bDlCopp && !bRec && !bUlCopp)); if (u) bUlCopp = bUlMap = 0; else bDlCopp = bDlMap = 0; break; }
  default: abort(); }
  return 0; }
static LONG fTx(void *h, void *pp, const void *d, SIZE_T n, ULONG o) { const APR_HDR *q = d; const ULONG *p = (const ULONG *)d + 5; SIZE_T z = n - 20; ULONG w[16] = {0}; APR_HDR *a = (void *)w; ULONG err = 0;
  assert(h == H && pp && o == 1 && !closed && q->Field == 0x250 && q->Size == n && q->SrcDomain == 5 && q->DstDomain == 4 && q->SrcSvc == q->DstSvc);
  if (q->Opcode == 0x100e6 && !isBridge(q, p)) assert(voiceGone() || (p[0] == 0x1016 && vStart && !vSpk));   // 1.5.0: the loud speaker after the voice has moved to the earpiece
         // no port stops under a running voice path (1.4.0: the pseudo ports may)
  if (q->DstSvc >= 9 && q->DstSvc <= 11) { g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); a->Field = 0x150; a->SrcSvc = a->DstSvc = q->DstSvc; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = APR_BASIC_RSP; a->Size = 28; w[5] = q->Opcode;
    if (mode == VOICE_ACCEPTED || mode == NS_ACCEPTED) { ULONG x[16]; APR_HDR *c = (void *)x; memcpy(x, w, sizeof x); c->Opcode = 0x100be; c->Size = 24; c->SrcPort = 0; feed(x, c->Size); vAccepted++; }   // like the phone: "accepted" first, from port 0
    err = voiceTx(q, p, z, w); if (err == ~0u) return 0; w[6] = err; feed(w, a->Size); return 0; }
  if (isBridge(q, p)) { g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); a->Field = 0x150; a->SrcSvc = a->DstSvc = q->DstSvc; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = APR_BASIC_RSP; a->Size = 28; w[5] = q->Opcode;
    err = bridgeTx(q, p, z, w); if (a->Opcode == APR_BASIC_RSP) w[6] = err; feed(w, a->Size); return 0; }
  if (isEar(q, p)) { g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); a->Field = 0x150; a->SrcSvc = a->DstSvc = q->DstSvc; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = APR_BASIC_RSP; a->Size = 28; w[5] = q->Opcode;
    err = earTx(q, p, z, w); if (err == ~0u) return 0; if (a->Opcode == APR_BASIC_RSP) w[6] = err; feed(w, a->Size); return 0; }
  if (isMic(q, p)) { g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); a->Field = 0x150; a->SrcSvc = a->DstSvc = q->DstSvc; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = APR_BASIC_RSP; a->Size = 28; w[5] = q->Opcode;
    err = micTx(q, p, z, w); if (err == ~0u) return 0; if (a->Opcode == APR_BASIC_RSP) w[6] = err; feed(w, a->Size); return 0; }
  { int o2 = q->Opcode, svc = o2 == 0x1290c || (o2 >= 0x12923 && o2 <= 0x12926) ? 3 : o2 >= 0x10325 && o2 <= 0x10327 ? 8 : o2 >= 0x10bcd && o2 <= 0x10db3 ? 7 : 4, port = svc == 7 && o2 != 0x10d92 && o2 != 0x10d94 ? 0x101 : o2 == 0x10326 || o2 == 0x10327 ? 0x1016 : 0; assert(q->DstSvc == svc && q->SrcPort == port && q->DstPort == (o2 == 0x10327 ? 5 : port)); }
  g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); a->Field = 0x150; a->SrcSvc = a->DstSvc = q->DstSvc; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = APR_BASIC_RSP; a->Size = 28; w[5] = q->Opcode;
  switch (q->Opcode) {
  case 0x12924: { ULONG e[5] = {3 | 1 << 16, 0, 0x10000000 + NS_AT, 1, NS_SIZE}; is(p, z, e, 20); assert(mode >= NS_OK && smBacked && smActive && smPower && !nsMapped && !nsReg && nsGuard == 1 && !voiceCreated()); if (mode == NS_MAP_REFUSED) { err = 1; break; }
    assert(!memcmp((UCHAR *)pool + NS_AT, nsTopo, sizeof nsTopo)); nsMapped = 1; a->Opcode = 0x12925; a->Size = 24; w[5] = 0xb7; break; }
  case 0x12923: { ULONG e[4] = {0x10000000 + NS_AT, 1, 0xb7, 4628}; is(p, z, e, 16); assert(nsMapped && !nsReg); if (mode == NS_REG_SILENT) return 0; if (mode == NS_REG_REFUSED) { err = 2; break; } nsReg = 1; nsRegs++; break; }
  case 0x12926: assert(z == 4 && p[0] == 0xb7 && nsMapped); nsMapped = 0; break;
  case 0x1290c: assert(!z); a->Opcode = 0x1290d; a->Size = 24; w[5] = mode == ADSP_NOT_READY || notYet(P_STATE) ? 0 : 5; break;
  case 0x100f4: { int i = p[0] - 3; assert(z == 12 && (i == 0 || i == 1) && !memcmp(p + 1, "LPASS_H", 8)); if (mode == VOTE_SILENT) return 0; if (mode == VOTE1_REFUSED + i) { err = 0x16; break; } votes |= 1 << i; a->Opcode = 0x100f5; a->Size = 24; w[5] = 0x900 + i; break; }
  case 0x100f6: { ULONG i = p[0] - 3; assert(z == 8 && i < 2 && p[1] == 0x900 + i && votes >> i & 1 && !portOn && !clockOn && !mapped && !mclocks && !mafe && !mmapped && !mcopp && !eafe && !ecopp && !bDl && !bUl && !bDlCopp && !bUlCopp); for (int k = 0; k < 4; k++) assert(pin[k][0] == pin0[k]); votes &= ~(1 << i); break; }
  case 0x100f3: { ULONG on = p[9] != 0, e[12] = {32, 0, 0, 0, 0x1028f, 0x10290, 20, 1, 0x10b, on ? 3072000 : 0, 1, on}; is(p, z, e, 48); assert(votes == 3); if (on && mode == CLOCK_REFUSED) err = 1; else clockOn = on; break; }
  case 0x100ef: { ULONG e[16] = {0x1016 | 48 << 16, 0, 0, 0, 0x1020c, 0x1020d, 36, 1, 24 | 2 << 16, 0 | 1 << 16, 48000}; is(p, z, e, 64); if (mode == CONFIG_REFUSED) err = 2; break; }
  case 0x100e5: { ULONG e = 0x1016; is(p, z, &e, 4); assert(clockOn); if (mode == START_REFUSED) err = 9; else portOn = 1; break; }
  case 0x100e6: { ULONG e = 0x1016; is(p, z, &e, 4); if (mode == STOP_REFUSED) err = 5; portOn = 0; break; }
  case 0x10d92: { ULONG e[5] = {3 | 1 << 16, 0, 0x10010000, 1, 16384}; is(p, z, e, 20); assert(smBacked && smActive && smPower); if (mode == MAP_SILENT) { adspMap = 1; return 0; } if (mode == MAP_REFUSED) { err = 1; break; } adspMap = 1; a->Opcode = 0x10d93; a->Size = 24; w[5] = 0xb1; break; }
  case 0x10db3: { ULONG e[4] = {0, 16 << 16, 0x10c68, 0x10da5}; is(p, z, e, 16); if (mode == OPENW_REFUSED) { err = 1; break; } strm = 1; if (mode == OPENW_SILENT) return 0; break; }
  case 0x10326: { ULONG e[7] = {1 << 16, 0x1016, 0x10312, 1 | 24 << 16, 48000, 3, 0}; is(p, z, e, 28); assert(portOn); if (mode == COPP_REFUSED) { err = 4; break; } a->Opcode = 0x10329; a->Size = 28; w[5] = mode == COPP_BAD ? 2 : 0; w[6] = mode == COPP_BAD ? 0xff : 5; if (mode != COPP_BAD) copp = 1; break; }
  case 0x10325: { ULONG e[4] = {0, 1, 1 | 1 << 16, 5}; is(p, z, e, 16); assert(copp && strm); if (mode == ROUTE_REFUSED) err = 1; else routed = 1; break; }
  case 0x10d98: { ULONG e[6] = {20, 1 | 16 << 16, 48000, 1, 3, 0}; is(p, z, e, 24); assert(strm && routed); if (mode == FORMAT_REFUSED) err = 1; else fmt = 1; break; }
  case 0x10dab: { int i = wsent % 16; assert(z == 32 && fmt && p[0] == 0x10010000u + i * 1024 && p[1] == 1 && p[2] == 0xb1 && p[3] == 960 && p[4] == (ULONG)wsent && !p[5] && !p[6] && !p[7] && pend < 12 && (hang() || reg[0] & 8));
    { static int once; if (mode == WRITE_REFUSED && total >= 300 && !once) { once = 1; wsent++; err = 7; break; } } memcpy(wq[i], p, 32); memcpy(copy[i], pool + (0x10000 + i * 1024) / 2, 960); wtok[i] = q->Token; wsent++; pend++; if (running) judge(copy[i]); return 0; }
  case 0x10daa: { ULONG e[3] = {0}; is(p, z, e, 12); assert(pend == 6); if (mode == RUN_REFUSED) { err = 1; break; } running = 1; sessions++; due = now + period; break; }
  case 0x10bcd: assert(!z && strm && (hang() || !(reg[0] & 8))); running = pend = wsent = played = routed = fmt = 0; if (mode == CLOSE_SILENT) return 0; strm = 0; break;
  case 0x10327: assert(!z && copp); copp = 0; break;
  case 0x10d94: { ULONG e = 0xb1; is(p, z, &e, 4); assert(!strm && smBacked); if (mode == UNMAP_SILENT) return 0; adspMap = 0; break; }
  default: abort(); }
  if (a->Opcode == APR_BASIC_RSP) w[6] = err;
  if (mode == STRAY_PACKETS) { ULONG s[8]; for (int i = 0; i < 25; i++) feed("\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", (SIZE_T)i % 24 + 1); memcpy(s, w, 32); ((APR_HDR *)s)->Token = 0; s[6] = 77; feed(s, 28); }
  feed(w, a->Size); if (mode == STRAY_PACKETS) { w[6] = 99; a->Token ^= 1; feed(w, 28); } return 0; }
static LONG fOpen(GLINK_OPEN *c, void **h) { assert(!strcmp(c->RemoteSs, "lpass") && !strcmp(c->Name, "apr_audio_svc") && c->State && c->IntentTimeoutMs); if (mode == OPEN_FAIL || notYet(P_OPEN)) return -4; if (notYet(P_CONNECT)) lateState = c; else if (mode != NO_CONNECT) c->State(H, c->Priv, EV_CONNECTED); *h = H; return 0; }
static LONG fClose(void *h) { assert(h == H && !closed); closed = 1; return 0; }
static LONG fQ(void *h, void *p, SIZE_T n) { assert(h == H && p && n && !g.Lock); return 0; }
static LONG fDone(void *h, const void *p, BOOLEAN r) { (void)r; assert(h == H && !closed); free((void *)p); return 0; }
NTSTATUS IoGetDeviceInterfaces(const GUID *gu, void *p, ULONG f, PWSTR *l) { (void)p; (void)f; assert(gu->a == 0xf9d15453 || gu->a == 0x36079ae4); *l = mode == (gu->a == 0xf9d15453 ? NO_GLINK : NO_SMMU) ? L"" : L"dev"; return 0; }
NTSTATUS IoGetDeviceObjectPointer(UNICODE_STRING *n, ACCESS_MASK a, PFILE_OBJECT *f, PDEVICE_OBJECT *d) { static int x; (void)n; (void)a; *f = *d = &x; return 0; }
// --- system MMU: order of calls and state. Function addresses cannot be controlled on the host, so the check table is filled from them.
static void ctx(void *c) { assert(c == (void *)0x55 && !g.Lock); }
static LONG sBanks(void *c, ULONG k, SMMU_BANKS *o) { ctx(c); assert(k == 7); memset(o, 0, sizeof *o); o->Count = 3; for (int i = 0; i < 3; i++) { o->E[i].Bank = (UCHAR)(22 + i + (mode == OTHER_BANK)); o->E[i].Handle = (void *)(uintptr_t)(0x1000 + i); o->E[i].Type = 4; } return 0; }
static void *sCreate(ULONGLONG b, ULONGLONG n, ULONG f) { assert(smPower && b == 0x10000000 && n == 0x10000000 && !f); if (mode == SPACE_FAIL) return NULL; smSpace = 1; return &smSpace; }
static void *sAssoc(void *s, void *b, ULONG f) { assert(s == &smSpace && smSpace && b == (void *)0x1000 && !f); if (mode == ASSOC_BUSY) return NULL; smAssoc = 1; return &smAssoc; }
static LONG sAct(void *a) { assert(a == &smAssoc && smAssoc && smPower); if (mode == ACTIVATE_FAIL) return (LONG)0xC0000001; smActive = 1; return 0; }
static void *sRes(void *s, ULONGLONG n, ULONG al, ULONG f) { assert(s == &smSpace && smAssoc && n == TOTAL_SIZE && al == 2 && f == 0x1e1); if (mode == RANGE_FAIL) return NULL; smRange = 1; return &smRange; }
static LONG sBack(void *r, PMDL m) { assert(r == &smRange && smRange && m == &mdlObj && pages && smPower); if (mode == BACK_FAIL) return (LONG)0xC0000001; smBacked = 1; return 0; }
static ULONGLONG sAddr(void *r) { assert(r == &smRange && smBacked); return mode == BAD_ADDRESS ? 1 : 0x10000000; }
static LONG sUnback(void *r) { assert(r == &smRange && smBacked && !adspMap && !strm && !madspMap && !mstrm && !eadspMap && !estrm && smPower); if (mode == UNBACK_FAIL) return (LONG)0xC0000001; smBacked = 0; return 0; }
static LONG sUnres(void *r) { assert(r == &smRange && smRange && !smBacked); smRange = 0; return 0; }
static LONG sDeact(void *a) { assert(a == &smAssoc && smActive && !smRange && smPower); smActive = 0; return 0; }
static LONG sDeassoc(void *a) { assert(a == &smAssoc && smAssoc && !smActive); smAssoc = 0; return 0; }
static LONG sFree(void *s) { assert(s == &smSpace && smSpace && !smAssoc && !smRange); smSpace = 0; return 0; }
static BOOLEAN sIommu(void) { return mode == IOMMU_MODE; }
static LONG sPower(void *c, BOOLEAN on, ULONG k) { ctx(c); assert(k == 7 && smPower == !on && (on || !smSpace)); smPower = on; return 0; }
void __dsb(int x) { (void)x; }
PMDL MmAllocatePagesForMdlEx(PHYSICAL_ADDRESS l, PHYSICAL_ADDRESS hi, PHYSICAL_ADDRESS s, SIZE_T n, int c, ULONG f) { assert(!l.QuadPart && hi.QuadPart == 0x400000000 && !s.QuadPart && n == TOTAL_SIZE && c == 2 && f == 0x14); if (mode == NO_PAGES) return NULL; assert(!pages); pages = 1; pool = malloc(n); memset(pool, 0xcc, n); return &mdlObj; }
void *MmMapLockedPagesSpecifyCache(PMDL m, int a, int c, void *b, ULONG x, ULONG p) { assert(m == &mdlObj && !a && c == 2 && !b && !x && p == 0x40000020); return pool; }
void ExFreePool(void *p) { assert(p != &mdlObj); }
// The driver checks the distances between the functions, so they get jump stubs at the real distances (x86-64 host).
static void fillSmmu(SMMU_DDI *a) { static const struct { int off, rva; void *f; } T[] = { {0x30, 0x366d0, sBanks}, {0x50, 0x368b0, sCreate}, {0x58, 0x369f0, sFree}, {0x68, 0x36c60, sRes}, {0x78, 0x36f00, sUnres}, {0x90, 0x372a0, sBack}, {0x98, 0x37520, sUnback},
    {0xa0, 0x37650, sAssoc}, {0xa8, 0x37790, sDeassoc}, {0xb0, 0x378c0, sAct}, {0xb8, 0x379f0, sDeact}, {0xc0, 0x37b20, sAddr}, {0x180, 0x39690, sIommu}, {0x198, 0x36590, sPower} };
  UCHAR *m = mmap(NULL, 0x40000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); assert(m != MAP_FAILED); a->Hdr.Size = 0x1A0; a->Hdr.Context = (void *)0x55;
  for (unsigned k = 0; k < sizeof T / sizeof *T; k++) { UCHAR *p = m + T[k].rva + (mode == OTHER_SMMU && T[k].off == 0x90 ? 16 : 0); p[0] = 0x48; p[1] = 0xb8; memcpy(p + 2, &T[k].f, 8); p[10] = 0xff; p[11] = 0xe0; *(void **)((UCHAR *)a + T[k].off) = p; } }
NTSTATUS IoCallDriver(PDEVICE_OBJECT d, PIRP i) { GLINK_DDI *a = (void *)i->s.Parameters.QueryInterface.Interface; void **f = &a->LinkRegister; (void)d; assert(i->IoStatus.Status == STATUS_NOT_SUPPORTED && i->s.MinorFunction == 8); if (i->s.Parameters.QueryInterface.InterfaceType->a == 0xc178bd17) { assert(i->s.Parameters.QueryInterface.Size == 0x1A0 && i->s.Parameters.QueryInterface.Version == 2); fillSmmu((void *)a); return 0; } a->Hdr.Size = 0xC0; for (int k = 0; k < 20; k++) f[k] = (void *)fTx; a->Open = fOpen; a->Close = fClose; a->Tx = fTx; a->QueueRxIntent = fQ; a->RxDone = fDone; return 0; }
static void (*thread)(void *);
NTSTATUS PsCreateSystemThread(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, void *p, void *c, void (*fn)(void *), void *x) { (void)a; (void)o; (void)p; (void)c; (void)x; assert(!thread); *h = H; thread = fn; return 0; }

static int keeps(void) { return mode == EAR_GONE || mode == MIC_GONE || mode == MIC_CLOSE_SILENT || mode == GONE_IN_PLAY || mode == MAP_SILENT || mode == CLOSE_SILENT || mode == UNMAP_SILENT || mode == UNBACK_FAIL; }
static void off(void)                           // everything must be switched off and given back
{
    assert(!g.On && !votes && !portOn && !clockOn && !mapped && !copp && g.Head == g.Tail && maxGain <= 195);
    if (mode != GONE_IN_PLAY) for (int i = 0; i < 4; i++) assert(pin[i][0] == pin0[i]);
    if (kept) assert(keeps() && pages && smBacked && smActive && smPower);
    else assert(!smPower && !smSpace && !smAssoc && !smActive && !smRange && !smBacked && !adspMap && !strm);
    if (!hang()) assert((reg[0] & 9) == 1);
}
static void play(int on) { if (on) fill(); SpkRun(&st, (BOOLEAN)on); }
static int good(void) { return mode == OK || mode == AMP_SECOND_TRY || mode == STRAY_PACKETS || mode == STOP_REFUSED || (mode >= FAST_CLOCK && mode < MIC_OK); }
static int micGood(void) { return mode == MIC_OK || mode == MIC_WITH_SPEAKER || mode == MIC_TOP_STUCK; }
static void moff(void)                          // microphones off: ADSP side closed, registers as before, clocks off
{
    assert(!g.MicOn && !mclocks && !mafe && !mmapped && !mmaps && !mcopp && !mrouted && !menc && !mrunning && !mpend);
    if (mode != MIC_CLOSE_SILENT && mode != MIC_GONE) assert(!mstrm && !madspMap);
    if (mode != MIC_GONE && mode != EAR_GONE) same();
}
static int earGood(void) { return mode == EAR_OK || mode == EAR_WITH_MIC; }
static void eoff(void)                          // earpiece off: ADSP side closed, PA off
{
    assert(!g.EarOn && !eafe && !eafeCfg && !ecopp && !erunning && !epend);
    if (mode != EAR_GONE) assert(!estrm && !eadspMap && !(creg[0x300a] & 0x80));      // without the ADSP the codec has no power: nothing can be written
}
static void coff(void)                          // codec part off too: RX device channels off, nothing mapped
{
    assert(!cx.On && !mmapped && !mmaps && !mclocks);
    if (mode != EAR_GONE) { same(); assert(!rreg[0x120] && !rreg[0x130] && !rreg[0x220] && !rreg[0x230] && !(creg[0x3008] & 0xc1) && !(creg[0x3409] & 1)); }
}
static ULONGLONG pos0, t0;
static void mark(void) { ULONGLONG x; t0 = now; pos0 = SpkPosition(&st, &x); }
static void speed(void) { ULONGLONG x, p = SpkPosition(&st, &x) - pos0, want = (now - t0) * 192000 / 10000000; LONGLONG d = (LONGLONG)(p - want); assert(x >= SpkPosition(&st, &x)); if (d < 0) d = -d; assert((ULONGLONG)d < want / 50 + 192000 * (good() ? 1 : 20)); }      // the stream goes on without hardware; it only waits while a failing start is tried, three times at most
// The life of the device: seconds since the start of Windows, what happens then.
static void micScript(void);
static void earScript(void);
static void voiceScript(void);
static void lateScript(void);
static void script(void)
{
    static int n; int hw = mode != GUARD_SET;
    if (late) { lateScript(); return; }
    if (mode >= VOICE_OK) { voiceScript(); return; }
    if (mode >= EAR_OK) { earScript(); return; }
    if (mode >= MIC_OK) { micScript(); return; }
    static const int at[] = { 100, 110, 179, 200, 201, 202, 215, 216, 217, 222, 230, 260, 262, 300, 360, 370, 380 };
    assert(now >= AT(at[n]));
    switch (n) {
    case 0: SpkWant(TRUE); assert(SpkAttach(&st)); { SPK_STREAM other = { 0 }; assert(!SpkAttach(&other)); } assert(SpkEvent(&st, &ev, TRUE)); play(1); mark(); break;
    case 1: case 2: speed(); assert(!i2c && !smPower && !votes && !g.Handle); break;            // not in the first three minutes
    case 3: speed(); if (good() && hw) assert(g.On && sounds > 1500 && !guard && g.Proven); break;
    case 4: play(0); { ULONGLONG x, p = SpkPosition(&st, &x); assert(p == x); pos0 = p; } break;
    case 5: { ULONGLONG x; assert(SpkPosition(&st, &x) == pos0); play(1); mark(); break; }      // pause keeps the position
    case 6: speed(); play(0); SpkReset(&st); filled = 0; SpkWant(FALSE); break;
    case 7: if (good() && hw) assert(g.On); break;                                              // stays on for two seconds
    case 8: SpkWant(TRUE); play(1); mark(); break;                                              // off and on again
    case 9: speed(); play(0); SpkWant(FALSE); break;
    case 10: off(); SpkWant(TRUE); play(1); mark(); break;
    case 11: speed(); KeClearEvent(&g.Asleep); g.Sleep = 1; KeSetEvent(&g.Work, 0, 0); break;   // sleep in the middle of playback
    case 12: assert(g.Asleep.set); off(); g.Sleep = 0; KeSetEvent(&g.Work, 0, 0); break;
    case 13: if (good() && hw) assert(g.On && sessions >= 3); speed(); break;
    case 14: SpkDetach(&st); SpkWant(FALSE); break;
    case 15: off(); break;
    case 16: longjmp(thread_end, 1);
    }
    n++; scriptAt = AT(at[n]);
}
static void capture(int on) { if (on) { ctaken = cst.Pos; cprev = 0; } SpkRun(&cst, (BOOLEAN)on); }
// The microphones alone, or together with the speaker (MIC_WITH_SPEAKER): the parts switch on and off independently and share the base.
static void micScript(void)
{
    static int n; int sp = mode == MIC_WITH_SPEAKER, ok = micGood(); static long l0;
    static const int at[] = { 100, 179, 200, 201, 202, 204, 206, 210, 215, 216, 220, 230, 233, 240 };
    assert(now >= AT(at[n]));
    switch (n) {
    case 0: MicWant(TRUE); assert(SpkAttach(&cst)); { SPK_STREAM other = { 0 }; other.Capture = TRUE; assert(!SpkAttach(&other)); } assert(SpkEvent(&cst, &cev, TRUE)); capture(1);
        if (sp) { SpkWant(TRUE); assert(SpkAttach(&st)); assert(SpkEvent(&st, &ev, TRUE)); play(1); mark(); } break;
    case 1: assert(!smPower && !votes && !g.Handle && !mmapped && micStart < 0); if (sp) speed(); break;     // not in the first three minutes
    case 2: { ULONGLONG x; assert(SpkPosition(&cst, &x) == cst.Pos && x == cst.Pos); }
        if (ok) { assert(g.MicOn && g.MicProven && !micGuard && heardL > 800000 && !micStart); if (mode == MIC_TOP_STUCK) assert(!heardR); else assert(heardR > 800000 && !micTop); }
        if (sp) { speed(); assert(g.On && sounds > 1500); } break;
    case 3: l0 = heardL; capture(0); MicWant(FALSE); break;
    case 4: assert(heardL == l0); if (ok) assert(g.MicOn); break;                                   // stays on for two seconds
    case 5: if (mode == MIC_CLOSE_SILENT) break;                                                    // still waiting for the answer to the close
        assert(!g.MicOn); if (sp) { assert(g.On && votes == 3); speed(); } else { assert(!votes); moff(); } if (ok) moff(); break;
    case 6: MicWant(TRUE); capture(1); break;
    case 7: if (ok) assert(g.MicOn && heardL > l0 + 150000); KeClearEvent(&g.Asleep); g.Sleep = 1; KeSetEvent(&g.Work, 0, 0); break;   // sleep while recording
    case 8: assert(g.Asleep.set && !g.On); moff(); off(); g.Sleep = 0; KeSetEvent(&g.Work, 0, 0); if (sp) mark(); break;
    case 9: if (sp) { if (ok) assert(g.On && g.MicOn); speed(); play(0); SpkWant(FALSE); } break;
    case 10: if (ok) assert(g.MicOn && votes == 3 && smPower); if (sp) assert(!g.On); break;      // the speaker went off, the microphones and the base stay
    case 11: l0 = heardL; break;
    case 12: if (ok) assert(heardL > l0 + 100000); SpkDetach(&cst); MicWant(FALSE); if (sp) SpkDetach(&st); break;
    case 13: moff(); off(); longjmp(thread_end, 1);
    }
    n++; scriptAt = AT(at[n]);
}
// The earpiece alone, or together with microphones and speaker (EAR_WITH_MIC): the microphones go off while the earpiece plays on,
// the earpiece goes off and on while the microphones keep the codec part.
static void earScript(void)
{
    static int n; int all = mode == EAR_WITH_MIC, ok = earGood(); static long e0;
    static const int at[] = { 100, 179, 200, 201, 202, 204, 206, 210, 215, 216, 220, 230, 233, 240 };
    assert(now >= AT(at[n]));
    switch (n) {
    case 0: EarWant(TRUE); assert(SpkAttach(&est)); { SPK_STREAM other = { 0 }; other.Ear = TRUE; assert(!SpkAttach(&other)); } assert(SpkEvent(&est, &eev, TRUE)); eplay(1);
        if (all) { MicWant(TRUE); assert(SpkAttach(&cst)); assert(SpkEvent(&cst, &cev, TRUE)); capture(1); SpkWant(TRUE); assert(SpkAttach(&st)); assert(SpkEvent(&st, &ev, TRUE)); play(1); mark(); } break;
    case 1: assert(!smPower && !votes && !g.Handle && !mmapped && earStart < 0); break;            // not in the first three minutes
    case 2: if (ok) assert(g.EarOn && g.EarProven && !earGuard && eheard > 1500 && !earStart && paOnces == 1);
        if (all) { assert(g.On && g.MicOn && sounds > 1500 && heardL > 800000 && heardR > 800000); speed(); } break;
    case 3: e0 = eheard; eplay(0); EarWant(FALSE); break;
    case 4: if (ok) assert(g.EarOn); break;                                                         // stays on for two seconds
    case 5: assert(!g.EarOn); eoff(); if (all) assert(g.On && g.MicOn && cx.On && votes == 3); else { assert(!votes); moff(); coff(); } break;
    case 6: EarWant(TRUE); eplay(1); break;
    case 7: if (ok) assert(g.EarOn && eheard > e0 + 300); KeClearEvent(&g.Asleep); g.Sleep = 1; KeSetEvent(&g.Work, 0, 0); break;   // sleep while playing
    case 8: assert(g.Asleep.set && !g.On && !g.EarOn && !g.MicOn); eoff(); moff(); coff(); off(); g.Sleep = 0; KeSetEvent(&g.Work, 0, 0); break;
    case 9: if (all) { if (ok) assert(g.EarOn && g.MicOn && g.On); capture(0); MicWant(FALSE); } break;
    case 10: if (ok) assert(g.EarOn && cx.On && votes == 3 && smPower); if (all) assert(!g.MicOn && g.On); break;   // the microphones went off, the codec part stays
    case 11: e0 = eheard; break;
    case 12: if (ok) assert(eheard > e0 + 250); SpkDetach(&est); EarWant(FALSE); if (all) { SpkDetach(&cst); SpkDetach(&st); SpkWant(FALSE); } break;
    case 13: eoff(); moff(); coff(); off(); longjmp(thread_end, 1);
    }
    n++; scriptAt = AT(at[n]);
}

// A modem call (1.3.0): VoiceCall = 1 keeps microphones and earpiece on and starts the voice path; 0 stops it, the parts go off 2 s later.
// VOICE_WITH_ALL: speaker, earpiece and microphones are used by Windows at the same time. Refused steps: torn down, three tries per call.
static int voiceGood(void) { return mode == VOICE_OK || mode == VOICE_WITH_ALL || mode == VOICE_V2 || mode == VOICE_ACCEPTED || mode == VOICE_MUTE; }
static int ampGain(void) { return reg[0x52] >> 5 & 255; }
static void spkScript(void), bridgeScript(void), nsScript(void);
static void call(int on) { voiceCall = on; }
static void voiceScript(void)
{
    static int n; int all = mode == VOICE_WITH_ALL, ok = voiceGood();
    if (mode >= NS_OK) { nsScript(); return; }
    if (mode == VOICE_SPEAKER) { spkScript(); return; }
    if (mode == VOICE_BRIDGE || mode == VOICE_BRIDGE_REFUSED) { bridgeScript(); return; }
    static const int at[] = { 100, 179, 200, 230, 231, 232, 236, 240, 250, 255, 270, 271, 272, 276, 280 };
    assert(now >= AT(at[n]));
    switch (n) {
    case 0: call(1);
        if (all) { EarWant(TRUE); assert(SpkAttach(&est)); assert(SpkEvent(&est, &eev, TRUE)); eplay(1); MicWant(TRUE); assert(SpkAttach(&cst)); assert(SpkEvent(&cst, &cev, TRUE)); capture(1);
                   SpkWant(TRUE); assert(SpkAttach(&st)); assert(SpkEvent(&st, &ev, TRUE)); play(1); mark(); } break;
    case 1: assert(!smPower && !votes && !g.Handle && !g.MicOn && !g.EarOn && voiceGone() && voiceStart < 0); break;     // not in the first three minutes
    case 2: assert(g.MicOn && g.EarOn && g.VoiceCall);
        if (ok) assert(g.VoiceOn && vStart && vDmute == 3 && vSmute && !voiceStart && vSessions == 1 && MM(B_TX, 0x40c) == 22 && vV2 == (mode == VOICE_V2));
        else assert(!g.VoiceOn && voiceGone() && voiceStart == (mode == VOICE_START_REFUSED ? 12 : 5) && g.VoiceFails >= 1 && MM(B_TX, 0x40c) == 10);
        if (all) { speed(); assert(g.On && sounds > 1500 && eheard > 1500 && heardL > 500000); }
        if (mode == VOICE_MUTE) voiceMute = 1; break;                                                // the mute button in a call
    case 3: if (mode == VOICE_MUTE) { assert(MM(B_TX, 0x40c) == 0xAC); voiceMute = 0; }
        if (ok) assert(g.VoiceOn && vSessions == 1); else assert(g.VoiceFails == 3 && vCreates == 3 && voiceGone()); break;    // no more tries in this call
    case 4: if (mode == VOICE_MUTE) assert(MM(B_TX, 0x40c) == 22); call(0); break;
    case 5: assert(!g.VoiceOn && voiceGone() && g.MicOn && g.EarOn && MM(B_TX, 0x40c) == 10); break;   // voice off at once, the parts stay two seconds
    case 6: if (all) { assert(g.MicOn && g.EarOn && g.On); speed(); eplay(0); capture(0); play(0); SpkDetach(&est); SpkDetach(&cst); SpkDetach(&st); EarWant(FALSE); MicWant(FALSE); SpkWant(FALSE); }
        else { assert(!g.MicOn && !g.EarOn && !votes); eoff(); moff(); coff(); off(); } break;
    case 7: if (all) { assert(!g.MicOn && !g.EarOn && !g.On); eoff(); moff(); coff(); off(); } call(1); if (mode == VOICE_MUTE) voiceMute = 1; break;    // the next call (muted before it starts)
    case 8: if (ok) assert(g.VoiceOn && vSessions == 2 && MM(B_TX, 0x40c) == (mode == VOICE_MUTE ? 0xAC : 22));
        else assert(!g.VoiceOn && voiceGone() && vCreates >= 4 && g.VoiceFails >= 1);
        voiceMute = 0;
        KeClearEvent(&g.Asleep); g.Sleep = 1; KeSetEvent(&g.Work, 0, 0); break;                    // sleep in the middle of a call
    case 9: assert(g.Asleep.set && !g.VoiceOn && voiceGone() && !g.MicOn && !g.EarOn); eoff(); moff(); coff(); off(); g.Sleep = 0; KeSetEvent(&g.Work, 0, 0); break;
    case 10: if (ok) assert(g.VoiceOn && vSessions == 3); else assert(!g.VoiceOn && voiceGone()); assert(g.MicOn && g.EarOn); break;   // after waking up the call goes on
    case 11: call(0); break;
    case 12: assert(!g.VoiceOn && voiceGone()); call(2); break;   /* 1.4.2: the next call is on SIM 2 */                                     // hung up and called again within the 2 s: the parts stayed on
    case 13: if (ok) assert(g.VoiceOn && vSessions == 4 && g.VoiceSim == 2 && vNames2 >= 2); assert(g.MicOn && g.EarOn); call(0); break;   /* 1.4.2: MVM and CVS of SIM 2 */
    case 14: assert(!g.VoiceOn && voiceGone() && !g.MicOn && !g.EarOn); eoff(); moff(); coff(); off(); longjmp(thread_end, 1);
    }
    n++; scriptAt = AT(at[n]);
}

// 1.5.0: second microphone and noise suppression: earpiece, loud speaker, back, headset bridge, switched off and on in the call, sleep.
// Everything that goes wrong ends in the plain path of 1.4.2, in the same call.
static int nsGood(void) { return mode == NS_OK || mode == NS_ACCEPTED; }
static int order(int swap) { return (MM(B_TX, 0x100) & 15) == (swap ? 5 : 1) && (MM(B_TX, 0x108) & 15) == (swap ? 1 : 5) && (MM(B_TX, 0x404) & 0x80) == (swap ? 0x80 : 0) && (MM(B_TX, 0x484) & 0x80) == (swap ? 0 : 0x80); }
static int gains(ULONG a, ULONG b) { return MM(B_TX, 0x40c) == a && MM(B_TX, 0x48c) == b; }
static int earPa(int loud) { return creg[0x300b] == (loud ? 0x80 : 0x80 | EAR_GAIN << 2); }
static int bridgeGone(void);
static void nsScript(void)
{
    static int n; int ok = nsGood(), sil = mode == NS_REG_SILENT;
    static const int at[] = { 100, 179, 200, 207, 214, 221, 228, 235, 242, 249, 256, 263, 270, 277, 284 };
    assert(now >= AT(at[n]));
    if (n >= 2 && n <= 9) { assert(g.VoiceOn && vStart && g.MicOn && g.EarOn && !g.VoiceFails); if (!ok && !(mode == NS_SWITCH_REFUSED && n == 2)) assert(!vNs && !nsActive && order(0) && earPa(0) && MM(B_TX, 0x48c) == 10); assert(nsGuard == (sil ? 1 : 0)); }
    switch (n) {
    case 0: call(1); nsOn = 1; break;
    case 1: assert(!g.MicOn && !nsRegs && !nsGuards); break;
    case 2: if (getenv("NSDBG")) printf("ns %d act %d ses %d regs %d map %d gain %u %u ord %d pa %x guards %d sent %u rej %u valid %d fail %d ref %d wanted %d stage %d\n", vNs, nsActive, vSessions, nsRegs, nsMapped, MM(B_TX, 0x40c), MM(B_TX, 0x48c), order(0), creg[0x300b], nsGuards, ns.Sent, ns.Rejected, ns.Valid, ns.Failed, ns.Refused, ns.Wanted, voiceStart);
        if (ok || mode == NS_SWITCH_REFUSED) assert(vNs && nsActive == 1 && vSessions == 1 && nsRegs == 1 && !nsMapped && gains(22, 22) && order(0) && earPa(1) && nsGuards == 1 && ns.Sent + ns.Rejected == nsCalN && ns.Rejected == 2);
        voiceMute = 1; voiceSpeaker = 1; break;
    case 3: assert(vSpk && g.On); if (ok) assert(vNs && vSessions == 1 && vSwitches == 1 && gains(0xAC, 0xAC) && order(1) && earPa(0) && ampGain() == 195); else assert(gains(0xAC, 10)); voiceMute = 0; break;
    case 4: if (ok) assert(gains(22, 22) && order(1)); else assert(gains(22, 10)); voiceSpeaker = 0; break;
    case 5: assert(!vSpk && !g.On); if (ok) assert(vNs && vSessions == 1 && vSwitches == 2 && gains(22, 22) && order(0) && earPa(1)); voiceBridge = 2; break;
    case 6: assert(br.Mode == 2 && bPlay && gains(0xAC, 10)); if (ok) assert(!vNs && vSwitches == 3 && vSessions == 1 && order(0) && earPa(0)); voiceBridge = 0; break;
    case 7: assert(!br.Mode && bridgeGone()); if (ok) assert(vNs && vSwitches == 4 && gains(22, 22) && earPa(1)); nsOn = 0; break;
    case 8: if (ok) assert(!vNs && vSwitches == 5 && vSessions == 1 && gains(22, 10) && earPa(0)); if (ok) nsOn = 1; break;
    case 9: if (ok) assert(vNs && vSwitches == 6); KeClearEvent(&g.Asleep); g.Sleep = 1; KeSetEvent(&g.Work, 0, 0); break;
    case 10: assert(g.Asleep.set && !g.VoiceOn && voiceGone() && !g.MicOn && !g.EarOn && g.Broken == sil && kept == sil); if (!sil) { eoff(); moff(); coff(); off(); } g.Sleep = 0; KeSetEvent(&g.Work, 0, 0); break;
    case 11: assert(g.VoiceOn == !sil); if (ok) assert(vNs && vSessions == 2 && nsRegs == 1 && !nsGuard); call(0); if (!ok) nsOn = 1; break;
    case 12: assert(!g.VoiceOn && voiceGone() && !g.MicOn && !g.EarOn); if (!sil) { eoff(); moff(); coff(); off(); } call(1); break;       // the next call
    case 13: if (ok || mode == NS_SWITCH_REFUSED) assert(vNs && nsRegs == 1 && vStart); call(0); break;
    case 14: assert(!g.VoiceOn && voiceGone() && !g.MicOn && !g.EarOn); longjmp(thread_end, 1);
    }
    n++; scriptAt = AT(at[n]);
}

// 1.3.3: loud speaker and volume. The call starts on the loud speaker, goes to the earpiece and back; volumes go back after the call.
static void spkScript(void)
{
    static int n;
    static const int at[] = { 100, 179, 200, 205, 210, 215, 216, 220, 225, 230, 235, 240 };
    assert(now >= AT(at[n]));
    switch (n) {
    case 0: call(1); voiceSpeaker = 1; break;
    case 1: assert(!g.On && !g.MicOn && !g.EarOn && voiceGone()); break;
    case 2: assert(g.VoiceOn && vSpk && g.On && g.MicOn && g.EarOn && vSessions == 1 && vSpkSessions == 1 && ampGain() == 195 && MM(B_RXM, 0x414) == 3); volSpk = 5; break;
    case 3: assert(g.VoiceOn && vSpk && ampGain() == 35 && vSessions == 1); voiceSpeaker = 0; break;                    // to the earpiece
    case 4: assert(g.VoiceOn && !vSpk && !g.On && vSessions == 2 && g.VoiceRouteChanges == 1 && MM(B_RXM, 0x414) == 0 && !g.VoiceFails); volEar = 10; break;
    case 5: assert(MM(B_RXM, 0x414) == 6); volEar = 0; break;
    case 6: assert(MM(B_RXM, 0x414) == 0xE8); voiceSpeaker = 1; break;                                                  // back to the loud speaker
    case 7: assert(g.VoiceOn && vSpk && g.On && vSessions == 3 && vSpkSessions == 2 && ampGain() == 35 && MM(B_RXM, 0x414) == 3 && g.VoiceRouteChanges == 2);
        KeClearEvent(&g.Asleep); g.Sleep = 1; KeSetEvent(&g.Work, 0, 0); break;                                        // sleep on the loud speaker: the voice goes before the port
    case 8: assert(g.Asleep.set && !g.VoiceOn && voiceGone() && !g.On && !g.MicOn && !g.EarOn); eoff(); moff(); coff(); off(); g.Sleep = 0; KeSetEvent(&g.Work, 0, 0); break;
    case 9: assert(g.VoiceOn && vSpk && g.On && vSessions == 4 && vSpkSessions == 3 && ampGain() == 35); call(0); break;   // awake: the call goes on, still loud
    case 10: assert(!g.VoiceOn && voiceGone() && !g.On && !g.MicOn && !g.EarOn && MM(B_RXM, 0x414) == 3 && !g.VoiceFails && !g.Fails); eoff(); moff(); coff(); off(); break;
    case 11: longjmp(thread_end, 1);
    }
    n++; scriptAt = AT(at[n]);
}
// 1.4.0: headset bridge. Windows records the other side from the microphone device and plays the headset microphone into the earpiece device.
// Listen only, both directions, mute and volume while bridged, off, on again, sleep in the middle, end of the call. REFUSED: the ADSP refuses the playback into the call.
static int bridgeGone(void) { return !br.Mode && !bRec && !bPlay && !bDl && !bUl && !bDlCopp && !bUlCopp && !bDlMap && !bUlMap; }
static int ownPaths(void) { return mcopp && mrouted && ecopp && erouted; }
static void bridgeScript(void)
{
    static int n; static long d0, u0, e0; int bad = mode == VOICE_BRIDGE_REFUSED;
    static const int at[] = { 100, 179, 200, 205, 210, 211, 213, 216, 219, 222, 226, 232, 233, 240, 245, 250 };
    assert(now >= AT(at[n]));
    switch (n) {
    case 0: call(1); voiceBridge = 1;
        EarWant(TRUE); assert(SpkAttach(&est)); assert(SpkEvent(&est, &eev, TRUE)); eplay(1); MicWant(TRUE); assert(SpkAttach(&cst)); assert(SpkEvent(&cst, &cev, TRUE)); capture(1); break;
    case 1: assert(!g.MicOn && !g.EarOn && voiceGone() && bridgeGone()); break;
    case 2: assert(g.VoiceOn && br.Mode == 1 && bRec && bDlMap && !mcopp && !mrouted && ecopp && erouted && !bUl && !bPlay && MM(B_RXM, 0x414) == 0xAC && MM(B_TX, 0x40c) == 22 && bDlHeard > 500 && bOns == 1);
        d0 = bDlHeard; voiceBridge = 2; break;                                                          // listen only, then both directions
    case 3: if (bad) assert(g.BridgeFailed && g.VoiceOn && bridgeGone() && ownPaths() && bOns == 2 && MM(B_RXM, 0x414) == 0 && MM(B_TX, 0x40c) == 22);
        else assert(br.Mode == 2 && bPlay && bRec && bUlMap && !ecopp && !erouted && MM(B_TX, 0x40c) == 0xAC && MM(B_RXM, 0x414) == 0xAC && bDlHeard > d0 + 200 && bUlHeard > 300 && bOns == 2);
        voiceMute = 1; volEar = 10; u0 = bUlHeard; break;                                               // mute and volume while bridged
    case 4: assert(MM(B_TX, 0x40c) == 0xAC); if (bad) assert(MM(B_RXM, 0x414) == 6); else assert(MM(B_RXM, 0x414) == 0xAC && bUlHeard > u0 + 300);
        voiceMute = 0; break;                                                                           // unmuted while bridged: the phone microphones stay silent
    case 5: assert(MM(B_TX, 0x40c) == (bad ? 22 : 0xAC)); voiceMute = 1; voiceBridge = 0; e0 = eheard; break;
    case 6: assert(g.VoiceOn && bridgeGone() && ownPaths() && MM(B_TX, 0x40c) == 0xAC && MM(B_RXM, 0x414) == 6 && !g.Broken);       // still muted, the new volume
        voiceMute = 0; voiceBridge = 2; break;
    case 7: assert(g.VoiceOn && MM(B_TX, 0x40c) == (bad ? 22 : 0xAC) && eheard > e0 + 100); voiceBridge = 0; break;
    case 8: assert(g.VoiceOn && bridgeGone() && ownPaths() && MM(B_TX, 0x40c) == 22 && MM(B_RXM, 0x414) == 6); voiceBridge = 2; break;   // the call gain back
    case 9: assert(g.VoiceOn && MM(B_TX, 0x40c) == (bad ? 22 : 0xAC)); if (bad) assert(g.BridgeFailed && bridgeGone() && ownPaths() && bOns == 4 && MM(B_RXM, 0x414) == 6); else assert(br.Mode == 2 && bPlay && MM(B_RXM, 0x414) == 0xAC && bOns == 4);
        voiceSpeaker = 1; break;                                                                        // loud speaker: no bridge on it
    case 10: assert(g.VoiceOn && vSpk && g.On && bridgeGone() && !br.Mode && MM(B_TX, 0x40c) == 22); voiceSpeaker = 0; break;
    case 11: assert(g.VoiceOn && !vSpk); if (bad) assert(bridgeGone() && bOns == 4); else assert(br.Mode == 2 && bPlay && bOns == 5 && MM(B_RXM, 0x414) == 0xAC);
        KeClearEvent(&g.Asleep); g.Sleep = 1; KeSetEvent(&g.Work, 0, 0); break;                        // sleep in a bridged call
    case 12: assert(g.Asleep.set && !g.VoiceOn && voiceGone() && bridgeGone() && !g.MicOn && !g.EarOn); eoff(); moff(); coff(); off(); g.Sleep = 0; KeSetEvent(&g.Work, 0, 0); break;
    case 13: assert(g.VoiceOn && g.MicOn && g.EarOn && vSessions == 4); if (bad) assert(bridgeGone() && bOns == 4); else assert(br.Mode == 2 && bPlay && bRec && bOns == 6 && MM(B_RXM, 0x414) == 0xAC && MM(B_TX, 0x40c) == 0xAC);
        call(0); break;                                                                                 // awake: bridged again (refused: not tried again in this call)
    case 14: assert(!g.VoiceOn && voiceGone() && bridgeGone() && ownPaths() && g.MicOn && g.EarOn && MM(B_TX, 0x40c) == 10 && MM(B_RXM, 0x414) == 3);
        eplay(0); capture(0); SpkDetach(&est); SpkDetach(&cst); EarWant(FALSE); MicWant(FALSE); break;
    case 15: assert(!g.MicOn && !g.EarOn); eoff(); moff(); coff(); off(); longjmp(thread_end, 1);
    }
    n++; scriptAt = AT(at[n]);
}
// 1.5.1: Windows plays and a call runs from the first second on, a part of the hardware gets ready only at the second LATE: tried again and again, then everything
// works, nothing is given up for good.
static void lateScript(void)
{
    static int n; int first = late > delay ? late : delay; const int at[] = { 1, first + 25, first + 27, first + 35 };
    assert(now >= at[n] * 10000000ULL);
    switch (n) {
    case 0: call(1); EarWant(TRUE); assert(SpkAttach(&est)); assert(SpkEvent(&est, &eev, TRUE)); eplay(1); MicWant(TRUE); assert(SpkAttach(&cst)); assert(SpkEvent(&cst, &cev, TRUE)); capture(1);
        SpkWant(TRUE); assert(SpkAttach(&st)); assert(SpkEvent(&st, &ev, TRUE)); play(1); break;
    case 1: assert(g.On && g.MicOn && g.EarOn && g.VoiceOn && vStart && vSessions == 1 && !startResult && !micStart && !earStart && !voiceStart);
        assert(sounds > 500 && eheard > 100 && heardL > 100000 && !g.Fails && !g.MicFails && !g.EarFails && !g.Broken && !guard && !micGuard && !earGuard);
        if (late > delay + 3) assert(earlyFails >= 1); if (late <= delay || (latePart == P_CONNECT && late <= delay + 3)) assert(!earlyFails);      // the channel is waited for 3 s assert(firstOn >= (ULONG)delay * 1000 && firstOn < (ULONG)(first + 14) * 1000); break;
    case 2: call(0); eplay(0); capture(0); play(0); SpkDetach(&est); SpkDetach(&cst); SpkDetach(&st); EarWant(FALSE); MicWant(FALSE); SpkWant(FALSE); break;
    case 3: assert(voiceGone()); eoff(); moff(); coff(); off(); longjmp(thread_end, 1);
    }
    n++; scriptAt = at[n] * 10000000ULL;
}
static void sizes(void)                         // what PortCls checks after the allocation
{
    for (ULONG n = 0; n < 4; n++) for (ULONG w = 0; w < 400000; w += 4) {
        ULONG p, s = SpkRingSize(n, w, &p);
        if (n > 2 || !w || w > 384000) { assert(!s); continue; }
        assert(s >= w && s >= 2 * SPK_STEP && s % 4 == 0); if (n) assert(p && p % SPK_STEP == 0 && p * n == s); else assert(s % 4096 == 0 && !p);
    }
}
int main(int c, char **v)
{
    static const ULONG want[MODES] = { [NO_GLINK] = 3, [NO_AMP] = 1, [OTHER_CHIP] = 1, [OPEN_FAIL] = 3, [NO_CONNECT] = 3, [ADSP_NOT_READY] = 4, [VOTE1_REFUSED] = 5, [VOTE2_REFUSED] = 5, [VOTE_SILENT] = 5, [PINS_STUCK] = 6, [CLOCK_REFUSED] = 7, [CONFIG_REFUSED] = 8,
        [START_REFUSED] = 9, [AMP_NO_CLOCK] = 15, [AMP_MISMATCH] = 15, [NO_SMMU] = 2, [OTHER_SMMU] = 2, [IOMMU_MODE] = 2, [OTHER_BANK] = 2, [NO_PAGES] = 2, [SPACE_FAIL] = 2, [ASSOC_BUSY] = 2, [ACTIVATE_FAIL] = 2, [RANGE_FAIL] = 2, [BACK_FAIL] = 2, [BAD_ADDRESS] = 2,
        [STREAM_BYPASS] = 2, [STREAM_OTHER_BANK] = 2, [STREAM_MISSING] = 2, [BANK_OFF] = 2, [BANK_FAULT] = 2, [MAP_REFUSED] = 10, [MAP_SILENT] = 10, [OPENW_REFUSED] = 11, [OPENW_SILENT] = 11, [COPP_REFUSED] = 12, [COPP_BAD] = 12, [ROUTE_REFUSED] = 13, [FORMAT_REFUSED] = 14, [RUN_REFUSED] = 16 };
    UNICODE_STRING u = { 0 }; LARGE_INTEGER id = { .QuadPart = 0x1e };
    if (c < 2) { printf("%d\n", MODES); return 0; }
    nsMake(); setbuf(stdout, NULL);
    if (getenv("START")) delay = atoi(getenv("START")); if (getenv("LATE")) { late = atoi(getenv("LATE")); latePart = atoi(getenv("LATEPART")); } now = late ? 10000000ULL : AT(100);
    if (getenv("NS_REAL")) {                    // the real data of the phone, not part of the source: folder with topology.bin, ear.bin, speaker.bin
        static const char *const nm[] = { "topology.bin", "ear.bin", "speaker.bin" }; void *const to[] = { nsTopo, nsCal[0], nsCal[1] }; const size_t sz[] = { sizeof nsTopo, sizeof nsCal[0], sizeof nsCal[1] };
        for (int i = 0; i < 3; i++) { char path[600]; snprintf(path, sizeof path, "%s/%s", getenv("NS_REAL"), nm[i]); FILE *q = fopen(path, "rb"); assert(q && fread(to[i], 1, sz[i], q) == sz[i] && fgetc(q) == EOF); fclose(q); }
        nsCalN = 0; for (int at = 0; at < 882; at += 4 + ((int)nsCal[0][at + 3] + 3) / 4) nsCalN++;
    } mode = atoi(v[1]); for (int i = 0; i < 4; i++) pin0[i] = pin[i][0];
    if (mode == FAST_CLOCK) period = 99700; if (mode == SLOW_CLOCK) period = 100300;
    chipReset(); tries = 0; st.Buf = (UCHAR *)ring; if (mode == PAGE_RING) frames = 1024; st.Size = SpkRingSize(mode == PAGE_RING ? 0 : 2, 3840, &st.Packet); assert(st.Size == frames * 4 && st.Packet == (mode == PAGE_RING ? 0 : 1920)); sizes(); scriptAt = now;
    cst.Capture = TRUE; cst.Buf = cring; cst.Size = SpkRingSize(2, sizeof cring, &cst.Packet); assert(cst.Size == sizeof cring && cst.Packet == 3840);
    est.Ear = TRUE; est.Buf = (UCHAR *)ering; est.Size = SpkRingSize(2, sizeof ering, &est.Packet); assert(est.Size == sizeof ering && est.Packet == 1920);
    MM(B_TLMM, 0) = 0x1; for (int i = 0; i < 5; i++) mmem[B_PIN0 + i][0] = 2; for (int i = 0; i < 3; i++) mmem[B_PIN3 + i][0] = 2;
    MM(B_TX, 0x404) = MM(B_TX, 0x484) = 0x60; MM(B_TX, 0x40c) = MM(B_TX, 0x48c) = 0x77; MM(B_TX, 0xc0) = 6; MM(B_CGCR, 0xa8) = MM(B_CGCR, 0xa0) = 2;
    MM(B_RXM, 0x400) = 0x04; MM(B_RXM, 0x414) = 0x03; MM(B_RXM, 0x408) = 0x64; MM(B_RXM, 0x40c) = 0x8f; MM(B_RXM, 0x440) = 0x08; MM(B_RXM, 0x81c) = 0x28; MM(B_RXM, 0x20c) = 0x1c; MM(B_RXM, 0x208) = 0x02; MM(B_RXM, 0x21c) = 0x01;
    memcpy(mmem0, mmem, sizeof mmem);
    assert(!SpkInit(&u)); assert(!SpkStart(id)); assert(!SpkStart(id));
    assert(delaySeen == (ULONG)delay);
    if (!setjmp(thread_end)) { thread(NULL); abort(); }
    if (late) { printf("start %d late %d part %d: first on after %u ms, early failures %u\n", delay, late, latePart, firstOn, earlyFails); return 0; }
    printf("mode %2d start %2u error %5x fails %u sessions %d played %5d sound %5d empty %u under %d late %u skipped %u queue %u-%u kept %d\n", mode, startResult, lastError, g.Fails, sessions, total, sounds, g.Stat.Empty, under, g.Stat.Late, g.Stat.Skipped, g.Stat.MinQueue, g.Stat.MaxQueue, kept);
    if (mode >= VOICE_OK) printf("        voice start %2d fails %u sessions %d creates %d stops %d v2 %d\n", voiceStart, g.VoiceFails, vSessions, vCreates, vStops, vRefusedV3);
    if (mode >= EAR_OK) printf("        ear start %2d error %5x fails %u sessions %d heard %ld deaf %ld sounds %ld fades %ld played %d under %d empty %u skipped %u queue %u-%u pa %d kept %d\n", earStart, earLastError, g.EarFails, esessions, eheard, edeaf, esounds, efades, etotal, eunder, ep.Stat.Empty, ep.Stat.Skipped, ep.Stat.MinQueue, ep.Stat.MaxQueue, paOnces, kept);
    if (mode >= MIC_OK) printf("        mic start %2d error %5x fails %u top %x heard %ld/%ld gaps %ld overrun %ld/%d delivered %d kept %d\n", micStart, micLastError, g.MicFails, micTop, heardL, heardR, cgaps, coverrun, mover, mtotal, kept);
    if (mode >= NS_OK) { printf("        ns guard %d registered %d parameters %d sessions %d switches %d\n", nsGuard, nsRegs, vParams, vNsSessions, vSwitches);
        if (mode == NS_GUARD || mode == NS_BAD_DATA) assert(!nsGuards && !nsRegs && !vParams); if (mode == NS_REG_SILENT) { assert(nsGuard && kept && g.Broken && nsMapped && !vNsSessions); return 0; } }
    off(); assert(!guard || mode == GUARD_SET);
    if (mode >= MIC_OK) moff();
    if (mode >= EAR_OK) { eoff(); coff(); assert(!edeaf); }
    if (mode >= VOICE_OK) assert(voiceGone() && !g.VoiceOn && !earStart && !micStart && !g.EarFails && !g.MicFails && !g.Broken && !edeaf);
    if (mode == VOICE_ACCEPTED) assert(vAccepted > 20 && g.Accepted == (ULONG)vAccepted);     // every voice command got "accepted" first, and none was taken for the answer
    if (voiceGood()) assert(vSessions == 4 && vStops == 4 && vCreates == 4 && !g.VoiceFails && !vSpkSessions);
    if (mode == VOICE_SPEAKER) assert(vSessions == 4 && vSpkSessions == 3 && vStops == 4 && !g.VoiceFails && !startResult && !lastError && !g.Fails && maxGain == 195);
    if (mode == VOICE_BRIDGE || mode == VOICE_BRIDGE_REFUSED) { printf("        bridge ons %d downlink %ld uplink %ld lost %ld gaps %ld\n", bOns, bDlHeard, bUlHeard, bUlLost, cgaps);
        assert(bridgeGone() && !cgaps && !g.VoiceFails && vSessions == 4 && bOns == (mode == VOICE_BRIDGE ? 6 : 4) && (mode == VOICE_BRIDGE ? bUlHeard > 1000 : !bUlHeard) && bDlHeard > 990); }     // 1.5.1: 999 with the pause of 40 s, the steps fall a little differently
    if (mode == VOICE_START_REFUSED || mode == VOICE_PARAM_REFUSED) assert(!vSessions && vCreates >= 6 && g.VoiceFails <= 3);
    if (mode == VOICE_WITH_ALL) assert(!startResult && !lastError && !g.Fails && !g.Stat.Skipped && maxGain == 195);
    if (earGood()) assert(!earStart && !earLastError && !g.EarFails && !g.Broken && esessions == 3 && esounds > 3000 && eheard > 3000 && paOnces == 3 && !ep.Stat.Skipped);
    if (mode == EAR_WITH_MIC) assert(!micStart && !micLastError && !g.MicFails && !startResult && !lastError && !g.Fails);
    if (mode == EAR_NO_RX_DEVICE) assert(earStart == 16 && tooMany(g.EarFails) && !etotal && !paOnces);
    if (mode == EAR_CONFIG_REFUSED) assert(earStart == 18 && tooMany(g.EarFails) && !etotal && !paOnces);
    if (mode == EAR_WRITE_SILENT) assert(earLastError == 0x10003 && tooMany(g.EarFails) && !g.Broken);
    if (mode == EAR_GONE) assert(kept && g.Broken && earLastError == 0x10001);
    if (mode == EAR_GUARD) assert(earStart < 0 && !etotal && !resets && !smPower);
    if (micGood()) assert(!micStart && !micLastError && !g.MicFails && !cgaps && !coverrun && !mover && !g.Broken);
    if (mode == MIC_TOP_STUCK) assert(micTop == 1);
    if (mode == MIC_WITH_SPEAKER) assert(!startResult && !lastError && !g.Fails && sessions == 2 && !under && !g.Stat.Empty && !g.Stat.Skipped && maxGain == 195);
    if (mode == MIC_NO_CODEC) assert(micStart == 12 && tooMany(g.MicFails) && !mtotal);
    if (mode == MIC_CONFIG_REFUSED) assert(micStart == 16 && tooMany(g.MicFails) && !mtotal);
    if (mode == MIC_READ_SILENT) assert(micLastError == 0x10003 && tooMany(g.MicFails));
    if (mode == MIC_GONE || mode == MIC_CLOSE_SILENT) assert(kept && g.Broken);
    if (mode == MIC_GUARD) assert(micStart < 0 && !mtotal && !resets && !smPower);
    if (want[mode]) assert(startResult == want[mode] && !total && g.Fails <= 3);
    if (mode == GUARD_SET) assert(!i2c && !total && !smPower && !g.Handle);
    else if (good()) assert(!startResult && !lastError && !g.Fails && !under && !g.Stat.Empty && !g.Stat.Skipped && !g.Stat.Late && g.Stat.MaxQueue <= 10 && maxGain == 195);
    return 0;
}
