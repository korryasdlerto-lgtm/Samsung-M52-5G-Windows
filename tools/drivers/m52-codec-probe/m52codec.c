// SPDX-License-Identifier: BSD-2-Clause
// m52codec: test driver. Starts the SoundWire TX bus of the audio block, takes the WCD9385 codec out of reset, reads its
// numbers and puts everything back. No microphone, no sound, the codec is only read.
// Order of steps and all values follow the working Linux port, see README.md. Loaded by hand (sc start m52codec).
// Results: HKLM\SYSTEM\CurrentControlSet\Services\m52codec\Result. No unload routine: GLINK keeps pointers to the callbacks until a restart.
#include <ntifs.h>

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
#define APR_SVC_AFE      4
#define APR_BASIC_RSP    0x000110E8
#define CORE_GET_STATE   0x0001290C
#define CORE_STATE_RSP   0x0001290D
#define AFE_SVC_PARAM    0x000100F3             // sound/soc/qcom/qdsp6/q6afe.c
#define AFE_VOTE         0x000100F4
#define AFE_VOTE_RSP     0x000100F5
#define AFE_DEVOTE       0x000100F6
#define CLK_TX_MCLK      0x30C                  // both 19.2 MHz
#define CLK_TX_NPL       0x30D

// Register blocks. All but TLMM belong to the audio block (LPASS) and answer only while the ADSP keeps it powered and clocked.
enum { TLMM, PIN0, PIN1, PIN2, PIN14, SLEW, VA, TX, CGCR, SWR, BLOCKS };
static const struct { ULONG Phys, Size; } Block[BLOCKS] = {
    { 0x0F153000, 0x1000 },                     // GPIO 83, codec reset, active low
    { 0x033C0000, 0x1000 }, { 0x033C1000, 0x1000 }, { 0x033C2000, 0x1000 }, { 0x033CE000, 0x1000 },    // SoundWire TX clock, data 0-2
    { 0x0355A000, 0x1000 }, { 0x03370000, 0x1000 }, { 0x03220000, 0x1000 }, { 0x032A9000, 0x1000 }, { 0x03230000, 0x2000 } };

// SoundWire master, version 1.6 (drivers/soundwire/qcom.c)
#define SWR_VERSION      0x000
#define SWR_COMP_CFG     0x004
#define SWR_COMP_STATUS  0x014
#define SWR_COMP_PARAMS  0x100
#define SWR_MASTER_ID    0x104
#define SWR_INT_STATUS   0x200
#define SWR_INT_MASK     0x204
#define SWR_INT_CLEAR    0x208
#define SWR_INT_CPU_EN   0x210
#define SWR_RD_CMD       0x304
#define SWR_FIFO_CMD     0x308
#define SWR_FIFO_STATUS  0x30C
#define SWR_FIFO_CFG     0x314
#define SWR_RD_FIFO      0x318
#define SWR_ENUM_CFG     0x500
#define SWR_DEV_ID(n)    (0x530 + 8 * (n))
#define SWR_FRAME_BANK0  0x101C
#define SWR_BUS_CTRL     0x1044
#define SWR_MCP_CFG      0x1048
#define SWR_SLV_STATUS   0x1090                 // 2 bits per device: 0 absent, 1 attached, 2 alert
#define MAX_DEVICES      11
#define CODEC_ID1        0x01170223             // Qualcomm 0x0217, part 0x010D, unique ID 3: the TX side of the WCD938x
#define CODEC_ID2        0x0000000D

#define MIN_UPTIME_S 180
#define INTENT_SIZE 1024
#define FIRST_INTENTS 8
#define MAX_INTENTS 32                          // also the size of the receive ring, so it cannot overflow
#define MAX_CMDS 24
#define MAX_UNDO 24

static struct {
    GLINK_DDI Api;
    GLINK_OPEN Cfg;
    void *Handle;
    KSPIN_LOCK Lock;
    KEVENT Work, Finished;
    struct { void *Ptr; SIZE_T Size; } Ring[MAX_INTENTS];
    ULONG Head, Tail;
    volatile LONG Intents, Connected, RemoteGone, LocalGone, TxDone, TxAbort, Dropped;
    struct { APR_HDR H; ULONG P[20]; } Tx[MAX_CMDS];    // one slot per command: GLINK may read it until tx done
    struct { ULONG Opcode, SendResult, AnswerOpcode, Answer[2]; } Log[MAX_CMDS];
    ULONG Cmds, RxCount, WaitToken, AnswerOpcode, Answer[2];
    HANDLE Key;
    volatile UCHAR *Map[BLOCKS];
    UCHAR ReadId;
    // what has to be undone
    ULONG Vote[2]; BOOLEAN Voted[2], ClockOn[2], BusOn;
    struct { UCHAR Block; USHORT Off; ULONG Old; } Old[MAX_UNDO]; ULONG Olds;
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
    PutU(L"Stage", s);
    if (g.Key) ZwFlushKey(g.Key);
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "m52codec: stage %lu\n", s);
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
        g.RxCount++;
        if (n >= sizeof hd) {
            ULONG hl;
            RtlCopyMemory(&hd, p, sizeof hd); hl = (hd.Field >> 4 & 15) * 4;
            if (hl >= sizeof hd && hl <= n && hd.SrcDomain == APR_DOMAIN_ADSP && g.WaitToken && hd.Token == g.WaitToken) {
                g.WaitToken = 0; g.AnswerOpcode = hd.Opcode; g.Answer[0] = g.Answer[1] = 0;
                RtlCopyMemory(g.Answer, (UCHAR *)p + hl, min(n - hl, sizeof g.Answer));
            }
        }
        g.Api.RxDone(g.Handle, p, !g.RemoteGone);
    }
}

enum { W_CONNECT, W_ANSWER, W_TIME };
static BOOLEAN WaitFor(ULONG what, ULONG ms)
{
    ULONGLONG end = KeQueryInterruptTime() + ms * 10000ULL;
    for (;;) {
        ULONGLONG now; LARGE_INTEGER t;
        Drain();
        if (what == W_CONNECT ? g.Connected : what == W_ANSWER && !g.WaitToken) return TRUE;
        now = KeQueryInterruptTime();
        if (now >= end || g.RemoteGone) return FALSE;
        t.QuadPart = -(LONGLONG)(end - now);
        KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, &t);
    }
}
static void Sleep(ULONG ms) { LARGE_INTEGER t; t.QuadPart = -(LONGLONG)ms * 10000; KeDelayExecutionThread(KernelMode, FALSE, &t); }

// Sends one command and waits for its answer. TRUE: the ADSP answered with "rsp", or with a plain result without error if rsp is 0.
static BOOLEAN Cmd(UCHAR svc, ULONG opcode, const void *data, ULONG size, ULONG rsp)
{
    ULONG i = g.Cmds; APR_HDR *h; BOOLEAN ok = FALSE;
    if (g.RemoteGone || i >= MAX_CMDS || size > sizeof g.Tx[0].P) return FALSE;
    g.Cmds++; h = &g.Tx[i].H;
    if (size) RtlCopyMemory(g.Tx[i].P, data, size);
    h->Field = APR_SEQ_CMD; h->Size = (USHORT)(sizeof *h + size);
    h->SrcSvc = h->DstSvc = svc; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = h->DstPort = 0; h->Token = 0x4d350101 + i; h->Opcode = opcode;
    g.AnswerOpcode = g.Answer[0] = g.Answer[1] = 0; g.WaitToken = h->Token;
    g.Log[i].Opcode = opcode;
    g.Log[i].SendResult = (ULONG)g.Api.Tx(g.Handle, h, h, h->Size, GLINK_TX_REQ_INTENT);
    if (!g.Log[i].SendResult && WaitFor(W_ANSWER, 3000))
        ok = rsp ? g.AnswerOpcode == rsp : g.AnswerOpcode == APR_BASIC_RSP && g.Answer[0] == opcode && !g.Answer[1];
    g.WaitToken = 0;
    g.Log[i].AnswerOpcode = g.AnswerOpcode; g.Log[i].Answer[0] = g.Answer[0]; g.Log[i].Answer[1] = g.Answer[1];
    Put(L"Commands", REG_BINARY, g.Log, g.Cmds * sizeof g.Log[0]);
    return ok;
}

static BOOLEAN Vote(ULONG i)                    // 0: macro block (3), 1: digital codec block (4)
{
    struct { ULONG Block; char Client[8]; } v = { 3 + i, "LPASS_H" };
    if (!Cmd(APR_SVC_AFE, AFE_VOTE, &v, sizeof v, AFE_VOTE_RSP)) return FALSE;
    g.Vote[i] = g.Answer[0];
    return g.Voted[i] = TRUE;
}
static BOOLEAN Clock(ULONG i, ULONG hz)
{
    struct { ULONG Size, Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor, Id, Hz; USHORT Attr, Root; ULONG Enable; } p =
        { 12 + 20, 0, 0, 0, 0x1028F, 0x10290, 20, 0, 1, CLK_TX_MCLK + i, hz, 1, 0, hz != 0 };
    _Static_assert(sizeof p == 16 + 12 + 20, "size");
    return Cmd(APR_SVC_AFE, AFE_SVC_PARAM, &p, sizeof p, 0);
}

// Register access. Once the ADSP is gone the audio block may have no power: then it is not touched any more.
static BOOLEAN Usable(ULONG b) { return g.Map[b] && (b == TLMM || !g.RemoteGone); }
static BOOLEAN MapBlock(ULONG b)
{
    PHYSICAL_ADDRESS a; a.QuadPart = Block[b].Phys;
    g.Map[b] = MmMapIoSpaceEx(a, Block[b].Size, PAGE_READWRITE | PAGE_NOCACHE);
    return g.Map[b] != NULL;
}
static ULONG Rd(ULONG b, ULONG off) { return Usable(b) ? READ_REGISTER_ULONG((volatile ULONG *)(g.Map[b] + off)) : 0; }
static void Wr(ULONG b, ULONG off, ULONG v) { if (Usable(b)) WRITE_REGISTER_ULONG((volatile ULONG *)(g.Map[b] + off), v); }

// Changes some bits and remembers the first value of the register for Undo. TRUE: the bits read back as written.
static BOOLEAN Set(ULONG b, ULONG off, ULONG mask, ULONG v)
{
    ULONG i, old;
    if (!Usable(b)) return FALSE;
    old = Rd(b, off);
    for (i = 0; i < g.Olds && (g.Old[i].Block != b || g.Old[i].Off != off); i++) ;
    if (i == g.Olds) {
        if (i == MAX_UNDO) return FALSE;
        g.Old[i].Block = (UCHAR)b; g.Old[i].Off = (USHORT)off; g.Old[i].Old = old; g.Olds++;
    }
    Wr(b, off, (old & ~mask) | v);
    return (Rd(b, off) & mask) == v;
}

static BOOLEAN Sane(const ULONG *v, ULONG n)     // all ones: the block does not answer, then nothing is written to it
{
    while (n--) if (v[n] == 0xFFFFFFFF) return FALSE;
    return !g.RemoteGone;
}

static BOOLEAN PinsOn(void)                     // function 1 (SoundWire), 2 mA; clock without pull, data with bus keeper; slew rate 1
{
    ULONG i, v[5]; BOOLEAN ok = TRUE;
    for (i = 0; i < 5; i++) if (!MapBlock(PIN0 + i)) return FALSE;
    for (i = 0; i < 5; i++) v[i] = Rd(PIN0 + i, 0);
    Put(L"PinsBefore", REG_BINARY, v, sizeof v);
    if (!Sane(v, RTL_NUMBER_OF(v))) return FALSE;
    ok &= Set(SLEW, 0, 0xFF, 0x55);
    for (i = 0; i < 4; i++) ok &= Set(PIN0 + i, 0, 0x3FF, i ? 0x006 : 0x004);
    for (i = 0; i < 5; i++) v[i] = Rd(PIN0 + i, 0);
    Put(L"PinsActive", REG_BINARY, v, sizeof v);
    return ok;
}

static BOOLEAN MacrosOn(void)                   // lpass-va-macro.c (frame sync generator), lpass-tx-macro.c
{
    BOOLEAN ok = TRUE; ULONG v[7];
    if (!MapBlock(VA) || !MapBlock(TX)) return FALSE;
    v[0] = Rd(VA, 0x00); v[1] = Rd(VA, 0x04); v[2] = Rd(VA, 0x80); v[3] = Rd(TX, 0x00); v[4] = Rd(TX, 0x04); v[5] = Rd(TX, 0x08); v[6] = Rd(TX, 0x90);
    Put(L"MacrosBefore", REG_BINARY, v, sizeof v);
    if (!Sane(v, RTL_NUMBER_OF(v))) return FALSE;
    ok &= Set(VA, 0x00, 1, 1);
    Set(VA, 0x04, 3, 3);                        // bit 1 clears the counter
    ok &= Set(VA, 0x04, 3, 1);
    ok &= Set(VA, 0x80, 2, 2);
    Set(TX, 0x08, 2, 2);                        // reset of the SoundWire block around its clock enable
    ok &= Set(TX, 0x08, 1, 1);
    ok &= Set(TX, 0x08, 2, 0);
    ok &= Set(TX, 0x00, 1, 1);
    Set(TX, 0x90, 1, 1);                        // 9.6 MHz mode. Not checked: on the phone the bit reads back as 0, Linux only looks at its cached copy
    ok &= Set(TX, 0x04, 1, 1);
    v[0] = Rd(VA, 0x00); v[1] = Rd(VA, 0x04); v[2] = Rd(VA, 0x80); v[3] = Rd(TX, 0x00); v[4] = Rd(TX, 0x04); v[5] = Rd(TX, 0x08); v[6] = Rd(TX, 0x90);
    Put(L"MacrosActive", REG_BINARY, v, sizeof v);
    return ok;
}

static BOOLEAN BusFound(void)                   // only reads the bus master; nothing is written to a block that is not the expected one
{
    ULONG v[3];
    if (!MapBlock(SWR)) return FALSE;
    v[0] = Rd(SWR, SWR_VERSION); PutU(L"BusVersion", v[0]);
    if (v[0] >> 16 != 0x0106) return FALSE;
    v[1] = Rd(SWR, SWR_MASTER_ID); v[2] = Rd(SWR, SWR_COMP_PARAMS); Put(L"BusInfo", REG_BINARY, v, sizeof v);
    return TRUE;
}

static BOOLEAN CodecReset(void)
{
    ULONG v[2]; BOOLEAN ok;
    Set(TLMM, 4, 2, 0);                         // low first, then output enable: GPIO function, 2 mA, no pull
    ok = Set(TLMM, 0, 0x3FF, 0x200);
    Sleep(1);
    Set(TLMM, 4, 2, 2);
    Sleep(5);
    v[0] = Rd(TLMM, 0); v[1] = Rd(TLMM, 4); Put(L"ResetPinActive", REG_BINARY, v, sizeof v);
    return ok && (v[1] & 3) == 3;               // driven high and really high
}

static BOOLEAN BusOn(void)                      // qcom_swrm_init; the interrupt to the CPU stays off, this driver polls
{
    ULONG i, v;
    v = Rd(CGCR, 0xA8); PutU(L"GateBefore", v);
    if (!Sane(&v, 1)) return FALSE;
    Set(CGCR, 0xA8, 2, 2); Sleep(1);
    if (!Set(CGCR, 0xA8, 2, 0)) return FALSE;   // clock gating by software: without it Linux could not talk to the codec
    g.BusOn = TRUE;
    Wr(SWR, SWR_INT_CPU_EN, 0);
    Wr(SWR, SWR_FRAME_BANK0, 1u << 3 | 7);      // 50 rows, 16 columns
    Wr(SWR, SWR_ENUM_CFG, 1);
    Wr(SWR, SWR_INT_MASK, 0x1FFFF);
    v = Rd(SWR, SWR_MCP_CFG);
    Wr(SWR, SWR_MCP_CFG, (v & ~(0x1Fu << 17)) | 0x1Fu << 17);
    Wr(SWR, SWR_BUS_CTRL, 2);
    Wr(SWR, SWR_FIFO_CFG, 0x80000007);
    Wr(SWR, SWR_COMP_CFG, 1);
    Wr(SWR, SWR_COMP_CFG, 2);
    Wr(SWR, SWR_INT_CLEAR, 0xFFFFFFFF);
    Wr(SWR, SWR_COMP_CFG, 3);
    for (i = 0; i < 100 && !g.RemoteGone; i++) { if (Rd(SWR, SWR_COMP_STATUS) & 1) { PutU(L"BusStartPolls", i); return TRUE; } Sleep(1); }
    return FALSE;
}
static void BusState(PCWSTR name)
{
    ULONG v[4]; v[0] = Rd(SWR, SWR_COMP_STATUS); v[1] = Rd(SWR, SWR_INT_STATUS); v[2] = Rd(SWR, SWR_FIFO_STATUS); v[3] = Rd(SWR, SWR_SLV_STATUS);
    Put(name, REG_BINARY, v, sizeof v);
}

// Waits until the codec has reported on the bus. Returns its device number or 0. All devices found are stored.
static ULONG FindCodec(void)
{
    ULONG i, n, st = 0, found = 0, id[2 * MAX_DEVICES];
    for (i = 0; i < 100 && !found && !g.RemoteGone; i++) {
        st = Rd(SWR, SWR_SLV_STATUS);
        RtlZeroMemory(id, sizeof id);
        for (n = 1; n <= MAX_DEVICES; n++) {
            if (!(st >> 2 * n & 3)) continue;
            id[2 * n - 2] = Rd(SWR, SWR_DEV_ID(n)); id[2 * n - 1] = Rd(SWR, SWR_DEV_ID(n) + 4);
            if (id[2 * n - 2] == CODEC_ID1 && (id[2 * n - 1] & 0xFFFF) == CODEC_ID2) found = n;
        }
        if (!found) Sleep(10);
    }
    PutU(L"DeviceStatus", st); PutU(L"DevicePolls", i); Put(L"DeviceIds", REG_BINARY, id, sizeof id); PutU(L"CodecDevice", found);
    return found;
}

static BOOLEAN CodecRead(ULONG dev, USHORT reg, UCHAR *val)
{
    ULONG i, k, v, cmd;
    g.ReadId = g.ReadId < 14 ? g.ReadId + 1 : 0;
    cmd = reg | (ULONG)g.ReadId << 16 | dev << 20 | 1u << 24;
    for (k = 0; k < 3 && !g.RemoteGone; k++) {
        if (k) { Sleep(1); Wr(SWR, SWR_FIFO_CMD, 1); }      // flush before another try
        Wr(SWR, SWR_RD_CMD, cmd);
        for (i = 0; i < 30 && !g.RemoteGone; i++) { Sleep(1); if (Rd(SWR, SWR_FIFO_STATUS) >> 16 & 0x1F) break; }
        if (i == 30 || g.RemoteGone) return FALSE;
        v = Rd(SWR, SWR_RD_FIFO);
        if ((v >> 8 & 15) == g.ReadId) { *val = (UCHAR)v; return TRUE; }
    }
    return FALSE;
}

// Returns 100 when the codec answered with the right numbers, otherwise 200 + the step that failed.
static ULONG Probe(void)
{
    static const USHORT reg[] = { 0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x3401, 0x3402, 0x3403, 0x3404, 0x34B0 };   // device ID, chip ID, fuse
    ULONG i, dev, v[RTL_NUMBER_OF(reg)]; LONG r; UCHAR c;
    Stage(1);
    if (KeQueryInterruptTime() < MIN_UPTIME_S * 10000000ULL) return 201;
    if (!MapBlock(TLMM)) return 201;
    v[0] = Rd(TLMM, 0); v[1] = Rd(TLMM, 4); Put(L"ResetPinBefore", REG_BINARY, v, 8);
    if (v[0] & 0x3C) return 201;                // not a plain GPIO: somebody uses the pin for something else
    Stage(2); r = g.Api.Open(&g.Cfg, &g.Handle); PutU(L"OpenResult", (ULONG)r);
    if (r || !g.Handle) { g.Handle = NULL; return 202; }
    if (!WaitFor(W_CONNECT, 5000)) return 202;
    for (i = 0; i < FIRST_INTENTS; i++) AddIntent(g.Handle, INTENT_SIZE);
    Stage(3); if (!Cmd(APR_SVC_CORE, CORE_GET_STATE, NULL, 0, CORE_STATE_RSP) || !g.Answer[0]) return 203;
    Stage(4); if (!Vote(0) || !Vote(1)) return 204;
    Stage(5); for (i = 0; i < 2; i++) { g.ClockOn[i] = TRUE; if (!Clock(i, 19200000)) return 205; }
    Stage(6); if (!PinsOn()) return 206;
    Stage(7); if (!MacrosOn()) return 207;
    Stage(8); if (!BusFound()) return 208;
    Stage(9); if (!CodecReset()) return 209;
    Stage(10); if (!MapBlock(CGCR)) return 210;
    if (!BusOn()) { BusState(L"BusFailed"); return 210; }
    Stage(11); dev = FindCodec(); BusState(L"BusRunning");
    if (!dev) return 211;
    Stage(12);
    for (i = 0; i < RTL_NUMBER_OF(reg); i++) {  // register << 16 | value
        if (!CodecRead(dev, reg[i], &c)) { BusState(L"ReadFailed"); return 212; }
        v[i] = (ULONG)reg[i] << 16 | c;
        Put(L"CodecRegisters", REG_BINARY, v, (i + 1) * sizeof v[0]);
    }
    BusState(L"BusAfterRead");
    return (v[8] & 0xFF) == 0x0D && (v[9] & 0xFF) == 0x01 ? 100 : 212;
}

// Everything back in reverse order.
static void Undo(void)
{
    ULONG i;
    Stage(20); if (g.BusOn) { Wr(SWR, SWR_COMP_CFG, 0); Wr(SWR, SWR_BUS_CTRL, 0); (void)Rd(SWR, SWR_COMP_STATUS); }
    Stage(21);
    for (i = g.Olds; i--;) { Wr(g.Old[i].Block, g.Old[i].Off, g.Old[i].Old); (void)Rd(g.Old[i].Block, g.Old[i].Off); }     // the read makes sure the write has arrived
    if (g.Map[TLMM]) { ULONG v[2]; v[0] = Rd(TLMM, 0); v[1] = Rd(TLMM, 4); Put(L"ResetPinAfter", REG_BINARY, v, sizeof v); }
    for (i = 0; i < BLOCKS; i++) if (g.Map[i]) { MmUnmapIoSpace((PVOID)g.Map[i], Block[i].Size); g.Map[i] = NULL; }
    Stage(22); for (i = 2; i--;) if (g.ClockOn[i]) Clock(i, 0);
    Stage(23);
    for (i = 2; i--;) if (g.Voted[i]) { ULONG v[2] = { 3 + i, 0 }; v[1] = g.Vote[i]; Cmd(APR_SVC_AFE, AFE_DEVOTE, v, sizeof v, 0); }
}

static void Run(void *ctx)
{
    ULONG r;
    UNREFERENCED_PARAMETER(ctx);
    r = Probe(); PutU(L"ProbeResult", r);
    Undo();
    PutU(L"RxCount", g.RxCount); PutU(L"TxAbort", (ULONG)g.TxAbort); PutU(L"Dropped", (ULONG)g.Dropped); PutU(L"RemoteGone", (ULONG)g.RemoteGone);
    Stage(r);
    KeSetEvent(&g.Finished, IO_NO_INCREMENT, FALSE);
    // Keep returning receive buffers until the ADSP side goes away (restart or shutdown), then close our side.
    if (g.Handle) {
        while (!g.RemoteGone) { Drain(); KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, NULL); }
        Drain();
        g.Api.Close(g.Handle);
    }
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
    PutU(L"ProbeResult", 0); Stage(0);
    s = FindGlink();
    PutU(L"GlinkStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) goto fail;
    g.Cfg.Transport = "SMEM"; g.Cfg.RemoteSs = "lpass"; g.Cfg.Name = "apr_audio_svc"; g.Cfg.Priv = &g;
    g.Cfg.Rx = OnRx; g.Cfg.TxDone = OnTxDone; g.Cfg.State = OnState; g.Cfg.RxIntentReq = OnRxIntentReq;
    g.Cfg.RxAbort = OnRxAbort; g.Cfg.TxAbort = OnTxAbort; g.Cfg.IntentTimeoutMs = 2000;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    s = PsCreateSystemThread(&th, THREAD_ALL_ACCESS, &oa, NULL, NULL, Run, NULL);
    if (!NT_SUCCESS(s)) goto fail;
    ZwClose(th);
    t.QuadPart = -25 * 10000000LL;
    KeWaitForSingleObject(&g.Finished, Executive, KernelMode, FALSE, &t);
    return STATUS_SUCCESS;
fail:
    ZwClose(g.Key); g.Key = NULL;
    return s;
}
