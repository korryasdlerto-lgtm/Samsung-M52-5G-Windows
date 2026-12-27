// SPDX-License-Identifier: BSD-2-Clause
// m52apr: test driver. Opens the ADSP channel "apr_audio_svc" through qcglink7280.sys and asks the ADSP core service
// for its state and the versions of the audio services. It starts no audio and touches no hardware registers.
// Loaded by hand (sc start m52apr). Results: HKLM\SYSTEM\CurrentControlSet\Services\m52apr\Result.
// After the channel open call the driver has no unload routine: GLINK keeps pointers to the callbacks until a restart.
#include <ntddk.h>

// Interface published by qcglink7280.sys (size 0xC0). Layout found by disassembly, see README.md.
static const GUID GLINK_DEVICE  = { 0xf9d15453, 0x8335, 0x434c, { 0xaa, 0x72, 0xfc, 0xd9, 0x25, 0xf1, 0x35, 0xf3 } };
static const GUID GLINK_API     = { 0xdc424aec, 0x4d0f, 0x4a41, { 0x8e, 0xa6, 0xb3, 0x3f, 0x4c, 0xca, 0xdf, 0x28 } };
#define GLINK_API_SIZE 0xC0
#define GLINK_API_VERSION 1
#define GLINK_TX_REQ_INTENT 1

typedef struct {
    const char *Transport, *RemoteSs, *Name;
    ULONG Options;
    void *Priv;
    void (*Rx)(void *h, void *priv, void *pktPriv, void *ptr, SIZE_T size, SIZE_T intent);
    void *RxTracer, *RxV;
    void (*TxDone)(void *h, void *priv, void *pktPriv, void *ptr, SIZE_T size);
    void (*State)(void *h, void *priv, ULONG event);
    BOOLEAN (*RxIntentReq)(void *h, void *priv, SIZE_T size);
    void *RxIntent, *RxSigs;
    void (*RxAbort)(void *h, void *priv, void *pktPriv);
    void (*TxAbort)(void *h, void *priv, void *pktPriv);
    ULONG IntentTimeoutMs;                      // 0 would wait forever
    void *Reserved[2];
} GLINK_OPEN;
C_ASSERT(FIELD_OFFSET(GLINK_OPEN, Priv) == 32 && FIELD_OFFSET(GLINK_OPEN, Rx) == 40 && FIELD_OFFSET(GLINK_OPEN, TxDone) == 64);
C_ASSERT(FIELD_OFFSET(GLINK_OPEN, State) == 72 && FIELD_OFFSET(GLINK_OPEN, RxIntentReq) == 80 && FIELD_OFFSET(GLINK_OPEN, RxAbort) == 104);
C_ASSERT(FIELD_OFFSET(GLINK_OPEN, TxAbort) == 112 && FIELD_OFFSET(GLINK_OPEN, IntentTimeoutMs) == 120 && sizeof(GLINK_OPEN) == 144);

typedef struct {
    INTERFACE Hdr;
    void *LinkRegister, *LinkDeregister;
    LONG (*Open)(GLINK_OPEN *cfg, void **h);
    LONG (*Close)(void *h);
    LONG (*Tx)(void *h, void *pktPriv, const void *data, SIZE_T size, ULONG options);
    void *TxV;
    LONG (*QueueRxIntent)(void *h, void *pktPriv, SIZE_T size);
    LONG (*RxDone)(void *h, const void *ptr, BOOLEAN reuse);
    void *Rest[12];
} GLINK_DDI;
C_ASSERT(FIELD_OFFSET(GLINK_DDI, Open) == 0x30 && FIELD_OFFSET(GLINK_DDI, RxDone) == 0x58 && sizeof(GLINK_DDI) == GLINK_API_SIZE);
enum { EV_CONNECTED, EV_LOCAL_DISCONNECTED, EV_REMOTE_DISCONNECTED };

// APR packet header (include/linux/soc/qcom/apr.h)
typedef struct {
    USHORT Field, Size;
    UCHAR SrcSvc, SrcDomain; USHORT SrcPort;
    UCHAR DstSvc, DstDomain; USHORT DstPort;
    ULONG Token, Opcode;
} APR_HDR;
C_ASSERT(sizeof(APR_HDR) == 20);
#define APR_SEQ_CMD      0x250                  // command, 20 byte header, version 0
#define APR_DOMAIN_ADSP  4
#define APR_DOMAIN_APPS  5
#define APR_SVC_CORE     3
#define APR_BASIC_RSP    0x000110E8
#define CMD_GET_STATE    0x0001290C
#define CMD_GET_FWK_VER  0x0001292C
#define CMD_GET_VERSIONS 0x00012905

#define INTENT_SIZE 1024
#define FIRST_INTENTS 8
#define MAX_INTENTS 32                          // also the size of the receive ring, so it cannot overflow
#define KEEP 16
#define KEEP_BYTES 512

static struct {
    GLINK_DDI Api;
    GLINK_OPEN Cfg;
    void *Handle;
    KSPIN_LOCK Lock;
    KEVENT Work, Finished;
    struct { void *Ptr; SIZE_T Size; } Ring[MAX_INTENTS];
    ULONG Head, Tail;
    volatile LONG Intents, Connected, RemoteGone, LocalGone, TxDone, TxAbort, Dropped;
    APR_HDR Tx[3];
    ULONG Stage, RxCount, AnswerToken, AnswerOpcode, AnswerSize;
    ULONG Answer[2];                            // first two payload words of the last answer
    UCHAR Keep[KEEP][KEEP_BYTES];
    HANDLE Key;
} g;

static void Put(PCWSTR name, ULONG type, const void *data, ULONG size)
{
    UNICODE_STRING n;
    RtlInitUnicodeString(&n, name);
    if (g.Key) ZwSetValueKey(g.Key, &n, 0, type, (void *)data, size);
}
static void PutU(PCWSTR name, ULONG v) { Put(name, REG_DWORD, &v, sizeof v); }
static void Stage(ULONG s)                      // flushed to disk, so the last stage survives a crash
{
    g.Stage = s; PutU(L"Stage", s);
    if (g.Key) ZwFlushKey(g.Key);
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "m52apr: stage %lu\n", s);
}

// GLINK callbacks: only counters, the ring and events; everything else is done by the thread.
static void OnRx(void *h, void *priv, void *pktPriv, void *ptr, SIZE_T size, SIZE_T intent)
{
    KIRQL q;
    UNREFERENCED_PARAMETER(h); UNREFERENCED_PARAMETER(priv); UNREFERENCED_PARAMETER(pktPriv); UNREFERENCED_PARAMETER(intent);
    KeAcquireSpinLock(&g.Lock, &q);
    if (g.Head - g.Tail < MAX_INTENTS) { g.Ring[g.Head % MAX_INTENTS].Ptr = ptr; g.Ring[g.Head % MAX_INTENTS].Size = size; g.Head++; }
    else g.Dropped++;
    KeReleaseSpinLock(&g.Lock, q);
    KeSetEvent(&g.Work, IO_NO_INCREMENT, FALSE);
}
static void OnTxDone(void *h, void *priv, void *pktPriv, void *ptr, SIZE_T size)
{
    UNREFERENCED_PARAMETER(h); UNREFERENCED_PARAMETER(priv); UNREFERENCED_PARAMETER(pktPriv); UNREFERENCED_PARAMETER(ptr); UNREFERENCED_PARAMETER(size);
    InterlockedIncrement(&g.TxDone);
}
static void OnTxAbort(void *h, void *priv, void *pktPriv)
{
    UNREFERENCED_PARAMETER(h); UNREFERENCED_PARAMETER(priv); UNREFERENCED_PARAMETER(pktPriv);
    InterlockedIncrement(&g.TxAbort);
}
static void OnRxAbort(void *h, void *priv, void *pktPriv)
{
    UNREFERENCED_PARAMETER(h); UNREFERENCED_PARAMETER(priv); UNREFERENCED_PARAMETER(pktPriv);
}
static void OnState(void *h, void *priv, ULONG event)
{
    UNREFERENCED_PARAMETER(h); UNREFERENCED_PARAMETER(priv);
    if (event == EV_CONNECTED) InterlockedExchange(&g.Connected, 1);
    else if (event == EV_LOCAL_DISCONNECTED) InterlockedExchange(&g.LocalGone, 1);
    else if (event == EV_REMOTE_DISCONNECTED) InterlockedExchange(&g.RemoteGone, 1);
    KeSetEvent(&g.Work, IO_NO_INCREMENT, FALSE);
}
static BOOLEAN AddIntent(void *h, SIZE_T size)
{
    if (InterlockedIncrement(&g.Intents) <= MAX_INTENTS && !g.Api.QueueRxIntent(h, &g, size)) return TRUE;
    InterlockedDecrement(&g.Intents);
    return FALSE;
}
static BOOLEAN OnRxIntentReq(void *h, void *priv, SIZE_T size)
{
    UNREFERENCED_PARAMETER(priv);
    return size && size <= 65536 && AddIntent(h, size);
}

static void Drain(void)
{
    for (;;) {
        void *p = NULL; SIZE_T n = 0; KIRQL q; APR_HDR hd;
        KeAcquireSpinLock(&g.Lock, &q);
        if (g.Head != g.Tail) { p = g.Ring[g.Tail % MAX_INTENTS].Ptr; n = g.Ring[g.Tail % MAX_INTENTS].Size; g.Tail++; }
        KeReleaseSpinLock(&g.Lock, q);
        if (!p) return;
        if (g.RxCount < KEEP) {
            WCHAR name[] = L"Rx00"; ULONG k = (ULONG)min(n, KEEP_BYTES), i = g.RxCount;
            name[2] += (WCHAR)(i / 10); name[3] += (WCHAR)(i % 10);
            RtlCopyMemory(g.Keep[i], p, k); Put(name, REG_BINARY, g.Keep[i], k);
        }
        PutU(L"RxCount", ++g.RxCount);
        if (n >= sizeof hd) {
            ULONG hl;
            RtlCopyMemory(&hd, p, sizeof hd); hl = (hd.Field >> 4 & 15) * 4;
            if (hl >= sizeof hd && hl <= n && hd.SrcDomain == APR_DOMAIN_ADSP && hd.SrcSvc == APR_SVC_CORE) {
                g.AnswerToken = hd.Token; g.AnswerOpcode = hd.Opcode; g.AnswerSize = (ULONG)n - hl; g.Answer[0] = g.Answer[1] = 0;
                RtlCopyMemory(g.Answer, (UCHAR *)p + hl, min(g.AnswerSize, sizeof g.Answer));
            }
        }
        g.Api.RxDone(g.Handle, p, !g.RemoteGone);
    }
}

// Waits until *flag is set (or, with flag == NULL, until the answer with this token has arrived).
static BOOLEAN WaitFor(volatile LONG *flag, ULONG token, ULONG ms)
{
    ULONGLONG end = KeQueryInterruptTime() + ms * 10000ULL;
    for (;;) {
        ULONGLONG now; LARGE_INTEGER t;
        Drain();
        if (flag ? *flag : g.AnswerToken == token) return TRUE;
        now = KeQueryInterruptTime();
        if (now >= end || (!flag && g.RemoteGone)) return FALSE;
        t.QuadPart = -(LONGLONG)(end - now);
        KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, &t);
    }
}

// Returns TRUE when the ADSP answered with something other than a plain error result.
static BOOLEAN Ask(ULONG i, ULONG opcode, PCWSTR result)
{
    APR_HDR *h = &g.Tx[i]; LONG r; ULONG v[4];
    h->Field = APR_SEQ_CMD; h->Size = sizeof *h;
    h->SrcSvc = h->DstSvc = APR_SVC_CORE; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = h->DstPort = 0; h->Token = 0x4d350001 + i; h->Opcode = opcode;
    r = g.Api.Tx(g.Handle, h, h, sizeof *h, GLINK_TX_REQ_INTENT);
    v[0] = (ULONG)r; v[1] = v[2] = v[3] = 0;
    if (!r && WaitFor(NULL, h->Token, 2000)) { v[1] = g.AnswerOpcode; v[2] = g.Answer[0]; v[3] = g.Answer[1]; }
    Put(result, REG_BINARY, v, sizeof v);       // send code, answer opcode, first two payload words
    return v[1] && v[1] != APR_BASIC_RSP;
}

static void Run(void *ctx)
{
    LONG r; ULONG i;
    UNREFERENCED_PARAMETER(ctx);
    Stage(3);
    r = g.Api.Open(&g.Cfg, &g.Handle);
    PutU(L"OpenResult", (ULONG)r);
    if (r || !g.Handle) { Stage(90); goto done; }
    Stage(4);
    if (!WaitFor(&g.Connected, 0, 5000)) { Stage(91); goto serve; }
    for (i = 0; i < FIRST_INTENTS; i++) AddIntent(g.Handle, INTENT_SIZE);
    PutU(L"IntentsQueued", (ULONG)g.Intents);
    Stage(5); Ask(0, CMD_GET_STATE, L"State");
    Stage(6);
    if (!g.RemoteGone && !Ask(1, CMD_GET_FWK_VER, L"FwkVersion") && !g.RemoteGone) { Stage(7); Ask(2, CMD_GET_VERSIONS, L"Versions"); }
    PutU(L"TxDone", (ULONG)g.TxDone); PutU(L"TxAbort", (ULONG)g.TxAbort); PutU(L"Dropped", (ULONG)g.Dropped);
    Stage(g.RemoteGone ? 92 : 100);
serve:
    KeSetEvent(&g.Finished, IO_NO_INCREMENT, FALSE);
    // Keep returning receive buffers until the ADSP side goes away (restart or shutdown), then close our side.
    while (!g.RemoteGone) { Drain(); KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, NULL); }
    Drain();
    g.Api.Close(g.Handle);
    PsTerminateSystemThread(STATUS_SUCCESS);
    return;
done:
    KeSetEvent(&g.Finished, IO_NO_INCREMENT, FALSE);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static NTSTATUS FindGlink(void)
{
    PWSTR list = NULL; UNICODE_STRING name; PFILE_OBJECT fo; PDEVICE_OBJECT dev; KEVENT ev; IO_STATUS_BLOCK io; PIRP irp; PIO_STACK_LOCATION sp;
    NTSTATUS s = IoGetDeviceInterfaces(&GLINK_DEVICE, NULL, 0, &list);
    void **f; ULONG i;
    if (!NT_SUCCESS(s)) return s;
    if (!*list) { ExFreePool(list); return STATUS_NO_SUCH_DEVICE; }
    RtlInitUnicodeString(&name, list);
    s = IoGetDeviceObjectPointer(&name, FILE_READ_DATA | FILE_WRITE_DATA, &fo, &dev);
    ExFreePool(list);
    if (!NT_SUCCESS(s)) return s;
    KeInitializeEvent(&ev, NotificationEvent, FALSE);
    irp = IoBuildSynchronousFsdRequest(IRP_MJ_PNP, dev, NULL, 0, NULL, &ev, &io);
    if (!irp) { ObDereferenceObject(fo); return STATUS_INSUFFICIENT_RESOURCES; }
    irp->IoStatus.Status = STATUS_NOT_SUPPORTED;
    sp = IoGetNextIrpStackLocation(irp);
    sp->MinorFunction = IRP_MN_QUERY_INTERFACE;
    sp->Parameters.QueryInterface.InterfaceType = &GLINK_API;
    sp->Parameters.QueryInterface.Size = GLINK_API_SIZE;
    sp->Parameters.QueryInterface.Version = GLINK_API_VERSION;
    sp->Parameters.QueryInterface.Interface = &g.Api.Hdr;
    sp->Parameters.QueryInterface.InterfaceSpecificData = NULL;
    s = IoCallDriver(dev, irp);
    if (s == STATUS_PENDING) { KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL); s = io.Status; }
    if (NT_SUCCESS(s)) {
        // All functions live in one small driver: anything else means the layout is not the one we know.
        if (g.Api.Hdr.Size != GLINK_API_SIZE) s = STATUS_REVISION_MISMATCH;
        for (f = &g.Api.LinkRegister, i = 0; i < (GLINK_API_SIZE - sizeof(INTERFACE)) / sizeof(void *); i++) {
            LONGLONG d = (LONGLONG)((ULONG_PTR)f[i] - (ULONG_PTR)g.Api.Open);
            if (!f[i] || d > 0x40000 || d < -0x40000) s = STATUS_REVISION_MISMATCH;
        }
    }
    if (!NT_SUCCESS(s)) ObDereferenceObject(fo);    // on success the reference is kept, GLINK must stay
    return s;
}

DRIVER_INITIALIZE DriverEntry;
NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    OBJECT_ATTRIBUTES oa; HANDLE root, th; UNICODE_STRING sub; NTSTATUS s; LARGE_INTEGER t;
    UNREFERENCED_PARAMETER(drv);                    // no DriverUnload on purpose
    KeInitializeSpinLock(&g.Lock);
    KeInitializeEvent(&g.Work, SynchronizationEvent, FALSE);
    KeInitializeEvent(&g.Finished, NotificationEvent, FALSE);
    InitializeObjectAttributes(&oa, reg, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    s = ZwOpenKey(&root, KEY_CREATE_SUB_KEY, &oa);
    if (!NT_SUCCESS(s)) return s;
    RtlInitUnicodeString(&sub, L"Result");
    InitializeObjectAttributes(&oa, &sub, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, root, NULL);
    s = ZwCreateKey(&g.Key, KEY_SET_VALUE, &oa, 0, NULL, REG_OPTION_NON_VOLATILE, NULL);
    ZwClose(root);
    if (!NT_SUCCESS(s)) return s;
    PutU(L"RxCount", 0); Stage(1);
    s = FindGlink();
    PutU(L"GlinkStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) goto fail;
    Stage(2);
    g.Cfg.Transport = "SMEM"; g.Cfg.RemoteSs = "lpass"; g.Cfg.Name = "apr_audio_svc"; g.Cfg.Priv = &g;
    g.Cfg.Rx = OnRx; g.Cfg.TxDone = OnTxDone; g.Cfg.State = OnState; g.Cfg.RxIntentReq = OnRxIntentReq;
    g.Cfg.RxAbort = OnRxAbort; g.Cfg.TxAbort = OnTxAbort; g.Cfg.IntentTimeoutMs = 2000;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    s = PsCreateSystemThread(&th, THREAD_ALL_ACCESS, &oa, NULL, NULL, Run, NULL);
    if (!NT_SUCCESS(s)) goto fail;
    ZwClose(th);
    t.QuadPart = -20 * 10000000LL;
    KeWaitForSingleObject(&g.Finished, Executive, KernelMode, FALSE, &t);
    return STATUS_SUCCESS;
fail:
    ZwClose(g.Key); g.Key = NULL;
    return s;
}
