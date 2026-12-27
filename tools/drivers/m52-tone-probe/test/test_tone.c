// Host test: the driver source against a fake GLINK, ADSP, amplifier and pin registers. Build: see run.sh
#include <wchar.h>
#include "../m52tone.c"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
enum { OK, NO_GLINK, NO_AMP, OTHER_CHIP, OPEN_FAIL, NO_CONNECT, ADSP_NOT_READY, VOTE1_REFUSED, VOTE2_REFUSED, VOTE_SILENT, PINS_STUCK, CLOCK_REFUSED, CONFIG_REFUSED, START_REFUSED,
  AMP_SECOND_TRY, AMP_NO_CLOCK, AMP_MISMATCH, AMP_NACK, AMP_HANG, BEEP_REFUSED, BEEP_SILENT, GONE_IN_BEEP, AMP_READ_DEAD_AT_OFF, STOP_REFUSED, STRAY_PACKETS, MODES };
int derefs; IRP fake_irp; jmp_buf thread_end; static int mode, closed, votes, dtmf, portOn, clockOn, i2c, tries, mapped, maxGain; static ULONGLONG now; static ULONG stage, result, pin[4][2] = {{0x3c1, 0}, {0x5, 0}, {0x3c1, 1}, {0x80000005, 0}}, pin0[4]; static USHORT reg[256];
static void *H = (void *)0x77; static UCHAR space[0x4000]; static int powered(void) { return votes == 3 && !g.RemoteGone; }
void RtlInitUnicodeString(UNICODE_STRING *u, PCWSTR s) { u->Buffer = s; }
NTSTATUS ZwSetValueKey(HANDLE h, UNICODE_STRING *n, ULONG t, ULONG ty, void *d, ULONG z) { (void)t; (void)ty; assert(h == (void *)2 && z <= 512 && !g.Lock); if (!wcscmp(n->Buffer, L"Stage")) stage = *(ULONG *)d; if (!wcscmp(n->Buffer, L"PlayResult")) result = *(ULONG *)d; return 0; }
NTSTATUS ZwOpenKey(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o) { (void)a; if (o->n->Buffer && wcsstr(o->n->Buffer, L"M52A9878") && mode == NO_AMP) return 0xC0000034; *h = (void *)4; return 0; }
void ZwClose(HANDLE h) { (void)h; }
ULONGLONG KeQueryInterruptTime(void) { return now; }
NTSTATUS KeDelayExecutionThread(int a, int b, LARGE_INTEGER *t) { (void)a; (void)b; assert(t->QuadPart < 0 && !g.Lock); now += (ULONGLONG)-t->QuadPart; return 0; }
// --- amplifier: values chosen so that the correct sequence ends in the registers read in Linux
static void chipReset(void) { memset(reg, 0, sizeof reg); reg[0] = 0x0201; reg[1] = 0x2e88; reg[3] = mode == OTHER_CHIP ? 0x2a78 : 0x1a78; reg[0x20] = 0xf89d; reg[0x21] = 0xc000; reg[0x22] = 0x0400; reg[0x23] = 2; reg[0x26] = 0xf00f; reg[0xfb] = 0x1234; reg[0x10] = 0x17; tries++; }
static void chipWrite(UCHAR r, USHORT v) { assert(r != 3); if (r == 0 && v == 2) { chipReset(); return; } assert(r == 0x0f || r == 0xa0 || r == 0xa1 || reg[0xa0] == (0x1234 ^ 0x5a) || r == 0); reg[r] = v;
  if (r == 0x52 && mode == AMP_MISMATCH) reg[r] = 0x587c; int clk = portOn && clockOn && !(reg[0] & 1) && (reg[1] & 4) && mode != AMP_NO_CLOCK && !(mode == AMP_SECOND_TRY && tries < 3); reg[0x10] = clk ? 0x56 : 0x16;
  if (reg[0] & 8) { int gain = reg[0x52] >> 5 & 255; assert(clk && powered() && reg[0x20] == 0x2883 && reg[0x21] == 0xc1f0 && reg[0x22] == 0x045c && reg[0x23] == 0x19 && reg[0x70] == 0xb7fa); if (gain > maxGain) maxGain = gain; } }
static int dead(void) { return mode == AMP_READ_DEAD_AT_OFF && dtmf == 3 && stage >= 20; }
static NTSTATUS bus(IO_STATUS_BLOCK *io, ULONG n) { i2c++; io->Information = n; io->Status = 0; if (mode == AMP_NACK && i2c > 20 && i2c < 400 && i2c % 7 == 0) { io->Status = (NTSTATUS)0xC000000E; io->Information = 0; } return STATUS_PENDING; }
NTSTATUS ZwWriteFile(HANDLE h, HANDLE e, void *x, void *y, IO_STATUS_BLOCK *io, void *b, ULONG n, LARGE_INTEGER *o, ULONG *k) { UCHAR *p = b; (void)e; (void)x; (void)y; (void)k; assert(h == (void *)6 && n == 3 && o && !o->QuadPart && !g.Stuck); bus(io, 3); if (!io->Status && !(mode == AMP_HANG && stage == 10)) chipWrite(p[0], (USHORT)(p[1] << 8 | p[2])); return STATUS_PENDING; }
NTSTATUS ZwWaitForSingleObject(HANDLE h, int a, LARGE_INTEGER *t) { (void)h; (void)a; assert(t->QuadPart == -30000000); return mode == AMP_HANG && stage == 10 ? STATUS_TIMEOUT : 0; }
static const UCHAR cfg[] = {1,0,0,0,0xf,0,0,0,0,0,0,0,1,0,1,0,2,0,0,0,0x84,0,0,0,2,1,0,0,0x1e,0,0,0,0,0,0,0,0,0,0,0,2,1,0x10,0,0xf,4,0,0,0xf,4,0,0,0xff,0xff,0xff,0xff,0,0,0,0};
NTSTATUS ZwQueryValueKey(HANDLE h, UNICODE_STRING *n, int c, void *o, ULONG z, ULONG *l) { KEY_VALUE_PARTIAL_INFORMATION *v = o; (void)h; (void)c; assert(!wcscmp(n->Buffer, L"BootConfig") && z > sizeof cfg + 12); v->DataLength = sizeof cfg; memcpy(v->Data, cfg, sizeof cfg); *l = sizeof cfg + 12; return 0; }
NTSTATUS ZwCreateFile(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, IO_STATUS_BLOCK *io, void *s, ULONG b, ULONG c, ULONG d, ULONG e, void *f, ULONG k) { (void)a; (void)io; (void)s; (void)b; (void)c; (void)d; (void)f; (void)k; assert(!e); *h = !wcscmp(o->n->Buffer, L"\\Device\\RESOURCE_HUB") ? (void *)5 : (void *)6; return 0; }
NTSTATUS ZwDeviceIoControlFile(HANDLE h, HANDLE ev, void *x, void *y, IO_STATUS_BLOCK *io, ULONG code, void *in, ULONG n, void *out, ULONG z) { (void)ev; (void)x; (void)y; (void)n; (void)z; assert(!g.Stuck);
  if (code == IOCTL_RH_QUERY_CONNECTION_PROPERTIES) { RH_QUERY_CONNECTION_PROPERTIES_OUTPUT_BUFFER *o = out; UCHAR d[40] = {0x8e,25,0,2,0,1,2,0,0,1,6,0,0x80,0x1a,6,0,0x34,0}; assert(h == (void *)5); strcpy((char *)d + 18, "\\_SB.I2C2"); o->Version = 1; o->PropertiesLength = 28; memcpy(o->ConnectionProperties, d, 28); io->Status = 0; return 0; }
  SPB_TRANSFER_LIST_ENTRY *e = ((SPB_TRANSFER_LIST *)in)->Transfers; assert(h == (void *)6 && code == IOCTL_SPB_EXECUTE_SEQUENCE); bus(io, 3); if (dead()) io->Status = (NTSTATUS)0xC000000E;
  if (!io->Status) { USHORT v = reg[*(UCHAR *)e[0].Buffer]; UCHAR *p = e[1].Buffer; p[0] = (UCHAR)(v >> 8); p[1] = (UCHAR)v; } return STATUS_PENDING; }
// --- pins: an access without power would reset the phone
void *MmMapIoSpaceEx(PHYSICAL_ADDRESS a, SIZE_T n, ULONG p) { assert(a.QuadPart == 0x33c6000 && n == 0x4000 && p == 0x204); mapped++; return space; }
void MmUnmapIoSpace(void *p, SIZE_T n) { assert(p == space && n == 0x4000); mapped--; }
static ULONG *pr(volatile ULONG *r) { size_t o = (size_t)((UCHAR *)r - space); assert(powered() && mapped && o < 0x4000 && (o & 0xfff) <= 4); return &pin[o >> 12][(o & 4) >> 2]; }
ULONG READ_REGISTER_ULONG(volatile ULONG *r) { return *pr(r); }
void WRITE_REGISTER_ULONG(volatile ULONG *r, ULONG v) { if (mode == PINS_STUCK && r == (void *)(space + 0x3000)) { pr(r); return; } *pr(r) = v; }
// --- ADSP: the exact packets, written down from the Linux structures
static void feed(const void *d, SIZE_T n) { void *p = malloc(n ? n : 1); memcpy(p, d, n); g.Cfg.Rx(H, g.Cfg.Priv, &g, p, n, INTENT_SIZE); }
NTSTATUS KeWaitForSingleObject(void *e, int a, int b, int c, LARGE_INTEGER *t) { KEVENT *k = e; (void)a; (void)b; (void)c; assert(!g.Lock); if (k->set) { if (k->sync) k->set = 0; return 0; }
  if (!t) { if (closed) abort(); g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); k->set = 0; return 0; } now += (ULONGLONG)-t->QuadPart; return STATUS_TIMEOUT; }
static void is(const ULONG *p, SIZE_T n, const ULONG *w, SIZE_T k) { assert(n == k && !memcmp(p, w, k)); }
static LONG fTx(void *h, void *pp, const void *d, SIZE_T n, ULONG o) { const APR_HDR *q = d; const ULONG *p = (const ULONG *)d + 5; SIZE_T z = n - 20; ULONG w[16] = {0}; APR_HDR *a = (void *)w; ULONG err = 0;
  assert(h == H && pp && o == 1 && !closed && q->Field == 0x250 && q->Size == n && q->SrcDomain == 5 && q->DstDomain == 4 && q->SrcSvc == q->DstSvc && q->DstSvc == (q->Opcode == 0x1290c ? 3 : 4) && !q->SrcPort && !q->DstPort);
  g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); a->Field = 0x150; a->SrcSvc = a->DstSvc = q->DstSvc; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = APR_BASIC_RSP; a->Size = 28; w[5] = q->Opcode;
  switch (q->Opcode) {
  case 0x1290c: assert(!z); a->Opcode = 0x1290d; a->Size = 24; w[5] = mode == ADSP_NOT_READY ? 0 : 5; break;
  case 0x100f4: { int i = p[0] - 3; assert(z == 12 && (i == 0 || i == 1) && !memcmp(p + 1, "LPASS_H", 8)); if (mode == VOTE_SILENT) return 0; if (mode == VOTE1_REFUSED + i) { err = 0x16; break; } votes |= 1 << i; a->Opcode = 0x100f5; a->Size = 24; w[5] = 0x900 + i; break; }
  case 0x100f6: { ULONG i = p[0] - 3; assert(z == 8 && i < 2 && p[1] == 0x900 + i && votes >> i & 1 && !portOn && !clockOn && !mapped); for (int k = 0; k < 4; k++) assert(pin[k][0] == pin0[k]); votes &= ~(1 << i); break; }
  case 0x100f3: { ULONG on = p[9] != 0, e[12] = {32, 0, 0, 0, 0x1028f, 0x10290, 20, 1, 0x10b, on ? 3072000 : 0, 1, on}; is(p, z, e, 48); assert(votes == 3); if (on && mode == CLOCK_REFUSED) err = 1; else clockOn = on; break; }
  case 0x100ef: { ULONG e[16] = {0x1016 | 48 << 16, 0, 0, 0, 0x1020c, 0x1020d, 36, 1, 24 | 2 << 16, 0 | 1 << 16, 48000}; is(p, z, e, 64); if (mode == CONFIG_REFUSED) err = 2; break; }
  case 0x100e5: { ULONG e = 0x1016; is(p, z, &e, 4); assert(clockOn); if (mode == START_REFUSED) err = 9; else portOn = 1; break; }
  case 0x100e6: { ULONG e = 0x1016; is(p, z, &e, 4); if (mode == STOP_REFUSED) err = 5; portOn = 0; break; }
  case 0x10102: { ULONG e[5] = {1000, 0, 1209 | 697 << 16, 0x200 << dtmf | 1 << 16, 0x1016}; is(p, z, e, 20); assert(portOn && reg[0] & 8 && !(reg[0] & 1)); if (mode == BEEP_REFUSED) { err = 3; break; } if (mode == BEEP_SILENT) return 0; dtmf++; if (mode == GONE_IN_BEEP && dtmf == 2) { portOn = clockOn = votes = 0; g.Cfg.State(h, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); return 0; } break; }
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
int main(int c, char **v) { static const ULONG want[MODES] = {100, 0, 201, 201, 202, 202, 203, 204, 204, 204, 205, 206, 207, 208, 100, 209, 209, 0, 210, 210, 210, 211, 100, 100, 100}; UNICODE_STRING u = {0}; NTSTATUS s; (void)c;
  setbuf(stdout, NULL); mode = atoi(v[1]); for (int i = 0; i < 4; i++) pin0[i] = pin[i][0]; chipReset(); s = DriverEntry(NULL, &u);
  printf("mode %2d status %08x stage %3u beeps %d i2c %3d cmds %2u amp resets %d gain %d time %llu ms\n", mode, (unsigned)s, stage, dtmf, i2c, g.Cmds, tries - 1, maxGain, (unsigned long long)now / 10000);
  assert((s < 0) == (mode == NO_GLINK) && stage == result); if (want[mode]) assert(stage == want[mode]);
  assert(!votes && !portOn && !clockOn && !mapped && g.Head == g.Tail && maxGain <= 48); if (mode != GONE_IN_BEEP) for (int i = 0; i < 4; i++) assert(pin[i][0] == pin0[i]);
  if (mode != AMP_HANG) assert((reg[0] & 9) == 1); if (stage == 100) assert(dtmf == 3 && maxGain == 48); if (mode && mode <= VOTE_SILENT) assert(tries == 1 && reg[0] == 0x201); assert(now < 400000000ULL); return 0; }
