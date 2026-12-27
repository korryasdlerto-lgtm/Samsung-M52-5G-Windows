// Host test: the driver source against a fake GLINK, ADSP, system MMU, amplifier and pin registers. Build: see run.sh
#include <wchar.h>
#include <sys/mman.h>
#include "../m52melody.c"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
enum { OK, NO_GLINK, NO_AMP, OTHER_CHIP, OPEN_FAIL, NO_CONNECT, ADSP_NOT_READY, VOTE1_REFUSED, VOTE2_REFUSED, VOTE_SILENT, PINS_STUCK, CLOCK_REFUSED, CONFIG_REFUSED, START_REFUSED,
  AMP_SECOND_TRY, AMP_NO_CLOCK, AMP_MISMATCH, AMP_NACK, AMP_HANG, WRITE_REFUSED, WRITE_SILENT, GONE_IN_PLAY, AMP_READ_DEAD_AT_OFF, STOP_REFUSED, STRAY_PACKETS,
  NO_SMMU, OTHER_SMMU, IOMMU_MODE, OTHER_BANK, NO_PAGES, SPACE_FAIL, ASSOC_BUSY, ACTIVATE_FAIL, RANGE_FAIL, BACK_FAIL, BAD_ADDRESS, STREAM_BYPASS, STREAM_OTHER_BANK, STREAM_MISSING, BANK_OFF, BANK_FAULT,
  MAP_REFUSED, MAP_SILENT, OPENW_REFUSED, OPENW_SILENT, COPP_REFUSED, COPP_BAD, ROUTE_REFUSED, FORMAT_REFUSED, RUN_REFUSED, DONE_STATUS, DONE_ORDER, CLOSE_SILENT, UNMAP_SILENT, UNBACK_FAIL, MODES };
int derefs; IRP fake_irp; jmp_buf thread_end; static int mode, closed, votes, portOn, clockOn, i2c, tries, mapped, maxGain; static ULONGLONG now; static ULONG stage, result, pin[4][2] = {{0x3c1, 0}, {0x5, 0}, {0x3c1, 1}, {0x80000005, 0}}, pin0[4]; static USHORT reg[256];
static int smPower, smSpace, smAssoc, smActive, smRange, smBacked, pages, freed, adspMap, strm, copp, routed, fmt, running, pend, played, kept; static ULONGLONG due; static short *pool; static int mdlObj; static UCHAR global[0x1000], bank[0x1000];
static void *H = (void *)0x77; static UCHAR space[0x4000]; static int powered(void) { return votes == 3 && !g.RemoteGone; }
void RtlInitUnicodeString(UNICODE_STRING *u, PCWSTR s) { u->Buffer = s; }
NTSTATUS ZwSetValueKey(HANDLE h, UNICODE_STRING *n, ULONG t, ULONG ty, void *d, ULONG z) { (void)t; (void)ty; assert(h == (void *)2 && z <= 512 && !g.Lock); if (!wcscmp(n->Buffer, L"Stage")) stage = *(ULONG *)d; if (!wcscmp(n->Buffer, L"MemoryKept")) kept = *(ULONG *)d; if (!wcscmp(n->Buffer, L"PlayResult")) result = *(ULONG *)d; return 0; }
NTSTATUS ZwOpenKey(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o) { (void)a; if (o->n->Buffer && wcsstr(o->n->Buffer, L"M52A9878") && mode == NO_AMP) return 0xC0000034; *h = (void *)4; return 0; }
void ZwClose(HANDLE h) { (void)h; }
ULONGLONG KeQueryInterruptTime(void) { return now; }
NTSTATUS KeDelayExecutionThread(int a, int b, LARGE_INTEGER *t) { (void)a; (void)b; assert(t->QuadPart < 0 && !g.Lock); now += (ULONGLONG)-t->QuadPart; return 0; }
// --- amplifier: values chosen so that the correct sequence ends in the registers read in Linux
static void chipReset(void) { memset(reg, 0, sizeof reg); reg[0] = 0x0201; reg[1] = 0x2e88; reg[3] = mode == OTHER_CHIP ? 0x2a78 : 0x1a78; reg[0x20] = 0xf89d; reg[0x21] = 0xc000; reg[0x22] = 0x0400; reg[0x23] = 2; reg[0x26] = 0xf00f; reg[0xfb] = 0x1234; reg[0x10] = 0x17; tries++; }
static void chipWrite(UCHAR r, USHORT v) { assert(r != 3); if (r == 0 && v == 2) { chipReset(); return; } assert(r == 0x0f || r == 0xa0 || r == 0xa1 || reg[0xa0] == (0x1234 ^ 0x5a) || r == 0); reg[r] = v;
  if (r == 0x52 && mode == AMP_MISMATCH) reg[r] = 0x587c; int clk = portOn && clockOn && !(reg[0] & 1) && (reg[1] & 4) && mode != AMP_NO_CLOCK && !(mode == AMP_SECOND_TRY && tries < 3); reg[0x10] = clk ? 0x56 : 0x16;
  if (reg[0] & 8) { int gain = reg[0x52] >> 5 & 255; assert(clk && powered() && reg[0x20] == 0x2883 && reg[0x21] == 0xc1f0 && reg[0x22] == 0x045c && reg[0x23] == 0x19 && reg[0x70] == 0xb7fa); if (gain > maxGain) maxGain = gain; } }
static int dead(void) { return mode == AMP_READ_DEAD_AT_OFF && stage >= 20; }
static NTSTATUS bus(IO_STATUS_BLOCK *io, ULONG n) { i2c++; io->Information = n; io->Status = 0; if (mode == AMP_NACK && i2c > 20 && i2c < 400 && i2c % 7 == 0) { io->Status = (NTSTATUS)0xC000000E; io->Information = 0; } return STATUS_PENDING; }
NTSTATUS ZwWriteFile(HANDLE h, HANDLE e, void *x, void *y, IO_STATUS_BLOCK *io, void *b, ULONG n, LARGE_INTEGER *o, ULONG *k) { UCHAR *p = b; (void)e; (void)x; (void)y; (void)k; assert(h == (void *)6 && n == 3 && o && !o->QuadPart && !g.Stuck); bus(io, 3); if (!io->Status && !(mode == AMP_HANG && stage == 17)) chipWrite(p[0], (USHORT)(p[1] << 8 | p[2])); return STATUS_PENDING; }
NTSTATUS ZwWaitForSingleObject(HANDLE h, int a, LARGE_INTEGER *t) { (void)h; (void)a; assert(t->QuadPart == -30000000); return mode == AMP_HANG && stage == 17 ? STATUS_TIMEOUT : 0; }
static const UCHAR cfg[] = {1,0,0,0,0xf,0,0,0,0,0,0,0,1,0,1,0,2,0,0,0,0x84,0,0,0,2,1,0,0,0x1e,0,0,0,0,0,0,0,0,0,0,0,2,1,0x10,0,0xf,4,0,0,0xf,4,0,0,0xff,0xff,0xff,0xff,0,0,0,0};
NTSTATUS ZwQueryValueKey(HANDLE h, UNICODE_STRING *n, int c, void *o, ULONG z, ULONG *l) { KEY_VALUE_PARTIAL_INFORMATION *v = o; (void)h; (void)c; assert(!wcscmp(n->Buffer, L"BootConfig") && z > sizeof cfg + 12); v->DataLength = sizeof cfg; memcpy(v->Data, cfg, sizeof cfg); *l = sizeof cfg + 12; return 0; }
NTSTATUS ZwCreateFile(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, IO_STATUS_BLOCK *io, void *s, ULONG b, ULONG c, ULONG d, ULONG e, void *f, ULONG k) { (void)a; (void)io; (void)s; (void)b; (void)c; (void)d; (void)f; (void)k; assert(!e); *h = !wcscmp(o->n->Buffer, L"\\Device\\RESOURCE_HUB") ? (void *)5 : (void *)6; return 0; }
NTSTATUS ZwDeviceIoControlFile(HANDLE h, HANDLE ev, void *x, void *y, IO_STATUS_BLOCK *io, ULONG code, void *in, ULONG n, void *out, ULONG z) { (void)ev; (void)x; (void)y; (void)n; (void)z; assert(!g.Stuck);
  if (code == IOCTL_RH_QUERY_CONNECTION_PROPERTIES) { RH_QUERY_CONNECTION_PROPERTIES_OUTPUT_BUFFER *o = out; UCHAR d[40] = {0x8e,25,0,2,0,1,2,0,0,1,6,0,0x80,0x1a,6,0,0x34,0}; assert(h == (void *)5); strcpy((char *)d + 18, "\\_SB.I2C2"); o->Version = 1; o->PropertiesLength = 28; memcpy(o->ConnectionProperties, d, 28); io->Status = 0; return 0; }
  SPB_TRANSFER_LIST_ENTRY *e = ((SPB_TRANSFER_LIST *)in)->Transfers; assert(h == (void *)6 && code == IOCTL_SPB_EXECUTE_SEQUENCE); bus(io, 3); if (dead()) io->Status = (NTSTATUS)0xC000000E;
  if (!io->Status) { USHORT v = reg[*(UCHAR *)e[0].Buffer]; UCHAR *p = e[1].Buffer; p[0] = (UCHAR)(v >> 8); p[1] = (UCHAR)v; } return STATUS_PENDING; }
// --- pins: an access without power would reset the phone
void *MmMapIoSpaceEx(PHYSICAL_ADDRESS a, SIZE_T n, ULONG p) { if (a.QuadPart == 0x15000000 || a.QuadPart == 0x15096000) { assert(n == 0x1000 && p == 0x202 && smPower); return a.QuadPart == 0x15000000 ? global : bank; } assert(a.QuadPart == 0x33c6000 && n == 0x4000 && p == 0x204); mapped++; return space; }
void MmUnmapIoSpace(void *p, SIZE_T n) { if (p == global || p == bank) { assert(n == 0x1000); return; } assert(p == space && n == 0x4000); mapped--; }
static ULONG *pr(volatile ULONG *r) { size_t o = (size_t)((UCHAR *)r - space); assert(powered() && mapped && o < 0x4000 && (o & 0xfff) <= 4); return &pin[o >> 12][(o & 4) >> 2]; }
static ULONG mmu(size_t o, int b) { assert(smPower); if (b) { assert(o <= 0x64); return o == 0 ? (smActive && mode != BANK_OFF ? 0xe9 : 0xe8) : o == 0x20 ? 0x81234000 : o == 0x24 ? 0x170001 : o == 0x58 ? (mode == BANK_FAULT ? 0x402 : 0x400) : o == 0x60 ? 0xfebfe9bf : 0; }
  if (o == 0x20) return 0x7c0f3e50; if (o == 0x24) return 0x60000c57; assert((o >= 0x800 && o < 0x940) || (o >= 0xc00 && o < 0xd40)); int i = (o & 0x3ff) / 4;
  if (o < 0xc00) return i == 7 && mode != STREAM_MISSING ? 0x80001801 : i == 8 ? 0x80031804 : i == 9 ? 0x00001801 : 0x80000000 | (0x300 + i); return i == 7 ? (mode == STREAM_BYPASS ? 0x10000 : mode == STREAM_OTHER_BANK ? 0x17 : 0x16) : 0x20000; }
ULONG READ_REGISTER_ULONG(volatile ULONG *r) { UCHAR *p = (UCHAR *)r; if (p >= global && p < global + 0x1000) return mmu(p - global, 0); if (p >= bank && p < bank + 0x1000) return mmu(p - bank, 1); return *pr(r); }
void WRITE_REGISTER_ULONG(volatile ULONG *r, ULONG v) { if (mode == PINS_STUCK && r == (void *)(space + 0x3000)) { pr(r); return; } *pr(r) = v; }
// --- ADSP: the exact packets, written down from the Linux structures
static void feed(const void *d, SIZE_T n) { void *p = malloc(n ? n : 1); memcpy(p, d, n); g.Cfg.Rx(H, g.Cfg.Priv, &g, p, n, INTENT_SIZE); }
static void finish(void);
NTSTATUS KeWaitForSingleObject(void *e, int a, int b, int c, LARGE_INTEGER *t) { KEVENT *k = e; (void)a; (void)b; (void)c; assert(!g.Lock); if (k->set) { if (k->sync) k->set = 0; return 0; }
  if (!t) { if (closed) abort(); g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); k->set = 0; return 0; } { ULONGLONG end = now + (ULONGLONG)-t->QuadPart; if (running && pend && due <= end) { if (due > now) now = due; finish(); if (k->sync) k->set = 0; return 0; } now = end; } return STATUS_TIMEOUT; }
static void is(const ULONG *p, SIZE_T n, const ULONG *w, SIZE_T k) { assert(n == k && !memcmp(p, w, k)); }
static ULONG wq[64][8], wtok[64]; static int wsent;
static void finish(void) { ULONG w[9] = {0}; APR_HDR *a = (void *)w; int i = played; assert(smBacked && smActive && smPower && adspMap && strm && copp && routed && fmt && !freed && (mode == AMP_HANG || reg[0] & 8));
  assert(wq[i][0] == 0x10000000u + 0x10000 + i * 16384 && wq[i][0] + 16384 <= 0x10000000u + TOTAL_SIZE - 0x10000); pend--; played++; due = now + 1706666;
  if (mode == WRITE_SILENT && i == 5) { running = 0; return; } if (mode == GONE_IN_PLAY && i == 5) { portOn = clockOn = votes = running = strm = copp = adspMap = 0; g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); return; }
  a->Field = 0x250; a->Size = 36; a->SrcSvc = a->DstSvc = 7; a->SrcDomain = 4; a->DstDomain = 5; a->SrcPort = a->DstPort = 0x101; a->Token = wtok[mode == DONE_ORDER && i == 3 ? 4 : i]; a->Opcode = 0x10d99; w[5] = wq[i][0]; w[6] = 1; w[7] = 0xb1; w[8] = mode == DONE_STATUS && i == 3 ? 9 : 0; feed(w, 36); }
static LONG fTx(void *h, void *pp, const void *d, SIZE_T n, ULONG o) { const APR_HDR *q = d; const ULONG *p = (const ULONG *)d + 5; SIZE_T z = n - 20; ULONG w[16] = {0}; APR_HDR *a = (void *)w; ULONG err = 0;
  assert(h == H && pp && o == 1 && !closed && q->Field == 0x250 && q->Size == n && q->SrcDomain == 5 && q->DstDomain == 4 && q->SrcSvc == q->DstSvc);
  { int o2 = q->Opcode, svc = o2 == 0x1290c ? 3 : o2 >= 0x10325 && o2 <= 0x10327 ? 8 : o2 >= 0x10bcd && o2 <= 0x10db3 ? 7 : 4, port = svc == 7 && o2 != 0x10d92 && o2 != 0x10d94 ? 0x101 : o2 == 0x10326 || o2 == 0x10327 ? 0x1016 : 0; assert(q->DstSvc == svc && q->SrcPort == port && q->DstPort == (o2 == 0x10327 ? 5 : port)); }
  g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); a->Field = 0x150; a->SrcSvc = a->DstSvc = q->DstSvc; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = APR_BASIC_RSP; a->Size = 28; w[5] = q->Opcode;
  switch (q->Opcode) {
  case 0x1290c: assert(!z); a->Opcode = 0x1290d; a->Size = 24; w[5] = mode == ADSP_NOT_READY ? 0 : 5; break;
  case 0x100f4: { int i = p[0] - 3; assert(z == 12 && (i == 0 || i == 1) && !memcmp(p + 1, "LPASS_H", 8)); if (mode == VOTE_SILENT) return 0; if (mode == VOTE1_REFUSED + i) { err = 0x16; break; } votes |= 1 << i; a->Opcode = 0x100f5; a->Size = 24; w[5] = 0x900 + i; break; }
  case 0x100f6: { ULONG i = p[0] - 3; assert(z == 8 && i < 2 && p[1] == 0x900 + i && votes >> i & 1 && !portOn && !clockOn && !mapped); for (int k = 0; k < 4; k++) assert(pin[k][0] == pin0[k]); votes &= ~(1 << i); break; }
  case 0x100f3: { ULONG on = p[9] != 0, e[12] = {32, 0, 0, 0, 0x1028f, 0x10290, 20, 1, 0x10b, on ? 3072000 : 0, 1, on}; is(p, z, e, 48); assert(votes == 3); if (on && mode == CLOCK_REFUSED) err = 1; else clockOn = on; break; }
  case 0x100ef: { ULONG e[16] = {0x1016 | 48 << 16, 0, 0, 0, 0x1020c, 0x1020d, 36, 1, 24 | 2 << 16, 0 | 1 << 16, 48000}; is(p, z, e, 64); if (mode == CONFIG_REFUSED) err = 2; break; }
  case 0x100e5: { ULONG e = 0x1016; is(p, z, &e, 4); assert(clockOn); if (mode == START_REFUSED) err = 9; else portOn = 1; break; }
  case 0x100e6: { ULONG e = 0x1016; is(p, z, &e, 4); if (mode == STOP_REFUSED) err = 5; portOn = 0; break; }
  case 0x10d92: { ULONG e[5] = {3 | 1 << 16, 0, 0x10010000, 1, 24 * 16384}; is(p, z, e, 20); assert(smBacked && smActive && smPower); if (mode == MAP_SILENT) { adspMap = 1; return 0; } if (mode == MAP_REFUSED) { err = 1; break; } adspMap = 1; a->Opcode = 0x10d93; a->Size = 24; w[5] = 0xb1; break; }
  case 0x10db3: { ULONG e[4] = {0, 16 << 16, 0x10c68, 0x10da5}; is(p, z, e, 16); if (mode == OPENW_REFUSED) { err = 1; break; } strm = 1; if (mode == OPENW_SILENT) return 0; break; }
  case 0x10326: { ULONG e[7] = {1 << 16, 0x1016, 0x10312, 1 | 24 << 16, 48000, 3, 0}; is(p, z, e, 28); assert(portOn); if (mode == COPP_REFUSED) { err = 4; break; } a->Opcode = 0x10329; a->Size = 28; w[5] = mode == COPP_BAD ? 2 : 0; w[6] = mode == COPP_BAD ? 0xff : 5; if (mode != COPP_BAD) copp = 1; break; }
  case 0x10325: { ULONG e[4] = {0, 1, 1 | 1 << 16, 5}; is(p, z, e, 16); assert(copp && strm); if (mode == ROUTE_REFUSED) err = 1; else routed = 1; break; }
  case 0x10d98: { ULONG e[6] = {20, 1 | 16 << 16, 48000, 1, 3, 0}; is(p, z, e, 24); assert(strm && routed); if (mode == FORMAT_REFUSED) err = 1; else fmt = 1; break; }
  case 0x10dab: { assert(z == 32 && fmt && p[1] == 1 && p[2] == 0xb1 && p[3] == 16384 && p[4] == (ULONG)wsent && !p[5] && !p[6] && !p[7] && pend < 4 && reg[0] & 8); if (mode == WRITE_REFUSED && wsent == 6) { err = 7; break; } memcpy(wq[wsent], p, 32); wtok[wsent++] = q->Token; pend++; return 0; }
  case 0x10daa: { ULONG e[3] = {0}; is(p, z, e, 12); assert(pend == 4); if (mode == RUN_REFUSED) { err = 1; break; } running = 1; due = now + 1706666; break; }
  case 0x10bcd: assert(!z && strm && (mode == AMP_HANG || !(reg[0] & 8))); running = pend = 0; if (mode == CLOSE_SILENT) return 0; strm = 0; break;
  case 0x10327: assert(!z && copp); copp = 0; break;
  case 0x10d94: { ULONG e = 0xb1; is(p, z, &e, 4); assert(!strm && smBacked); if (mode == UNMAP_SILENT) return 0; adspMap = 0; break; }
  default: abort(); }
  if (a->Opcode == APR_BASIC_RSP) w[6] = err;
  if (mode == STRAY_PACKETS) { ULONG s[8]; for (int i = 0; i < 25; i++) feed("\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", (SIZE_T)i % 24 + 1); memcpy(s, w, 32); ((APR_HDR *)s)->Token = 0; s[6] = 77; feed(s, 28); }
  feed(w, a->Size); if (mode == STRAY_PACKETS) { w[6] = 99; a->Token ^= 1; feed(w, 28); } return 0; }
static LONG fOpen(GLINK_OPEN *c, void **h) { assert(!strcmp(c->RemoteSs, "lpass") && !strcmp(c->Name, "apr_audio_svc") && c->State && c->IntentTimeoutMs); if (mode == OPEN_FAIL) return -4; if (mode != NO_CONNECT) c->State(H, c->Priv, EV_CONNECTED); *h = H; return 0; }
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
static LONG sUnback(void *r) { assert(r == &smRange && smBacked && !adspMap && !strm && smPower); if (mode == UNBACK_FAIL) return (LONG)0xC0000001; smBacked = 0; return 0; }
static LONG sUnres(void *r) { assert(r == &smRange && smRange && !smBacked); smRange = 0; return 0; }
static LONG sDeact(void *a) { assert(a == &smAssoc && smActive && !smRange && smPower); smActive = 0; return 0; }
static LONG sDeassoc(void *a) { assert(a == &smAssoc && smAssoc && !smActive); smAssoc = 0; return 0; }
static LONG sFree(void *s) { assert(s == &smSpace && smSpace && !smAssoc && !smRange); smSpace = 0; return 0; }
static BOOLEAN sIommu(void) { return mode == IOMMU_MODE; }
static LONG sPower(void *c, BOOLEAN on, ULONG k) { ctx(c); assert(k == 7 && smPower == !on && (on || !smSpace)); smPower = on; return 0; }
void __dsb(int x) { (void)x; }
PMDL MmAllocatePagesForMdlEx(PHYSICAL_ADDRESS l, PHYSICAL_ADDRESS hi, PHYSICAL_ADDRESS s, SIZE_T n, int c, ULONG f) { assert(!l.QuadPart && hi.QuadPart == 0x400000000 && !s.QuadPart && n == TOTAL_SIZE && c == 2 && f == 0x14); if (mode == NO_PAGES) return NULL; pages = 1; pool = malloc(n); memset(pool, 0xcc, n); return &mdlObj; }
void *MmMapLockedPagesSpecifyCache(PMDL m, int a, int c, void *b, ULONG x, ULONG p) { assert(m == &mdlObj && !a && c == 2 && !b && !x && p == 0x40000020); return pool; }
static void dump(void) { const char *f = getenv("MELODY_OUT"); if (f && mode == OK) { FILE *o = fopen(f, "wb"); fwrite(pool, 1, TOTAL_SIZE, o); fclose(o); } }
void MmUnmapLockedPages(void *p, PMDL m) { assert(p == pool && m == &mdlObj && !smBacked && !adspMap); dump(); } void MmFreePagesFromMdl(PMDL m) { assert(m == &mdlObj && !smBacked); free(pool); pages = 0; freed = 1; } void ExFreePool(void *p) { assert(p != &mdlObj || freed); }
// The driver checks the distances between the functions, so they get jump stubs at the real distances (x86-64 host).
static void fillSmmu(SMMU_DDI *a) { static const struct { int off, rva; void *f; } T[] = { {0x30, 0x366d0, sBanks}, {0x50, 0x368b0, sCreate}, {0x58, 0x369f0, sFree}, {0x68, 0x36c60, sRes}, {0x78, 0x36f00, sUnres}, {0x90, 0x372a0, sBack}, {0x98, 0x37520, sUnback},
    {0xa0, 0x37650, sAssoc}, {0xa8, 0x37790, sDeassoc}, {0xb0, 0x378c0, sAct}, {0xb8, 0x379f0, sDeact}, {0xc0, 0x37b20, sAddr}, {0x180, 0x39690, sIommu}, {0x198, 0x36590, sPower} };
  UCHAR *m = mmap(NULL, 0x40000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); assert(m != MAP_FAILED); a->Hdr.Size = 0x1A0; a->Hdr.Context = (void *)0x55;
  for (unsigned k = 0; k < sizeof T / sizeof *T; k++) { UCHAR *p = m + T[k].rva + (mode == OTHER_SMMU && T[k].off == 0x90 ? 16 : 0); p[0] = 0x48; p[1] = 0xb8; memcpy(p + 2, &T[k].f, 8); p[10] = 0xff; p[11] = 0xe0; *(void **)((UCHAR *)a + T[k].off) = p; } }
NTSTATUS IoCallDriver(PDEVICE_OBJECT d, PIRP i) { GLINK_DDI *a = (void *)i->s.Parameters.QueryInterface.Interface; void **f = &a->LinkRegister; (void)d; assert(i->IoStatus.Status == STATUS_NOT_SUPPORTED && i->s.MinorFunction == 8); if (i->s.Parameters.QueryInterface.InterfaceType->a == 0xc178bd17) { assert(i->s.Parameters.QueryInterface.Size == 0x1A0 && i->s.Parameters.QueryInterface.Version == 2); fillSmmu((void *)a); return 0; } a->Hdr.Size = 0xC0; for (int k = 0; k < 20; k++) f[k] = (void *)fTx; a->Open = fOpen; a->Close = fClose; a->Tx = fTx; a->QueueRxIntent = fQ; a->RxDone = fDone; return 0; }
NTSTATUS PsCreateSystemThread(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, void *p, void *c, void (*fn)(void *), void *x) { (void)a; (void)o; (void)p; (void)c; *h = H; if (!setjmp(thread_end)) { fn(x); abort(); } return 0; }
int main(int c, char **v) { static const ULONG want[MODES] = { [OK] = 100, [NO_AMP] = 201, [OTHER_CHIP] = 201, [OPEN_FAIL] = 203, [NO_CONNECT] = 203, [ADSP_NOT_READY] = 204, [VOTE1_REFUSED] = 205, [VOTE2_REFUSED] = 205, [VOTE_SILENT] = 205, [PINS_STUCK] = 206,
    [CLOCK_REFUSED] = 207, [CONFIG_REFUSED] = 208, [START_REFUSED] = 209, [AMP_SECOND_TRY] = 100, [AMP_NO_CLOCK] = 215, [AMP_MISMATCH] = 215, [AMP_HANG] = 217, [WRITE_REFUSED] = 217, [WRITE_SILENT] = 217, [GONE_IN_PLAY] = 217, [AMP_READ_DEAD_AT_OFF] = 100,
    [STOP_REFUSED] = 100, [STRAY_PACKETS] = 100, [IOMMU_MODE] = 202, [OTHER_BANK] = 202, [NO_PAGES] = 202, [SPACE_FAIL] = 202, [ASSOC_BUSY] = 202, [ACTIVATE_FAIL] = 202, [RANGE_FAIL] = 202, [BACK_FAIL] = 202, [BAD_ADDRESS] = 202, [STREAM_BYPASS] = 202,
    [STREAM_OTHER_BANK] = 202, [STREAM_MISSING] = 202, [BANK_OFF] = 202, [BANK_FAULT] = 202, [MAP_REFUSED] = 210, [MAP_SILENT] = 210, [OPENW_REFUSED] = 211, [OPENW_SILENT] = 211, [COPP_REFUSED] = 212, [COPP_BAD] = 212, [ROUTE_REFUSED] = 213, [FORMAT_REFUSED] = 214,
    [RUN_REFUSED] = 216, [DONE_STATUS] = 217, [DONE_ORDER] = 217, [CLOSE_SILENT] = 100, [UNMAP_SILENT] = 100, [UNBACK_FAIL] = 100 }; UNICODE_STRING u = {0}; NTSTATUS s; int keep;
  if (c < 2) { printf("%d\n", MODES); return 0; }
  setbuf(stdout, NULL); mode = atoi(v[1]); for (int i = 0; i < 4; i++) pin0[i] = pin[i][0]; chipReset(); s = DriverEntry(NULL, &u);
  printf("mode %2d status %08x stage %3u played %2d cmds %2u gain %d kept %d time %llu ms\n", mode, (unsigned)s, stage, played, g.Cmds, maxGain, kept, (unsigned long long)now / 10000);
  assert((s < 0) == (mode == NO_GLINK || mode == NO_SMMU || mode == OTHER_SMMU) && stage == result); if (want[mode]) assert(stage == want[mode]); if (s < 0) { assert(!pages && !smPower); return 0; }
  assert(!votes && !portOn && !clockOn && !mapped && !copp && g.Head == g.Tail && maxGain <= 48); if (mode != GONE_IN_PLAY) for (int i = 0; i < 4; i++) assert(pin[i][0] == pin0[i]);
  keep = mode == GONE_IN_PLAY || mode == MAP_SILENT || mode == CLOSE_SILENT || mode == UNMAP_SILENT || mode == UNBACK_FAIL; assert(kept == keep);
  if (keep) assert(pages && !freed && smBacked && smActive && smPower); else assert(!pages && !smPower && !smSpace && !smAssoc && !smActive && !smRange && !smBacked && !adspMap && !strm);
  if (mode != AMP_HANG) assert((reg[0] & 9) == 1); if (stage == 100) assert(played == 24 && maxGain == 48); if (stage > 200 && stage < 217) assert(!played); if (stage > 200 && stage < 215) assert(tries == 1 && reg[0] == 0x201); assert(now < 600000000ULL); return 0; }
