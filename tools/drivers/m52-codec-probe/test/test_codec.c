// Host test: the driver source against a fake GLINK, ADSP, audio block, SoundWire bus and codec. Build: see run.sh
#include <wchar.h>
#include "../m52codec.c"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
enum { OK, NO_GLINK, TOO_EARLY, PIN_BUSY, OPEN_FAIL, NO_CONNECT, ADSP_NOT_READY, VOTE1_REFUSED, VOTE2_REFUSED, VOTE_SILENT, CLOCK1_REFUSED, CLOCK2_REFUSED, PINS_STUCK, MACRO_STUCK, OTHER_VERSION, BUS_READS_FF,
  RESET_HELD_LOW, GATE_STUCK, BUS_DEAD, NO_CODEC, OTHER_DEVICE, SECOND_DEVICE, LATE_CODEC, READ_SILENT, READ_STALE, READ_ALWAYS_STALE, WRONG_CHIP, GONE_AT_PINS, GONE_AT_BUS, GONE_AT_READ, DEVOTE_REFUSED, STRAY_PACKETS, BUSY_BEFORE, RESET_WAS_HIGH, MAP_FAIL, PINS_FF, MACROS_FF, GATE_FF, FREQ_STUCK, MODES };
int derefs; IRP fake_irp; jmp_buf thread_end;
static int mode, closed, votes, clocks, mapped, resets, reads, flushes, maps, gone; static ULONGLONG now = 2000000000ULL; static ULONG stage, result;
static void *H = (void *)0x77; static UCHAR space[BLOCKS][0x2000]; static ULONG mem[BLOCKS][0x800], mem0[BLOCKS][0x800], fifo; static int fifoN; static ULONGLONG freeAt;
static void lose(void) { gone = 1; votes = clocks = 0; g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); }
void RtlInitUnicodeString(UNICODE_STRING *u, PCWSTR s) { u->Buffer = s; }
NTSTATUS ZwSetValueKey(HANDLE h, UNICODE_STRING *n, ULONG t, ULONG ty, void *d, ULONG z) { (void)t; (void)ty; assert(h == (void *)2 && z <= 512 && !g.Lock); volatile UCHAR x = 0; for (ULONG i = 0; i < z; i++) x ^= ((UCHAR *)d)[i];
  if (!wcscmp(n->Buffer, L"Stage")) stage = *(ULONG *)d; if (!wcscmp(n->Buffer, L"ProbeResult")) result = *(ULONG *)d; return 0; }
NTSTATUS ZwOpenKey(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o) { (void)a; (void)o; *h = (void *)4; return 0; }
void ZwClose(HANDLE h) { (void)h; }
ULONGLONG KeQueryInterruptTime(void) { return now; }
NTSTATUS KeDelayExecutionThread(int a, int b, LARGE_INTEGER *t) { (void)a; (void)b; assert(t->QuadPart < 0 && !g.Lock); now += (ULONGLONG)-t->QuadPart; return 0; }
// --- registers: an access without power or clock would hang the phone
static const ULONG phys[BLOCKS] = {0xf153000, 0x33c0000, 0x33c1000, 0x33c2000, 0x33ce000, 0x355a000, 0x3370000, 0x3220000, 0x32a9000, 0x3230000};
void *MmMapIoSpaceEx(PHYSICAL_ADDRESS a, SIZE_T n, ULONG p) { assert(p == 0x204 && n == (a.QuadPart == 0x3230000 ? 0x2000 : 0x1000)); if (mode == MAP_FAIL && a.QuadPart == 0x3220000) return NULL; for (int b = 0; b < BLOCKS; b++) if (phys[b] == a.QuadPart) { assert(!(maps >> b & 1)); maps |= 1 << b; mapped++; return space[b]; } abort(); }
void MmUnmapIoSpace(void *p, SIZE_T n) { for (int b = 0; b < BLOCKS; b++) if (p == space[b]) { assert(n == (b == SWR ? 0x2000 : 0x1000)); mapped--; return; } abort(); }
static int swrClock(void) { return (mem[TX][2] & 3) == 1 && mem[TX][0] & 1 && mem[TX][1] & 1 && (mem[TX][0x24] & 1 || mode == FREQ_STUCK) && mem[VA][0] & 1 && (mem[VA][1] & 3) == 1 && mem[VA][0x20] & 2; }
static int pins(void) { for (int i = 0; i < 4; i++) if ((mem[PIN0 + i][0] & 0x3ff) != (i ? 6 : 4)) return 0; return (mem[SLEW][0] & 0xff) == 0x55; }
static int bus(void) { return swrClock() && pins() && !(mem[CGCR][0x2a] & 2) && mem[SWR][1] == 3 && mem[SWR][0x411] == 2 && mem[SWR][0x407] == 0xf && mem[SWR][0x140] == 1 && mem[SWR][0xc5] == 0x80000007 && (mem[SWR][0x412] >> 17 & 31) == 31 && mode != BUS_DEAD; }
static int codec(void) { return bus() && (mem[TLMM][0] & 0x3ff) == 0x200 && mem[TLMM][1] & 2 && resets == 1 && now >= freeAt + (mode == LATE_CODEC ? 4000000 : 20000) && mode != NO_CODEC; }
static int where(volatile ULONG *r, ULONG *o) { size_t d = (size_t)((UCHAR *)r - space[0]); int b = (int)(d / 0x2000); *o = (ULONG)(d % 0x2000); assert(b < BLOCKS && mapped && maps >> b & 1 && !(*o & 3) && *o < (b == SWR ? 0x2000 : 0x1000));
  if (b != TLMM) assert(votes == 3 && !gone); if (b == VA || b == TX || b == SWR || b == CGCR) assert(clocks == 3); if (b == SWR) assert(swrClock()); return b; }
ULONG READ_REGISTER_ULONG(volatile ULONG *r) { ULONG o; int b = where(r, &o); ULONG v = mem[b][o / 4], dev = mode == SECOND_DEVICE ? 2 : 1;
  if (b == TLMM && o == 4) return (v & ~1u) | (mem[TLMM][0] & 0x200 && v & 2 && mode != RESET_HELD_LOW);
  if ((mode == PINS_FF && b == PIN2) || (mode == MACROS_FF && b == TX) || (mode == GATE_FF && b == CGCR)) return 0xffffffff;
  if (b != SWR) { if (b == SLEW && mode == GONE_AT_PINS) lose(); return v; }
  switch (o) {
  case 0x000: return mode == OTHER_VERSION ? 0x01070000 : mode == BUS_READS_FF ? 0xffffffff : 0x01060000;
  case 0x014: if (mode == GONE_AT_BUS && stage == 10) lose(); return bus();
  case 0x30c: return (ULONG)fifoN << 16;
  case 0x318: assert(fifoN); fifoN = 0; return fifo;
  case 0x1090: return codec() ? (mode == SECOND_DEVICE ? 0x14 : 4) : 0; }
  if (o >= 0x530 && o < 0x590) { ULONG n = (o - 0x530) / 8; if (!codec()) return 0; if (mode == SECOND_DEVICE && n == 1) return o & 4 ? 0x1234000d : 0x01170224; if (n == dev) return o & 4 ? 0x5678000d : mode == OTHER_DEVICE ? 0x01170224 : 0x01170223; return 0; }
  return v; }
static UCHAR creg(USHORT r) { static const UCHAR id[] = {0, 0x0d, 1, 0x17, 2, 0x23}; if (r >= 0x50 && r < 0x56) return id[r - 0x50]; switch (r) { case 0x3401: case 0x3402: return 0; case 0x3403: return mode == WRONG_CHIP ? 0x0a : 0x0d; case 0x3404: return 1; case 0x34b0: return 0x0a; } abort(); }
void WRITE_REGISTER_ULONG(volatile ULONG *r, ULONG v) { ULONG o; int b = where(r, &o);
  assert(!(mode == PINS_FF && b >= PIN0 && b <= SLEW) && !(mode == MACROS_FF && (b == VA || b == TX)) && !(mode == GATE_FF && b == CGCR));
  if ((b == PIN14 && mode == PINS_STUCK) || (b == VA && !o && mode == MACRO_STUCK) || (b == CGCR && mode == GATE_STUCK && !(v & 2) && stage == 10)) return;
  if (b == TLMM) { assert(o <= 4); if (o == 4 && v & 2 && !(mem[b][1] & 2) && stage == 9) { assert(mem[b][0] & 0x200); resets++; freeAt = now; } }
  if (b == CGCR) assert(o == 0xa8);
  if (b == TX && o == 0x90 && (!(mem[TX][0] & 1) || mode == FREQ_STUCK)) return;     // on the phone this bit always reads back as 0
  if (b == SWR) { assert(mode != OTHER_VERSION && mode != BUS_READS_FF); if (o == 0x210) assert(!v); if (o == 0x308) { assert(v == 1); fifoN = 0; flushes++; return; }
    if (o == 0x304) { ULONG dev = mode == SECOND_DEVICE ? 2 : 1; assert(codec() && v >> 24 == 1 && (v >> 20 & 15) == dev && !fifoN); reads++; if (mode == GONE_AT_READ && reads == 4) { lose(); return; } if (mode == READ_SILENT) return;
      ULONG id = v >> 16 & 15; assert(id < 15); if (mode == READ_ALWAYS_STALE || (mode == READ_STALE && reads % 3 == 1)) id ^= 1; fifo = id << 8 | creg((USHORT)v); fifoN = 1; return; }
    assert(o == 4 || o == 0x204 || o == 0x208 || o == 0x210 || o == 0x314 || o == 0x500 || o == 0x101c || o == 0x1044 || o == 0x1048); }
  mem[b][o / 4] = b == TLMM && o == 4 ? v & ~1u : v; }      // the input bit of the pin is read only
// --- ADSP: the exact packets, written down from the Linux structures
static void feed(const void *d, SIZE_T n) { void *p = malloc(n ? n : 1); memcpy(p, d, n); g.Cfg.Rx(H, g.Cfg.Priv, &g, p, n, INTENT_SIZE); }
NTSTATUS KeWaitForSingleObject(void *e, int a, int b, int c, LARGE_INTEGER *t) { KEVENT *k = e; (void)a; (void)b; (void)c; assert(!g.Lock); if (k->set) { if (k->sync) k->set = 0; return 0; }
  if (!t) { if (closed) abort(); g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); k->set = 0; return 0; } now += (ULONGLONG)-t->QuadPart; return STATUS_TIMEOUT; }
static void same(void) { for (int b = 0; b < BLOCKS; b++) if (b != SWR) assert(!memcmp(mem[b], mem0[b], sizeof mem[b])); }
static LONG fTx(void *h, void *pp, const void *d, SIZE_T n, ULONG o) { const APR_HDR *q = d; const ULONG *p = (const ULONG *)d + 5; SIZE_T z = n - 20; ULONG w[16] = {0}; APR_HDR *a = (void *)w; ULONG err = 0;
  assert(h == H && pp && o == 1 && !closed && !gone && q->Field == 0x250 && q->Size == n && q->SrcDomain == 5 && q->DstDomain == 4 && q->SrcSvc == q->DstSvc && q->DstSvc == (q->Opcode == 0x1290c ? 3 : 4) && !q->SrcPort && !q->DstPort);
  g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); a->Field = 0x150; a->SrcSvc = a->DstSvc = q->DstSvc; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = APR_BASIC_RSP; a->Size = 28; w[5] = q->Opcode;
  switch (q->Opcode) {
  case 0x1290c: assert(!z); a->Opcode = 0x1290d; a->Size = 24; w[5] = mode == ADSP_NOT_READY ? 0 : 5; break;
  case 0x100f4: { int i = p[0] - 3; assert(z == 12 && (i == 0 || i == 1) && !memcmp(p + 1, "LPASS_H", 8)); if (mode == VOTE_SILENT) return 0; if (mode == VOTE1_REFUSED + i) { err = 0x16; break; } votes |= 1 << i; a->Opcode = 0x100f5; a->Size = 24; w[5] = 0x900 + i; break; }
  case 0x100f6: { ULONG i = p[0] - 3; assert(z == 8 && i < 2 && p[1] == 0x900 + i && votes >> i & 1 && !clocks && !mapped); same(); votes &= ~(1 << i); if (mode == DEVOTE_REFUSED) err = 1; break; }
  case 0x100f3: { ULONG i = p[8] - 0x30c, on = p[9] != 0, e[12] = {32, 0, 0, 0, 0x1028f, 0x10290, 20, 1, 0x30c + i, on ? 19200000 : 0, 1, on}; assert(i < 2 && z == 48 && !memcmp(p, e, 48) && votes == 3); if (!on) { assert(!mapped); same(); }
    if (on && mode == CLOCK1_REFUSED + (int)i) err = 1; else clocks = on ? clocks | 1 << i : clocks & ~(1 << i); break; }
  default: abort(); }
  if (a->Opcode == APR_BASIC_RSP) w[6] = err;
  if (mode == STRAY_PACKETS) { ULONG s[8]; for (int i = 0; i < 25; i++) feed("\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", (SIZE_T)i % 24 + 1); memcpy(s, w, 32); ((APR_HDR *)s)->Token = 0; s[6] = 77; feed(s, 28); }
  feed(w, a->Size); if (mode == STRAY_PACKETS) { w[6] = 99; a->Token ^= 1; feed(w, 28); } return 0; }
static LONG fOpen(GLINK_OPEN *c, void **h) { assert(!strcmp(c->RemoteSs, "lpass") && !strcmp(c->Name, "apr_audio_svc") && c->State && c->IntentTimeoutMs); if (mode == OPEN_FAIL) return -4; if (mode != NO_CONNECT) c->State(H, c->Priv, EV_CONNECTED); *h = H; return 0; }
static LONG fClose(void *h) { assert(h == H && !closed); closed = 1; return 0; }
static LONG fQ(void *h, void *p, SIZE_T n) { assert(h == H && p && n && !g.Lock); return 0; }
static LONG fDone(void *h, const void *p, BOOLEAN r) { (void)r; assert(h == H && !closed); free((void *)p); return 0; }
NTSTATUS IoGetDeviceInterfaces(const GUID *gu, void *p, ULONG f, PWSTR *l) { (void)p; (void)f; assert(gu->a == 0xf9d15453); *l = mode == NO_GLINK ? L"" : L"dev"; return 0; }
NTSTATUS IoGetDeviceObjectPointer(UNICODE_STRING *n, ACCESS_MASK a, PFILE_OBJECT *f, PDEVICE_OBJECT *d) { static int x; (void)n; (void)a; *f = *d = &x; return 0; }
NTSTATUS IoCallDriver(PDEVICE_OBJECT d, PIRP i) { GLINK_DDI *a = (void *)i->s.Parameters.QueryInterface.Interface; void **f = &a->LinkRegister; (void)d; a->Hdr.Size = 0xC0; for (int k = 0; k < 20; k++) f[k] = (void *)fTx; a->Open = fOpen; a->Close = fClose; a->Tx = fTx; a->QueueRxIntent = fQ; a->RxDone = fDone; return 0; }
NTSTATUS PsCreateSystemThread(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, void *p, void *c, void (*fn)(void *), void *x) { (void)a; (void)o; (void)p; (void)c; *h = H; if (!setjmp(thread_end)) { fn(x); abort(); } return 0; }
int main(int c, char **v) { static const ULONG want[MODES] = {100, 0, 201, 201, 202, 202, 203, 204, 204, 204, 205, 205, 206, 207, 208, 208, 209, 210, 210, 211, 211, 100, 100, 212, 100, 212, 212, 206, 211, 212, 100, 100, 100, 100, 207, 206, 207, 210, 100};
  UNICODE_STRING u = {0}; NTSTATUS s; ULONGLONG t0; if (c < 2) { printf("%d\n", MODES); return 0; }
  setbuf(stdout, NULL); mode = atoi(v[1]); if (mode == TOO_EARLY) now = 1000000000ULL; t0 = now;
  mem[TLMM][0] = mode == PIN_BUSY ? 0x3c4 : 0x3c0; mem[TLMM][1] = mode == RESET_WAS_HIGH ? 2 : 0; for (int i = 0; i < 4; i++) mem[PIN0 + i][0] = 0x401; mem[SLEW][0] = 0xabc00000; mem[CGCR][0x2a] = 0x3; mem[SWR][0x412] = 0x2000; if (mode == BUSY_BEFORE) { mem[VA][0] = mem[VA][1] = 1; mem[TX][2] = 1; }
  memcpy(mem0, mem, sizeof mem); s = DriverEntry(NULL, &u);
  printf("mode %2d status %08x stage %3u resets %d reads %2d flushes %d cmds %2u undo %2u time %llu ms\n", mode, (unsigned)s, stage, resets, reads, flushes, g.Cmds, g.Olds, (unsigned long long)(now - t0) / 10000);
  assert((s < 0) == (mode == NO_GLINK) && stage == result && stage == want[mode]); assert(!votes && !clocks && !mapped && g.Head == g.Tail && now - t0 < 250000000ULL);
  assert(!memcmp(mem[TLMM], mem0[TLMM], sizeof mem[0])); if (!gone) { same(); assert(!mem[SWR][1] && !mem[SWR][0x411]); } if (stage == 100) assert(resets == 1 && reads >= 11); return 0; }
