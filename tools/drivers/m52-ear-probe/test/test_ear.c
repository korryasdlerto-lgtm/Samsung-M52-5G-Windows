// Host test: the driver source against a fake GLINK, ADSP, system MMU, audio block, two SoundWire buses and the codec. Build: see run.sh
// The fake ADSP takes the buffers in real time and counts a tone period as "heard" only if the whole earpiece path is set up with the
// Linux values at that moment; it also checks every sample against an independent copy of the tone.
#include <wchar.h>
#include <sys/mman.h>
#include <math.h>
#include "../m52ear.c"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
enum { OK, NO_GLINK, NO_SMMU, TOO_EARLY, PIN_BUSY, OTHER_BANK, OPEN_FAIL, ADSP_NOT_READY, VOTE_REFUSED, CLOCK_REFUSED, PINS_FF, MACROS_FF, OTHER_VERSION, RX_OTHER_VERSION,
  RESET_HELD_LOW, BUS_DEAD, NO_CODEC, WRONG_CHIP, CODEC_GOES_SILENT, RX_BUS_DEAD, NO_RX_DEVICE, BANK_STUCK, BROADCAST_SILENT, CONFIG_REFUSED, START_REFUSED, MAP_REFUSED,
  OPENW_REFUSED, COPP_REFUSED, ROUTE_REFUSED, FMT_REFUSED, RUN_REFUSED, WRITE_REFUSED, WRITE_STATUS, WRITE_SILENT, GONE_IN_PLAY, WRITES_IGNORED, CMD_ERROR, CLOSE_SILENT,
  STRAY_PACKETS, RX_SILENT_LATE, MODES };
static const ULONG want[MODES] = { [OK] = 100, [NO_GLINK] = 0, [NO_SMMU] = 0, [TOO_EARLY] = 201, [PIN_BUSY] = 201, [OTHER_BANK] = 202, [OPEN_FAIL] = 203, [ADSP_NOT_READY] = 204,
  [VOTE_REFUSED] = 205, [CLOCK_REFUSED] = 206, [PINS_FF] = 207, [MACROS_FF] = 208, [OTHER_VERSION] = 209, [RX_OTHER_VERSION] = 209, [RESET_HELD_LOW] = 210, [BUS_DEAD] = 211,
  [NO_CODEC] = 212, [WRONG_CHIP] = 213, [CODEC_GOES_SILENT] = 214, [RX_BUS_DEAD] = 215, [NO_RX_DEVICE] = 215, [BANK_STUCK] = 216, [BROADCAST_SILENT] = 216, [CONFIG_REFUSED] = 217,
  [START_REFUSED] = 217, [MAP_REFUSED] = 219, [OPENW_REFUSED] = 220, [COPP_REFUSED] = 221, [ROUTE_REFUSED] = 222, [FMT_REFUSED] = 223, [RUN_REFUSED] = 224, [WRITE_REFUSED] = 225,
  [WRITE_STATUS] = 225, [WRITE_SILENT] = 225, [GONE_IN_PLAY] = 225, [WRITES_IGNORED] = 100, [CMD_ERROR] = 100, [CLOSE_SILENT] = 100, [STRAY_PACKETS] = 100, [RX_SILENT_LATE] = 100 };
int derefs; IRP fake_irp; jmp_buf thread_end;
static int mode, closed, votes, clocks, gone, afe, afeConfigured, mapped, maps, resets, kept = -1, heard, badSamples, paOnces;
static ULONGLONG now = 2000000000ULL, freeAt; static ULONG stage, result;
static int fifoN[2], curBank[2], broadcasts; static ULONG fifo[2], intStatus[2];
static void *H = (void *)0x77; static UCHAR space[BLOCKS][0x2000]; static ULONG mem[BLOCKS][0x800], mem0[BLOCKS][0x800]; static UCHAR creg[0x10000], rreg[0x10000];
static int smPower, smSpace, smAssoc, smActive, smRange, smBacked, pages, freed, adspMap, strm, copp, routed, fmt, running, pend, delivered; static ULONGLONG due; static UCHAR *pool; static int mdlObj; static UCHAR global[0x1000], bank[0x1000];
static ULONG wq[PERIODS][8], wtok[PERIODS]; static int wn;
static void lose(void) { gone = 1; votes = clocks = afe = running = strm = copp = adspMap = routed = fmt = 0; pend = 0; g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); }
void RtlInitUnicodeString(UNICODE_STRING *u, PCWSTR s) { u->Buffer = s; }
NTSTATUS ZwSetValueKey(HANDLE h, UNICODE_STRING *n, ULONG t, ULONG ty, void *d, ULONG z) { (void)t; (void)ty; assert(h == (void *)2 && z <= 1024 && !g.Lock);
  if (!wcscmp(n->Buffer, L"Stage")) stage = *(ULONG *)d; if (!wcscmp(n->Buffer, L"PlayResult")) result = *(ULONG *)d; if (!wcscmp(n->Buffer, L"MemoryKept")) kept = (int)*(ULONG *)d; return 0; }
NTSTATUS ZwOpenKey(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o) { (void)a; (void)o; *h = (void *)4; return 0; }
void ZwClose(HANDLE h) { (void)h; }
ULONGLONG KeQueryInterruptTime(void) { return now; }
NTSTATUS KeDelayExecutionThread(int a, int b, LARGE_INTEGER *t) { (void)a; (void)b; assert(t->QuadPart < 0 && !g.Lock); now += (ULONGLONG)-t->QuadPart; return 0; }
void KeStallExecutionProcessor(ULONG us) { assert(us <= 50); now += us * 10; }
void *ExAllocatePool2(ULONG f, SIZE_T n, ULONG tag) { (void)f; (void)n; (void)tag; abort(); }
// --- registers: an access without power or clock would hang the phone
static const ULONG phys[BLOCKS] = {0xf153000, 0x33c0000, 0x33c1000, 0x33c2000, 0x33ce000, 0x33c3000, 0x33c4000, 0x33c5000, 0x355a000, 0x3370000, 0x3220000, 0x32a9000, 0x3230000, 0x3200000, 0x3210000};
static int big(int b) { return b == SWR || b == SWRX; }
void *MmMapIoSpaceEx(PHYSICAL_ADDRESS a, SIZE_T n, ULONG p) { if (a.QuadPart == 0x15000000 || a.QuadPart == 0x15096000) { assert(n == 0x1000 && p == 0x202 && smPower); return a.QuadPart == 0x15000000 ? global : bank; }
  assert(p == 0x204); for (int b = 0; b < BLOCKS; b++) if (phys[b] == a.QuadPart) { assert(n == (big(b) ? 0x2000u : 0x1000u) && !(maps >> b & 1)); maps |= 1 << b; mapped++; return space[b]; } abort(); }
void MmUnmapIoSpace(void *p, SIZE_T n) { if (p == global || p == bank) { assert(n == 0x1000); return; } for (int b = 0; b < BLOCKS; b++) if (p == space[b]) { assert(n == (big(b) ? 0x2000u : 0x1000u) && maps >> b & 1); maps &= ~(1 << b); mapped--; return; } abort(); }
#define M(b, o) mem[b][(o) / 4]
static int va(void) { return M(VA, 0) & 1 && (M(VA, 4) & 3) == 1 && M(VA, 0x80) & 2; }
static int txClock(void) { return va() && (M(TX, 8) & 3) == 1 && M(TX, 0) & 1 && M(TX, 4) & 1; }
static int rxClock(void) { return va() && (M(RXM, 0x108) & 3) == 1 && (M(RXM, 0x100) & 3) == 3 && (M(RXM, 0x104) & 3) == 1; }
static int pins(void) { static const int p[7] = { PIN0, PIN1, PIN2, PIN14, PIN3, PIN4, PIN5 }; for (int i = 0; i < 7; i++) if ((mem[p[i]][0] & 0x3ff) != (i == 0 || i == 4 ? 4u : 6u)) return 0;
  return (mem[SLEW][0] & 0x3fff) == 0x1555; }
static int masterOk(int b) { return M(b, 4) == 3 && M(b, 0x1044) == 2 && (M(b, 0x101c) & 0xff) == 0xf && M(b, 0x500) == 1 && M(b, 0x314) == 0x80000007 && (M(b, 0x1048) >> 17 & 31) == 31; }
static int txBus(void) { return txClock() && pins() && !(M(CGCR, 0xa8) & 2) && masterOk(SWR) && mode != BUS_DEAD; }
static int rxBus(void) { return rxClock() && pins() && !(M(CGCR, 0xa0) & 2) && masterOk(SWRX) && mode != RX_BUS_DEAD; }
static int resetFree(void) { return (M(TLMM, 0) & 0x3ff) == 0x200 && M(TLMM, 4) & 2 && mode != RESET_HELD_LOW; }
static int codec(void) { return resetFree() && resets == 1 && now >= freeAt + 20000 && mode != NO_CODEC; }
static int dev(int k) { return k ? rxBus() && codec() && mode != NO_RX_DEVICE : txBus() && codec(); }
static void codecReset(void) { memset(creg, 0, sizeof creg); memset(rreg, 0, sizeof rreg); creg[0x3403] = mode == WRONG_CHIP ? 0x0a : 0x0d; creg[0x3404] = 1; creg[0x34b0] = 0x0a;
  creg[0x3008] = 0; creg[0x300b] = 0x48; creg[0x30a4] = 0x04; creg[0x30a8] = 0x70; creg[0x30af] = 0xe0; creg[0x30bf] = 0x80; creg[0x30d1] = 0x06; creg[0x30ec] = 0x80; creg[0x3098] = 0x3a; }
static int streamR(void) { int b = curBank[1]; return rreg[0x120 + 0x10 * b] == 1 && rreg[0x122 + 0x10 * b] == 3 && rreg[0x124 + 0x10 * b] == 0 && rreg[0x128 + 0x10 * b] == 1 && !(rreg[0x102] & 15)
  && rreg[0x103] == 1 && rreg[0xe0 + 0x10 * b] == 1 && M(SWRX, 0x1124 + 0x40 * b) == 0x01000003 && M(SWRX, 0x1128 + 0x40 * b) == 1 && M(SWRX, 0x1134 + 0x40 * b) == 0xf0 && M(SWRX, 0x112c) == 1
  && rreg[0x220 + 0x10 * b] == 1 && rreg[0x222 + 0x10 * b] == 0x3f && rreg[0x224 + 0x10 * b] == 0 && rreg[0x228 + 0x10 * b] == 0 && !(rreg[0x202] & 15) && rreg[0x203] == 7
  && M(SWRX, 0x1224 + 0x40 * b) == 0x0100003f && M(SWRX, 0x1228 + 0x40 * b) == 0 && M(SWRX, 0x1234 + 0x40 * b) == 0x63 && M(SWRX, 0x1238 + 0x40 * b) == 0 && M(SWRX, 0x122c) == 7; }
static int macroSet(void) { return rxClock() && (M(RXM, 0x180) & 15) == 5 && (M(RXM, 0x400) & 0x4f) == 0x04 && (M(RXM, 0x404) & 0x48) == 0x48 && (M(RXM, 0x408) & 3) == 3 && (M(RXM, 0x40c) & 3) == 3
  && (M(RXM, 0x410) & 3) == 3 && (M(RXM, 0x434) & 7) == 2 && M(RXM, 0x440) & 1 && M(RXM, 0x200) & 1 && M(RXM, 0x220) == 0xc0 && !(M(RXM, 0x21c) & 15) && (M(RXM, 0x20c) & 0x3f) == 0x39 && !(M(RXM, 0x208) & 7); }
static int macroOn(void) { return macroSet() && (M(RXM, 0x400) & 0x30) == 0x20; }     // unmuted, interpolator clock on
static int codecOn(void) { return codec() && (creg[0x3008] & 0xcf) == 0xcd && (creg[0x3009] & 0x0c) == 4 && creg[0x300a] & 0x80 && creg[0x300b] == (0x80 | 4 << 2) && (creg[0x3408] & 3) == 3
  && creg[0x3409] & 1 && creg[0x344e] & 4 && !(creg[0x3450] & 1) && (creg[0x3465] & 7) == 3 && !(creg[0x30a4] & 4) && (creg[0x3098]) == 0x3a && !(creg[0x3099] & 2) && creg[0x3138] & 0x20
  && (creg[0x30bf] & 0xf0) == 0xc0 && (creg[0x30d1] & 0x0e) == 2 && (creg[0x30a8] & 0xf0) == 0x80 && (creg[0x30af] & 0xe0) == 0xe0 && creg[0x30c7] == 0xaa && creg[0x3128] & 0x10
  && (creg[0x3103] & 0xce) == 0xce && (creg[0x3001] & 0xc0) == 0x80 && !(creg[0x340d] & 0x40); }
static int earOn(void) { return dev(0) && dev(1) && streamR() && afe && macroOn() && codecOn() && mode != WRITES_IGNORED; }
static int where(volatile ULONG *r, ULONG *o) { size_t d = (size_t)((UCHAR *)r - space[0]); int b = (int)(d / 0x2000); *o = (ULONG)(d % 0x2000);
  assert(b < BLOCKS && maps >> b & 1 && !(*o & 3) && *o < (big(b) ? 0x2000u : 0x1000u)); if (b != TLMM) assert(votes == 3 && !gone);
  if (b == VA || b == TX || b == SWR || b == CGCR || b == RXM || b == SWRX) assert(clocks == 3); if (b == SWR) assert(txClock()); if (b == SWRX) assert(rxClock()); return b; }
static void cwrite(USHORT reg, UCHAR v) { assert(reg != 0x3403 && reg != 0x3404 && reg != 0x34b0 && reg >= 0x3000);
  if (reg == 0x300a && v & 0x80 && !(creg[0x300a] & 0x80)) { assert(afe && streamR() && macroSet() && (M(RXM, 0x400) & 0x30) == 0x10); paOnces++; }   // EAR PA only after prepare, still muted
  if (mode == WRITES_IGNORED) return; creg[reg] = v; }
static void same(void) { for (int b = 0; b < BLOCKS; b++) if (!big(b)) assert(!memcmp(mem[b], mem0[b], sizeof mem[b])); }
static ULONG mmu(size_t o, int b) { assert(smPower); if (b) { assert(o <= 0x64); return o == 0 ? (smActive ? 0xe9 : 0xe8) : o == 0x20 ? 0x81234000 : o == 0x24 ? 0x170001 : o == 0x58 ? 0x400 : o == 0x60 ? 0xfebfe9bf : 0; }
  if (o == 0x20) return 0x7c0f3e50; if (o == 0x24) return 0x60000c57; assert((o >= 0x800 && o < 0x940) || (o >= 0xc00 && o < 0xd40)); int i = (int)(o & 0x3ff) / 4;
  if (o < 0xc00) return i == 7 ? 0x80001801 : i == 8 ? 0x80031804 : i == 9 ? 0x00001801 : 0x80000000 | (0x300 + i); return i == 7 ? 0x16 : 0x20000; }
ULONG READ_REGISTER_ULONG(volatile ULONG *r) { UCHAR *p = (UCHAR *)r; ULONG o; int b, k; if (p >= global && p < global + 0x1000) return mmu(p - global, 0); if (p >= bank && p < bank + 0x1000) return mmu(p - bank, 1);
  b = where(r, &o); ULONG v = mem[b][o / 4];
  if (b == TLMM && o == 4) return (v & ~1u) | (M(TLMM, 0) & 0x200 && v & 2 && mode != RESET_HELD_LOW);
  if ((mode == PINS_FF && b == PIN4) || (mode == MACROS_FF && b == RXM)) return 0xffffffff;
  if (!big(b)) return v;
  k = b == SWRX;
  switch (o) {
  case 0x000: return (mode == (k ? RX_OTHER_VERSION : OTHER_VERSION)) ? 0x01070000 : 0x01060000;
  case 0x014: return k ? rxBus() : txBus();
  case 0x100: return 8 << 10 | 8 << 15;
  case 0x200: return intStatus[k];
  case 0x30c: return (ULONG)fifoN[k] << 16;
  case 0x318: assert(fifoN[k]); fifoN[k] = 0; return fifo[k];
  case 0x104c: return (ULONG)curBank[k];
  case 0x1090: return dev(k) ? 4 : 0; }
  if (o >= 0x530 && o < 0x590) { ULONG n = (o - 0x530) / 8; if (!dev(k) || n != 1) return 0; return o & 4 ? 0x5678000d : k ? 0x01170224 : 0x01170223; }
  return v; }
void WRITE_REGISTER_ULONG(volatile ULONG *r, ULONG v) { ULONG o; int b = where(r, &o), k;
  assert(!(mode == PINS_FF && b >= PIN0 && b <= SLEW) && !(mode == MACROS_FF && (b == VA || b == TX || b == RXM)));
  if (b == TLMM) { assert(o <= 4); if (o == 4 && v & 2 && !(M(TLMM, 4) & 2)) { assert(M(TLMM, 0) & 0x200); resets++; freeAt = now; codecReset(); } }
  if (big(b)) { k = b == SWRX; assert(mode != (k ? RX_OTHER_VERSION : OTHER_VERSION));
    if (o == 0x208) { intStatus[k] &= ~v; return; }
    if (o == 0x308) { assert(v == 1); fifoN[k] = 0; return; }
    if (o == 0x300) { ULONG d = v >> 20 & 15, id = v >> 16 & 15; USHORT reg = (USHORT)v; UCHAR x = (UCHAR)(v >> 24); assert(dev(k));
      if (d == 15) { int to = reg == 0x70; assert(k && id == 15 && (reg == 0x60 || reg == 0x70) && x == 0xf && (M(SWRX, 0x101c + 0x40 * to) & 0xff) == 0xf); broadcasts++;
        if (mode != BANK_STUCK) curBank[1] = to; if (mode != BROADCAST_SILENT) intStatus[1] |= 1 << 10; }
      else { assert(d == 1 && id < 15); if (k) { assert(reg < 0x400); if (mode == RX_SILENT_LATE && stage >= 30) return; rreg[reg] = x; }
        else { if (mode == CODEC_GOES_SILENT && stage >= 14) return; cwrite(reg, x); if (mode == CMD_ERROR) intStatus[0] |= 0x80; } }
      return; }
    if (o == 0x304) { ULONG id = v >> 16 & 15; assert(dev(k) && v >> 24 == 1 && (v >> 20 & 15) == 1 && !fifoN[k] && id < 15);
      if (!k && mode == CODEC_GOES_SILENT && stage >= 14) return; if (k && mode == RX_SILENT_LATE && stage >= 30) return;
      fifo[k] = id << 8 | (k ? rreg : creg)[(USHORT)v]; fifoN[k] = 1; return; }
    if (k && (o == 0x1124 || o == 0x1164 || o == 0x1224 || o == 0x1264)) assert(!(v >> 24) || (v >> 24) == 1);
    assert(k || o < 0x1100); }       // no stream on the TX bus
  mem[b][o / 4] = b == TLMM && o == 4 ? v & ~1u : v; }
// --- system MMU (from the m52melody test)
static void ctx(void *c) { assert(c == (void *)0x55 && !g.Lock); }
static LONG sBanks(void *c, ULONG k, SMMU_BANKS *o) { ctx(c); assert(k == 7); memset(o, 0, sizeof *o); o->Count = 3; for (int i = 0; i < 3; i++) { o->E[i].Bank = (UCHAR)(22 + i + (mode == OTHER_BANK)); o->E[i].Handle = (void *)(uintptr_t)(0x1000 + i); o->E[i].Type = 4; } return 0; }
static void *sCreate(ULONGLONG b, ULONGLONG n, ULONG f) { assert(smPower && b == 0x10000000 && n == 0x10000000 && !f); smSpace = 1; return &smSpace; }
static void *sAssoc(void *s, void *b, ULONG f) { assert(s == &smSpace && smSpace && b == (void *)0x1000 && !f); smAssoc = 1; return &smAssoc; }
static LONG sAct(void *a) { assert(a == &smAssoc && smAssoc && smPower); smActive = 1; return 0; }
static void *sRes(void *s, ULONGLONG n, ULONG al, ULONG f) { assert(s == &smSpace && smAssoc && n == TOTAL_SIZE && al == 2 && f == 0x1e1); smRange = 1; return &smRange; }
static LONG sBack(void *r, PMDL m) { assert(r == &smRange && smRange && m == &mdlObj && pages && smPower); smBacked = 1; return 0; }
static ULONGLONG sAddr(void *r) { assert(r == &smRange && smBacked); return 0x10000000; }
static LONG sUnback(void *r) { assert(r == &smRange && smBacked && !adspMap && !strm && smPower); smBacked = 0; return 0; }
static LONG sUnres(void *r) { assert(r == &smRange && smRange && !smBacked); smRange = 0; return 0; }
static LONG sDeact(void *a) { assert(a == &smAssoc && smActive && !smRange && smPower); smActive = 0; return 0; }
static LONG sDeassoc(void *a) { assert(a == &smAssoc && smAssoc && !smActive); smAssoc = 0; return 0; }
static LONG sFree(void *s) { assert(s == &smSpace && smSpace && !smAssoc && !smRange); smSpace = 0; return 0; }
static BOOLEAN sIommu(void) { return 0; }
static LONG sPower(void *c, BOOLEAN on, ULONG k) { ctx(c); assert(k == 7 && smPower == !on && (on || !smSpace)); smPower = on; return 0; }
void __dsb(int x) { (void)x; }
PMDL MmAllocatePagesForMdlEx(PHYSICAL_ADDRESS l, PHYSICAL_ADDRESS hi, PHYSICAL_ADDRESS s, SIZE_T n, int c, ULONG f) { assert(!l.QuadPart && hi.QuadPart == 0x400000000 && !s.QuadPart && n == TOTAL_SIZE && c == 2 && f == 0x14); pages = 1; pool = malloc(n); memset(pool, 0xcc, n); return &mdlObj; }
void *MmMapLockedPagesSpecifyCache(PMDL m, int a, int c, void *b, ULONG x, ULONG p) { assert(m == &mdlObj && !a && c == 2 && !b && !x && p == 0x40000020); return pool; }
void MmUnmapLockedPages(void *p, PMDL m) { assert(p == pool && m == &mdlObj && !smBacked && !adspMap); }
void MmFreePagesFromMdl(PMDL m) { assert(m == &mdlObj && !smBacked); free(pool); pool = NULL; pages = 0; freed = 1; }
void ExFreePool(void *p) { if (p == &mdlObj) assert(freed); }      // also the interface list of Query (a string constant here)
static void fillSmmu(SMMU_DDI *a) { static const struct { int off, rva; void *f; } T[] = { {0x30, 0x366d0, sBanks}, {0x50, 0x368b0, sCreate}, {0x58, 0x369f0, sFree}, {0x68, 0x36c60, sRes}, {0x78, 0x36f00, sUnres}, {0x90, 0x372a0, sBack}, {0x98, 0x37520, sUnback},
    {0xa0, 0x37650, sAssoc}, {0xa8, 0x37790, sDeassoc}, {0xb0, 0x378c0, sAct}, {0xb8, 0x379f0, sDeact}, {0xc0, 0x37b20, sAddr}, {0x180, 0x39690, sIommu}, {0x198, 0x36590, sPower} };
  UCHAR *m = mmap(NULL, 0x40000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); assert(m != MAP_FAILED); a->Hdr.Size = 0x1A0; a->Hdr.Context = (void *)0x55;
  for (unsigned k = 0; k < sizeof T / sizeof *T; k++) { UCHAR *p = m + T[k].rva; p[0] = 0x48; p[1] = 0xb8; memcpy(p + 2, &T[k].f, 8); p[10] = 0xff; p[11] = 0xe0; *(void **)((UCHAR *)a + T[k].off) = p; } }
// --- ADSP: the exact packets, written down from the Linux structures
static void feed(const void *d, SIZE_T n) { void *p = malloc(n ? n : 1); memcpy(p, d, n); g.Cfg.Rx(H, g.Cfg.Priv, &g, p, n, INTENT_SIZE); }
static short expect(int n, int f) { double v = n < TONE ? lrint(AMPLITUDE * sin(2 * M_PI * 1000 * f / 48000.0)) : 0; if (n == 0) v = (double)(long)(v * f / 960); else if (n == TONE - 1) v = (double)(long)(v * (959 - f) / 960); return (short)v; }
static void deliver(void) { ULONG w[16] = {0}; APR_HDR *a = (void *)w; int i = delivered; ULONG *q = wq[i]; const short *s;
  assert(smBacked && smActive && smPower && adspMap && strm && copp && routed && fmt && afe && !freed && i < wn);
  assert(q[0] >= 0x10010000 && q[0] + 4096 <= 0x10010000 + SHARED_SIZE && (q[0] & 0xfff) == 0 && q[1] == 1 && q[2] == 0xb1 && q[3] == 3840 && q[4] == (ULONG)i);
  pend--; delivered++; due = now + 200000;
  if (mode == WRITE_SILENT && i == 7) { running = 0; return; }
  if (mode == GONE_IN_PLAY && i == 50) { lose(); return; }
  s = (const short *)(pool + (q[0] - 0x10000000));
  for (int f = 0; f < 960; f++) if (s[2 * f] != expect(i, f) || s[2 * f + 1] != expect(i, f)) badSamples++;
  if (i < TONE && earOn()) heard++;
  a->Field = 0x250; a->Size = 20 + 16; a->SrcSvc = a->DstSvc = 7; a->SrcDomain = 4; a->DstDomain = 5; a->SrcPort = a->DstPort = 0x101; a->Token = wtok[i]; a->Opcode = 0x10d99;
  w[5] = q[0]; w[6] = 1; w[7] = 0xb1; w[8] = mode == WRITE_STATUS && i == 20 ? 2 : 0; feed(w, 36); }
NTSTATUS KeWaitForSingleObject(void *e, int a, int b, int c, LARGE_INTEGER *t) { KEVENT *k = e; (void)a; (void)b; (void)c; assert(!g.Lock); if (k->set) { if (k->sync) k->set = 0; return 0; }
  if (!t) { if (closed) abort(); if (!gone) g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); k->set = 0; return 0; }
  { ULONGLONG end = now + (ULONGLONG)-t->QuadPart; if (running && pend && due <= end) { if (due > now) now = due; deliver(); if (k->sync) k->set = 0; return 0; } now = end; } return STATUS_TIMEOUT; }
static void is(const ULONG *p, SIZE_T n, const ULONG *w, SIZE_T k) { assert(n == k && !memcmp(p, w, k)); }
static LONG fTx(void *h, void *pp, const void *d, SIZE_T n, ULONG o) { const APR_HDR *q = d; const ULONG *p = (const ULONG *)d + 5; SIZE_T z = n - 20; ULONG w[16] = {0}; APR_HDR *a = (void *)w; ULONG err = 0;
  assert(h == H && pp && o == 1 && !closed && !gone && q->Field == 0x250 && q->Size == n && q->SrcDomain == 5 && q->DstDomain == 4 && q->SrcSvc == q->DstSvc);
  { ULONG op = q->Opcode; int svc = op == 0x1290c ? 3 : op >= 0x10325 && op <= 0x10327 ? 8 : (op >= 0x10bcd && op <= 0x10db4) ? 7 : 4;
    int sp = svc == 7 && op != 0x10d92 && op != 0x10d94 ? 0x101 : op == 0x10326 || op == 0x10327 ? 0xb030 : 0; assert(q->DstSvc == svc && q->SrcPort == sp && q->DstPort == (op == 0x10327 ? 5 : sp)); }
  g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); a->Field = 0x150; a->SrcSvc = a->DstSvc = q->DstSvc; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = APR_BASIC_RSP; a->Size = 28; w[5] = q->Opcode;
  switch (q->Opcode) {
  case 0x1290c: assert(!z); a->Opcode = 0x1290d; a->Size = 24; w[5] = mode == ADSP_NOT_READY ? 0 : 5; break;
  case 0x100f4: { int i = p[0] - 3; assert(z == 12 && (i == 0 || i == 1) && !memcmp(p + 1, "LPASS_H", 8)); if (mode == VOTE_REFUSED && i) { err = 0x16; break; } votes |= 1 << i; a->Opcode = 0x100f5; a->Size = 24; w[5] = 0x900 + i; break; }
  case 0x100f6: { ULONG i = p[0] - 3; assert(z == 8 && i < 2 && p[1] == 0x900 + i && votes >> i & 1 && !clocks && !mapped && !afe); same(); votes &= ~(1 << i); break; }
  case 0x100f3: { ULONG i = p[8] - 0x30c, on = p[9] != 0, e[12] = {32, 0, 0, 0, 0x1028f, 0x10290, 20, 1, 0x30c + i, on ? 19200000 : 0, 1, on}; assert(i < 2 && votes == 3); is(p, z, e, 48);
    if (!on) { assert(!mapped && !afe); same(); } if (on && mode == CLOCK_REFUSED && i) err = 1; else clocks = on ? clocks | 1 << i : clocks & ~(1 << i); break; }
  case 0x100ef: { ULONG e[16] = {0xb030 | 48 << 16, 0, 0, 0, 0x1020c, 0x102b8, 36, 1, 48000, 16, 2 | 3 << 16}; is(p, z, e, 64); assert(streamR() && clocks == 3); if (mode == CONFIG_REFUSED) err = 2; else afeConfigured = 1; break; }
  case 0x100e5: { ULONG e = 0xb030; is(p, z, &e, 4); assert(afeConfigured && streamR()); if (mode == START_REFUSED) err = 9; else afe = 1; break; }
  case 0x100e6: { ULONG e = 0xb030; is(p, z, &e, 4); assert((!strm || mode == CLOSE_SILENT) && !copp && !(creg[0x300a] & 0x80)); afe = 0; break; }
  case 0x10d92: { ULONG e[5] = {3 | 1 << 16, 0, 0x10010000, 1, SHARED_SIZE}; is(p, z, e, 20); assert(smBacked && smActive && smPower && afe); if (mode == MAP_REFUSED) { err = 1; break; } adspMap = 1; a->Opcode = 0x10d93; a->Size = 24; w[5] = 0xb1; break; }
  case 0x10db3: { ULONG e[4] = {0, 16 << 16, 0x10c68, 0x10da5}; is(p, z, e, 16); assert(adspMap); if (mode == OPENW_REFUSED) { err = 1; break; } strm = 1; break; }
  case 0x10326: { ULONG e[7] = {1 << 16, 0xb030, 0x10312, 2 | 16 << 16, 48000, 0x0201, 0}; is(p, z, e, 28); assert(afe && strm); if (mode == COPP_REFUSED) { err = 4; break; } a->Opcode = 0x10329; a->Size = 28; w[5] = 0; w[6] = 5; copp = 1; break; }
  case 0x10325: { ULONG e[4] = {0, 1, 1 | 1 << 16, 5}; is(p, z, e, 16); assert(copp && strm); if (mode == ROUTE_REFUSED) err = 1; else routed = 1; break; }
  case 0x10d98: { ULONG e[6] = {20, 2 | 16 << 16, 48000, 1, 0x0201, 0}; is(p, z, e, 24); assert(routed); if (mode == FMT_REFUSED) err = 1; else fmt = 1; break; }
  case 0x10dab: { assert(z == 32 && fmt && pend < SLOTS && p[4] == (ULONG)wn && wn < PERIODS && !p[5] && !p[6] && !p[7]); if (mode == WRITE_REFUSED && wn == 12) { err = 7; break; }
    memcpy(wq[wn], p, 32); wtok[wn++] = q->Token; pend++; return 0; }
  case 0x10daa: { ULONG e[3] = {0}; is(p, z, e, 12); assert(pend == SLOTS && fmt && (earOn() || mode == WRITES_IGNORED) && !(M(RXM, 0x400) & 0x10)); if (mode == RUN_REFUSED) { err = 1; break; } running = 1; due = now + 200000; break; }
  case 0x10bcd: assert(!z && strm && (M(RXM, 0x400) & 0x10 || !(maps >> RXM & 1))); running = pend = 0; if (mode == CLOSE_SILENT) return 0; strm = fmt = 0; break;   // muted first
  case 0x10327: assert(!z && copp && (!strm || mode == CLOSE_SILENT)); copp = routed = 0; break;
  case 0x10d94: { ULONG e = 0xb1; is(p, z, &e, 4); assert(!strm && smBacked); adspMap = 0; break; }
  default: abort(); }
  if (a->Opcode == APR_BASIC_RSP) w[6] = err;
  if (mode == STRAY_PACKETS) { ULONG s[8]; for (int i = 0; i < 25; i++) feed("\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", (SIZE_T)i % 24 + 1); memcpy(s, w, 32); ((APR_HDR *)s)->Token = 0; s[6] = 77; feed(s, 28); }
  feed(w, a->Size); if (mode == STRAY_PACKETS) { w[6] = 99; a->Token ^= 1; feed(w, 28); } return 0; }
static LONG fOpen(GLINK_OPEN *c, void **h) { assert(!strcmp(c->RemoteSs, "lpass") && !strcmp(c->Name, "apr_audio_svc") && c->State && c->IntentTimeoutMs); if (mode == OPEN_FAIL) return -4; c->State(H, c->Priv, EV_CONNECTED); *h = H; return 0; }
static LONG fClose(void *h) { assert(h == H && !closed); closed = 1; return 0; }
static LONG fQ(void *h, void *p, SIZE_T n) { assert(h == H && p && n && !g.Lock); return 0; }
static LONG fDone(void *h, const void *p, BOOLEAN r) { (void)r; assert(h == H && !closed); free((void *)p); return 0; }
NTSTATUS IoGetDeviceInterfaces(const GUID *gu, void *p, ULONG f, PWSTR *l) { (void)p; (void)f; assert(gu->a == 0xf9d15453 || gu->a == 0x36079ae4); *l = mode == (gu->a == 0xf9d15453 ? NO_GLINK : NO_SMMU) ? L"" : L"dev"; return 0; }
NTSTATUS IoGetDeviceObjectPointer(UNICODE_STRING *n, ACCESS_MASK a, PFILE_OBJECT *f, PDEVICE_OBJECT *d) { static int x; (void)n; (void)a; *f = *d = &x; return 0; }
NTSTATUS IoCallDriver(PDEVICE_OBJECT d, PIRP i) { GLINK_DDI *a = (void *)i->s.Parameters.QueryInterface.Interface; void **f = &a->LinkRegister; (void)d; assert(i->IoStatus.Status == STATUS_NOT_SUPPORTED && i->s.MinorFunction == 8);
  if (i->s.Parameters.QueryInterface.InterfaceType->a == 0xc178bd17) { assert(i->s.Parameters.QueryInterface.Size == 0x1A0 && i->s.Parameters.QueryInterface.Version == 2); fillSmmu((void *)a); return 0; }
  a->Hdr.Size = 0xC0; for (int k = 0; k < 20; k++) f[k] = (void *)fTx; a->Open = fOpen; a->Close = fClose; a->Tx = fTx; a->QueueRxIntent = fQ; a->RxDone = fDone; return 0; }
NTSTATUS PsCreateSystemThread(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, void *p, void *c, void (*fn)(void *), void *x) { (void)a; (void)o; (void)p; (void)c; *h = H; if (!setjmp(thread_end)) { fn(x); abort(); } return 0; }
int main(int c, char **v) {
  if (c < 2) { printf("%d\n", MODES); return 0; }
  mode = atoi(v[1]); if (mode == TOO_EARLY) now = 1700000000ULL;
  M(TLMM, 0) = mode == PIN_BUSY ? 0x5 : 0x1; M(TLMM, 4) = 0; for (int i = PIN0; i <= PIN5; i++) mem[i][0] = 0x2;
  M(CGCR, 0xa8) = M(CGCR, 0xa0) = 2; M(RXM, 0x400) = 0x04; M(RXM, 0x408) = 0x64; M(RXM, 0x40c) = 0x8f; M(RXM, 0x440) = 0x08; M(RXM, 0x81c) = 0x28; M(RXM, 0x20c) = 0x1c;
  M(RXM, 0x208) = 0x02; M(RXM, 0x21c) = 0x01; memcpy(mem0, mem, sizeof mem);
  UNICODE_STRING r = { L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\m52ear" };
  NTSTATUS s = DriverEntry(NULL, &r);
  if (mode == NO_GLINK || mode == NO_SMMU) { assert(s < 0 && !result); printf("mode %d: ok (not started)\n", mode); return 0; }
  assert(s == 0 && (closed || !g.Handle));
  if (result != want[mode]) { printf("mode %d: result %u stage %u, want %u\n", mode, result, stage, want[mode]); return 1; }
  assert(stage == result && !mapped && !votes && !clocks && !afe);
  assert(M(TLMM, 0) == mem0[TLMM][0] && M(TLMM, 4) == mem0[TLMM][1]);
  if (!gone) { same(); assert(!strm || mode == CLOSE_SILENT); assert(!copp && !(creg[0x300a] & 0x80) && !(creg[0x3008] & 0xc1) && !(creg[0x3408] & 3) && !(creg[0x3409] & 1));
    if (mode != RX_SILENT_LATE) assert(!rreg[0x120] && !rreg[0x130] && !rreg[0x220] && !rreg[0x230]); }
  int keep = gone || mode == CLOSE_SILENT; assert(kept == keep); assert(keep ? !freed : (freed || result < 202 || mode == OTHER_BANK));
  if (result == 100) { assert(delivered == PERIODS && !badSamples && g.Done == PERIODS); if (mode == WRITES_IGNORED) assert(!heard && paOnces == 1); else assert(heard == TONE && paOnces == 1); }
  else if (result >= 225 && mode != GONE_IN_PLAY) assert(!badSamples);
  printf("mode %d: ok (%u, %d broadcasts, %d writes, heard %d)\n", mode, result, broadcasts, wn, heard); return 0; }
