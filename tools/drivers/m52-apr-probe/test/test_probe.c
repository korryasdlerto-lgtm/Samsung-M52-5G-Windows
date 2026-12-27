// Host test: the driver source against a fake GLINK and a fake ADSP. Build: see run.sh
#include "../m52apr.c"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
int derefs; IRP fake_irp; jmp_buf thread_end, stuck; static ULONGLONG now; static int mode, closed, txn, queued, done_calls; static ULONG lastStage; static struct { WCHAR n[24]; ULONG v[128], sz; } R[64]; static int nr;
enum { OK, NO_DEV, BAD_SIZE, BAD_PTR, OPEN_FAIL, NO_CONNECT, NO_ANSWER, UNSUPPORTED, TX_FAIL, REMOTE_GONE, GARBAGE, MODES };
void RtlInitUnicodeString(UNICODE_STRING *u, PCWSTR s) { u->Buffer = (PWSTR)s; }
NTSTATUS ZwSetValueKey(HANDLE h, UNICODE_STRING *n, ULONG t, ULONG ty, void *d, ULONG sz) { int i; (void)t; (void)ty; assert(h == (void *)2 && sz <= 512 && !g.Lock);
  for (i = 0; i < nr && wcscmp(R[i].n, n->Buffer); i++); if (i == nr) { nr++; wcscpy(R[i].n, n->Buffer); } memcpy(R[i].v, d, sz); R[i].sz = sz; if (!wcscmp(n->Buffer, L"Stage")) lastStage = R[i].v[0]; return 0; }
static ULONG *val(PCWSTR n) { for (int i = 0; i < nr; i++) if (!wcscmp(R[i].n, n)) return R[i].v; return NULL; }
ULONGLONG KeQueryInterruptTime(void) { return now; }
static void *H = (void *)0x77;
static void feed(const void *d, SIZE_T n) { void *p = malloc(n ? n : 1); memcpy(p, d, n); g.Cfg.Rx(H, g.Cfg.Priv, &g, p, n, INTENT_SIZE); }
NTSTATUS KeWaitForSingleObject(void *e, int a, int b, int c, LARGE_INTEGER *t) { KEVENT *k = e; (void)a; (void)b; (void)c; assert(!g.Lock);
  if (k->set) { if (k->sync) k->set = 0; return 0; }
  if (!t) { if (closed || mode == OPEN_FAIL) abort(); g.Cfg.State(H, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); k->set = 0; return 0; }  // endless service loop: the ADSP goes away
  now += (ULONGLONG)-t->QuadPart; return STATUS_PENDING - 1; }
NTSTATUS IoGetDeviceInterfaces(const GUID *gu, void *p, ULONG f, PWSTR *l) { (void)p; (void)f; assert(gu->a == 0xf9d15453); *l = mode == NO_DEV ? L"" : L"dev"; return 0; }
NTSTATUS IoGetDeviceObjectPointer(UNICODE_STRING *n, ACCESS_MASK a, PFILE_OBJECT *f, PDEVICE_OBJECT *d) { static int x; (void)n; (void)a; *f = *d = &x; return 0; }
static LONG fOpen(GLINK_OPEN *c, void **h) { assert(!strcmp((char *)c->RemoteSs, "lpass") && !strcmp((char *)c->Name, "apr_audio_svc") && c->State && c->IntentTimeoutMs);
  if (mode == OPEN_FAIL) return -4; if (mode != NO_CONNECT) c->State(H, c->Priv, EV_CONNECTED); *h = H; return 0; }
static LONG fClose(void *h) { assert(h == H && !closed); closed = 1; return 0; }
static LONG fQ(void *h, void *p, SIZE_T n) { assert(h == H && p && n && !g.Lock); queued++; return 0; }
static LONG fDone(void *h, const void *p, BOOLEAN r) { (void)r; assert(h == H && !closed); free((void *)p); done_calls++; return 0; }
static LONG fTx(void *h, void *pp, const void *d, SIZE_T n, ULONG o) { const APR_HDR *q = d; ULONG w[40] = {0}; APR_HDR *a = (void *)w; static const UCHAR want[16] = {0x50,2,20,0,3,5,0,0,3,4,0,0,1,0,0x35,0x4d};
  assert(h == H && pp && n == 20 && o == 1 && !closed); if (!txn++) assert(!memcmp(d, want, 16) && q->Opcode == 0x1290C);
  if (mode == TX_FAIL) return -11; g.Cfg.TxDone(h, g.Cfg.Priv, pp, (void *)d, n); assert(g.Cfg.RxIntentReq(h, g.Cfg.Priv, 256) == TRUE);
  if (mode == NO_ANSWER) return 0; if (mode == REMOTE_GONE) { g.Cfg.State(h, g.Cfg.Priv, EV_REMOTE_DISCONNECTED); return 0; }
  if (mode == GARBAGE) { for (int i = 0; i < 19; i++) feed("\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", (SIZE_T)i + 1); return 0; }
  a->Field = 0x150; a->SrcSvc = a->DstSvc = 3; a->SrcDomain = 4; a->DstDomain = 5; a->Token = q->Token; a->Opcode = q->Opcode + 1; w[5] = 1; w[6] = 7; a->Size = 100;
  if (mode == UNSUPPORTED) { a->Opcode = APR_BASIC_RSP; w[5] = q->Opcode; w[6] = 3; a->Size = 28; } feed(w, a->Size); return 0; }
NTSTATUS IoCallDriver(PDEVICE_OBJECT d, PIRP i) { GLINK_DDI *a = (void *)i->s.Parameters.QueryInterface.Interface; void **f = &a->LinkRegister; (void)d; assert(i->s.Parameters.QueryInterface.Size == 0xC0 && i->s.Parameters.QueryInterface.Version == 1);
  a->Hdr.Size = mode == BAD_SIZE ? 0x70 : 0xC0; for (int k = 0; k < 20; k++) f[k] = (void *)fTx; a->Open = fOpen; a->Close = fClose; a->Tx = fTx; a->QueueRxIntent = fQ; a->RxDone = fDone; if (mode == BAD_PTR) a->Rest[3] = NULL; return 0; }
NTSTATUS PsCreateSystemThread(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, void *p, void *c, void (*fn)(void *), void *x) { (void)a; (void)o; (void)p; (void)c; *h = H; if (!setjmp(thread_end)) { fn(x); abort(); } return 0; }
int main(int c, char **v) { static const ULONG stage[MODES] = {100, 1, 1, 1, 90, 91, 100, 100, 100, 92, 100}; static const int tx[MODES] = {2, 0, 0, 0, 0, 0, 3, 3, 3, 1, 3}; UNICODE_STRING u = {0}; NTSTATUS s; (void)c;
  mode = atoi(v[1]); s = DriverEntry(NULL, &u); printf("mode %d status %08x stage %u tx %d closed %d intents %d rx %u\n", mode, (unsigned)s, lastStage, txn, closed, queued, g.RxCount);
  assert(lastStage == stage[mode] && txn == tx[mode]); assert((s < 0) == (mode >= NO_DEV && mode <= BAD_PTR)); assert(derefs == (mode == BAD_SIZE || mode == BAD_PTR)); assert(closed == !(mode >= NO_DEV && mode <= OPEN_FAIL)); assert(g.Head == g.Tail);
  if (mode == OK) { assert(val(L"FwkVersion")[1] == 0x1292D && val(L"FwkVersion")[3] == 7 && val(L"State")[2] == 1 && val(L"Rx01") && !val(L"Versions")); }
  if (mode == UNSUPPORTED) assert(val(L"Versions")[1] == APR_BASIC_RSP && val(L"Versions")[3] == 3);
  if (mode == NO_ANSWER) assert(now == 3 * 20000000ULL); return 0; }
