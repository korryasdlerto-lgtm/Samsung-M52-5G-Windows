// SPDX-License-Identifier: BSD-2-Clause
// m52melody: test driver. Plays a short quiet melody in the loud speaker from a buffer in Windows memory, then switches everything off again.
// The ADSP reads the buffer through the system MMU (stream 0x1801), set up with the interface of qcsmmu7280.sys.
// Order of steps and all values follow the working Linux port, see README.md. Loaded by hand (sc start m52melody).
// Results: HKLM\SYSTEM\CurrentControlSet\Services\m52melody\Result. No unload routine: GLINK keeps pointers to the callbacks until a restart.
#include <ntifs.h>
#include <reshub.h>
#include <spb.h>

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

// Interface published by qcsmmu7280.sys (size 0x1A0, version 2). Only the functions used here are named, see README.md.
static const GUID SMMU_DEVICE   = { 0x36079ae4, 0x78e8, 0x452d, { 0xaf, 0x50, 0x0c, 0xff, 0x78, 0xb2, 0xf1, 0xca } };
static const GUID SMMU_API      = { 0xc178bd17, 0x15dc, 0x4145, { 0xa9, 0x07, 0x61, 0x32, 0x7e, 0xc6, 0x28, 0x4d } };
#define SMMU_API_SIZE 0x1A0
#define SMMU_API_VERSION 2
typedef struct { ULONGLONG Count; struct { UCHAR Bank; void *Handle; ULONG Type; } E[12]; } SMMU_BANKS;
C_ASSERT(sizeof(SMMU_BANKS) == 0x128 && FIELD_OFFSET(SMMU_BANKS, E[0].Handle) == 0x10);
typedef struct {
    INTERFACE Hdr;
    void *R20[2];
    LONG (*GetBanks)(void *ctx, ULONG client, SMMU_BANKS *out);
    void *R38[3];
    void *(*Create)(ULONGLONG base, ULONGLONG size, ULONG flags);       // address space
    LONG (*Free)(void *space);
    void *R60;
    void *(*Reserve)(void *space, ULONGLONG size, ULONG align, ULONG flags);
    void *R70;
    LONG (*Unreserve)(void *range);
    void *R80[2];
    LONG (*Back)(void *range, PMDL mdl);
    LONG (*Unback)(void *range);
    void *(*Assoc)(void *space, void *bank, ULONG flags);
    LONG (*Deassoc)(void *assoc);
    LONG (*Activate)(void *assoc);
    LONG (*Deactivate)(void *assoc);
    ULONGLONG (*Address)(void *range);                                  // 1 = error
    void *RC8[23];
    BOOLEAN (*IsIommu)(void);
    void *R188[2];
    LONG (*Power)(void *ctx, BOOLEAN on, ULONG client);
} SMMU_DDI;
C_ASSERT(FIELD_OFFSET(SMMU_DDI, GetBanks) == 0x30 && FIELD_OFFSET(SMMU_DDI, Create) == 0x50 && FIELD_OFFSET(SMMU_DDI, Reserve) == 0x68 && FIELD_OFFSET(SMMU_DDI, Unreserve) == 0x78);
C_ASSERT(FIELD_OFFSET(SMMU_DDI, Back) == 0x90 && FIELD_OFFSET(SMMU_DDI, Address) == 0xC0 && FIELD_OFFSET(SMMU_DDI, IsIommu) == 0x180 && FIELD_OFFSET(SMMU_DDI, Power) == 0x198 && sizeof(SMMU_DDI) == SMMU_API_SIZE);
// Distance of each used function from GetBanks in the known driver build: any other build is refused.
static const struct { USHORT Offset; LONG Distance; } SmmuLayout[] = {
    { 0x50, 0x1E0 }, { 0x58, 0x320 }, { 0x68, 0x590 }, { 0x78, 0x830 }, { 0x90, 0xBD0 }, { 0x98, 0xE50 }, { 0xA0, 0xF80 }, { 0xA8, 0x10C0 },
    { 0xB0, 0x11F0 }, { 0xB8, 0x1320 }, { 0xC0, 0x1450 }, { 0x180, 0x2FC0 }, { 0x198, -0x140 } };
#define SMMU_PHYS     0x15000000
#define SMMU_CLIENT   7                         // LPASS_Q6
#define SMMU_BANK     22                        // S1_AUDIO_1
#define SMMU_STREAM   0x1801
#define SMMU_FAULTS   0xC00001FE                // FSR fault bits; bits 10:9 only tell the table format (2 = AArch64)
#define SMMU_BANKPAGE 0x80                      // first context bank page
#define ADSP_SID      (SMMU_STREAM & 15)        // upper 32 address bits for the ADSP. With 0 it would use a physical address and the phone hangs.
#define IOVA_BASE     0x10000000                // address range used by Linux and Android for this stream
#define IOVA_SIZE     0x10000000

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
#define AFE_PORT_START   0x000100E5             // sound/soc/qcom/qdsp6/q6afe.c
#define AFE_PORT_STOP    0x000100E6
#define AFE_PORT_PARAM   0x000100EF
#define AFE_SVC_PARAM    0x000100F3
#define AFE_VOTE         0x000100F4
#define AFE_VOTE_RSP     0x000100F5
#define AFE_DEVOTE       0x000100F6
#define APR_SVC_ASM      7
#define APR_SVC_ADM      8
#define ADM_MAP          0x00010325             // sound/soc/qcom/qdsp6/q6adm.c
#define ADM_OPEN         0x00010326
#define ADM_CLOSE        0x00010327
#define ADM_OPEN_RSP     0x00010329
#define ASM_CLOSE        0x00010BCD             // sound/soc/qcom/qdsp6/q6asm.c
#define ASM_MEM_MAP      0x00010D92
#define ASM_MEM_MAP_RSP  0x00010D93
#define ASM_MEM_UNMAP    0x00010D94
#define ASM_FORMAT       0x00010D98
#define ASM_WRITE_DONE   0x00010D99
#define ASM_RUN          0x00010DAA
#define ASM_WRITE        0x00010DAB
#define ASM_OPEN_WRITE   0x00010DB3
#define SESSION          1
#define STREAM_PORT      (SESSION << 8 | 1)
#define PORT_SPEAKER     0x1016                 // QUINARY_MI2S_RX

// Loudness. The amplifier gain field is linear, 195 is the normal value: 48 keeps even a full scale signal 12 dB below it.
#define AMP_GAIN 48
#define AMPLITUDE 8000                          // of 32767, -12 dB
static const USHORT Notes[] = { 523, 659, 784, 1047, 784, 659, 523 };   // Hz
#define NOTE_SAMPLES 24000                      // half a second
#define PERIOD  16384                           // bytes: 8192 samples, 171 ms
#define PERIODS 24                              // 4.1 s: 3.5 s melody, the rest is silence
#define QUEUED  4                               // buffers handed to the ADSP in advance
#define GUARD   0x10000                         // silent pages before and after the sound, mapped for the system MMU but never given to the ADSP
#define SOUND_SIZE (PERIOD * PERIODS)
#define TOTAL_SIZE (SOUND_SIZE + 2 * GUARD)
C_ASSERT(RTL_NUMBER_OF(Notes) * NOTE_SAMPLES * 2 < SOUND_SIZE && SOUND_SIZE % 4096 == 0);

// Audio pins 6-9 (clock, word select, data 0, data 1): function 2 (i2s1), drive 4 mA, no pull, output enable, as in the Linux port.
#define LPI_PINS_PHYS 0x033C6000
#define LPI_PIN_STEP  0x1000
#define LPI_PIN_CFG   0x248                     // bits 1:0 pull, 5:2 function, 8:6 drive / 2 - 1, 9 output enable
#define LPI_PIN_MASK  0x3FF

#define INTENT_SIZE 1024
#define FIRST_INTENTS 8
#define MAX_INTENTS 32                          // also the size of the receive ring, so it cannot overflow
#define MAX_CMDS 32
#define AMP_ADDRESS 0x34
#define ENUM_KEY L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Enum\\ACPI\\M52A9878\\0\\LogConf"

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
    struct { APR_HDR H; ULONG P[8]; } Wr[PERIODS];      // sound buffers handed over
    ULONG Sent, Done, WriteError, DoneMs[PERIODS]; ULONGLONG Start;
    HANDLE Key;
    // shared memory
    SMMU_DDI Smmu; SMMU_BANKS Banks; PMDL Mdl; short *Sound; void *Space, *Assoc, *Range;
    BOOLEAN Powered, Active, Backed, Mapped, StreamOpen, CoppOpen; ULONG Address, MapHandle; USHORT Copp;
    volatile UCHAR *Global, *Bank;
    // amplifier
    HANDLE Amp;
    volatile LONG Stuck;                        // an I2C request did not finish: its buffers may still be used, no further I2C
    struct { SPB_TRANSFER_LIST List; SPB_TRANSFER_LIST_ENTRY Second; } Seq;
    IO_STATUS_BLOCK Io;
    UCHAR Out[3], Val[2];
    NTSTATUS AmpStatus;                         // first I2C error since it was cleared
    RH_QUERY_CONNECTION_PROPERTIES_INPUT_BUFFER Q;
    __declspec(align(8)) UCHAR Info[512];
    __declspec(align(8)) UCHAR Res[512];
    // what has to be undone
    ULONG Vote[2]; BOOLEAN Voted[2], PinsSet, ClockOn, PortOn, AmpTouched;
    volatile UCHAR *Pins; ULONG OldPin[4];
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
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "m52melody: stage %lu\n", s);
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
            } else if (hl >= sizeof hd && hl <= n && hd.SrcDomain == APR_DOMAIN_ADSP && hd.SrcSvc == APR_SVC_ASM) {
                ULONG w[4] = { 0 };
                RtlCopyMemory(w, (UCHAR *)p + hl, min(n - hl, sizeof w));
                if (hd.Opcode == ASM_WRITE_DONE) {                      // address, map handle, status; in the order they were sent
                    if (g.Done < g.Sent && hd.Token == g.Wr[g.Done].H.Token && w[0] == g.Wr[g.Done].P[0] && w[1] == ADSP_SID && !w[3]) {
                        g.DoneMs[g.Done] = (ULONG)((KeQueryInterruptTime() - g.Start) / 10000); g.Done++;
                    } else if (!g.WriteError) g.WriteError = w[3] ? w[3] : 0xFFFF;
                } else if (hd.Opcode == APR_BASIC_RSP && w[0] == ASM_WRITE && w[1] && !g.WriteError) g.WriteError = w[1];
            }
        }
        g.Api.RxDone(g.Handle, p, !g.RemoteGone);
    }
}

enum { W_CONNECT, W_ANSWER, W_TIME, W_BUFFER };     // W_BUFFER: room for the next buffer, or all finished
static BOOLEAN WaitFor(ULONG what, ULONG ms)
{
    ULONGLONG end = KeQueryInterruptTime() + ms * 10000ULL;
    for (;;) {
        ULONGLONG now; LARGE_INTEGER t;
        Drain();
        if (what == W_CONNECT && g.Connected) return TRUE;
        if (what == W_ANSWER && !g.WaitToken) return TRUE;
        if (what == W_BUFFER && (g.WriteError || (g.Sent < PERIODS ? g.Sent - g.Done < QUEUED : g.Done == PERIODS))) return !g.WriteError;
        now = KeQueryInterruptTime();
        if (now >= end || g.RemoteGone) return FALSE;
        t.QuadPart = -(LONGLONG)(end - now);
        KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, &t);
    }
}
static void Sleep(ULONG ms) { LARGE_INTEGER t; t.QuadPart = -(LONGLONG)ms * 10000; KeDelayExecutionThread(KernelMode, FALSE, &t); }

// Sends one command and waits for its answer. TRUE: the ADSP answered with "rsp", or with a plain result without error if rsp is 0.
static BOOLEAN CmdPort(UCHAR svc, USHORT src, USHORT dst, ULONG opcode, const void *data, ULONG size, ULONG rsp)
{
    ULONG i = g.Cmds; APR_HDR *h; BOOLEAN ok = FALSE;
    if (g.RemoteGone || i >= MAX_CMDS || size > sizeof g.Tx[0].P) return FALSE;
    g.Cmds++; h = &g.Tx[i].H;
    if (size) RtlCopyMemory(g.Tx[i].P, data, size);
    h->Field = APR_SEQ_CMD; h->Size = (USHORT)(sizeof *h + size);
    h->SrcSvc = h->DstSvc = svc; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = src; h->DstPort = dst; h->Token = 0x4d350101 + i; h->Opcode = opcode;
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

static BOOLEAN Cmd(UCHAR svc, ULONG opcode, const void *data, ULONG size, ULONG rsp) { return CmdPort(svc, 0, 0, opcode, data, size, rsp); }
static BOOLEAN Refused(ULONG opcode) { return g.AnswerOpcode == APR_BASIC_RSP && g.Answer[0] == opcode && g.Answer[1]; }   // a clear "no", not a missing answer

static BOOLEAN Vote(ULONG i)                    // 0: macro block (3), 1: digital codec block (4)
{
    struct { ULONG Block; char Client[8]; } v = { 3 + i, "LPASS_H" };
    if (!Cmd(APR_SVC_AFE, AFE_VOTE, &v, sizeof v, AFE_VOTE_RSP)) return FALSE;
    g.Vote[i] = g.Answer[0];
    return g.Voted[i] = TRUE;
}
static BOOLEAN Clock(ULONG hz)                  // bit clock of the speaker interface
{
    struct { ULONG Size, Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor, Id, Hz; USHORT Attr, Root; ULONG Enable; } p =
        { 12 + 20, 0, 0, 0, 0x1028F, 0x10290, 20, 0, 1, 0x10B, hz, 1, 0, hz != 0 };
    _Static_assert(sizeof p == 16 + 12 + 20, "size");
    return Cmd(APR_SVC_AFE, AFE_SVC_PARAM, &p, sizeof p, 0);
}
static BOOLEAN PortConfig(void)                 // mono, 24 bit, 48 kHz, data line SD1, clocks from the ADSP; padded to 36 bytes like Linux
{
    struct { USHORT Port, Size; ULONG Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor; USHORT Bits, Line, Stereo, WsInternal; ULONG Rate; USHORT Format, Rsv2; ULONG Pad[4]; } p =
        { PORT_SPEAKER, 12 + 36, 0, 0, 0, 0x1020C, 0x1020D, 36, 0, 1, 24, 2, 0, 1, 48000, 0, 0, { 0 } };
    _Static_assert(sizeof p == 16 + 12 + 36, "size");
    return Cmd(APR_SVC_AFE, AFE_PORT_PARAM, &p, sizeof p, 0);
}
static BOOLEAN Port(ULONG opcode) { ULONG p = PORT_SPEAKER; return Cmd(APR_SVC_AFE, opcode, &p, sizeof p, 0); }

// Sound stream in the ADSP: memory, stream (ASM), device (ADM), connection of both.
static BOOLEAN MemMap(void)
{
    struct { USHORT Pool, Regions; ULONG Flags, Lsw, Msw, Size; } p = { 3, 1, 0, g.Address + GUARD, ADSP_SID, SOUND_SIZE };
    _Static_assert(sizeof p == 20 && ADSP_SID == 1, "size");
    g.Mapped = TRUE;
    if (Cmd(APR_SVC_ASM, ASM_MEM_MAP, &p, sizeof p, ASM_MEM_MAP_RSP) && g.Answer[0]) { g.MapHandle = g.Answer[0]; return TRUE; }
    if (Refused(ASM_MEM_MAP)) g.Mapped = FALSE;
    return FALSE;
}
static BOOLEAN StreamOpen(void)
{
    struct { ULONG Mode; USHORT Sink, Bits; ULONG Topology, Format; } p = { 0, 0, 16, 0x10C68, 0x10DA5 };
    _Static_assert(sizeof p == 16, "size");
    g.StreamOpen = TRUE;
    if (CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_OPEN_WRITE, &p, sizeof p, 0)) return TRUE;
    if (Refused(ASM_OPEN_WRITE)) g.StreamOpen = FALSE;
    return FALSE;
}
static BOOLEAN DeviceOpen(void)                 // 24 bit, mono, 48 kHz like the port
{
    struct { USHORT Flags, Path, Port, Port2; ULONG Topology; USHORT Channels, Bits; ULONG Rate; UCHAR Map[8]; } p = { 0, 1, PORT_SPEAKER, 0, 0x10312, 1, 24, 48000, { 3 } };
    _Static_assert(sizeof p == 28, "size");
    if (!CmdPort(APR_SVC_ADM, PORT_SPEAKER, PORT_SPEAKER, ADM_OPEN, &p, sizeof p, ADM_OPEN_RSP) || g.Answer[0] || (USHORT)g.Answer[1] == 0xFF) return FALSE;
    g.Copp = (USHORT)g.Answer[1];
    return g.CoppOpen = TRUE;
}
static BOOLEAN Route(void)
{
    struct { ULONG Matrix, Sessions; USHORT Session, Copps, Copp, Rsv; } p = { 0, 1, SESSION, 1, 0, 0 };
    _Static_assert(sizeof p == 16, "size");
    p.Copp = g.Copp;
    return Cmd(APR_SVC_ADM, ADM_MAP, &p, sizeof p, 0);
}
static BOOLEAN Format(void)
{
    struct { ULONG Size; USHORT Channels, Bits; ULONG Rate; USHORT Signed, Rsv; UCHAR Map[8]; } p = { 20, 1, 16, 48000, 1, 0, { 3 } };
    _Static_assert(sizeof p == 24, "size");
    return CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_FORMAT, &p, sizeof p, 0);
}
static BOOLEAN StreamRun(void) { ULONG p[3] = { 0 }; return CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_RUN, p, sizeof p, 0); }
static BOOLEAN Write(void)                      // hands over the next buffer, does not wait
{
    ULONG i = g.Sent, *p = g.Wr[i].P; APR_HDR *h = &g.Wr[i].H;
    h->Field = APR_SEQ_CMD; h->Size = sizeof g.Wr[0]; h->SrcSvc = h->DstSvc = APR_SVC_ASM; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = h->DstPort = STREAM_PORT; h->Token = 0x4d360000 + i; h->Opcode = ASM_WRITE;
    p[0] = g.Address + GUARD + i * PERIOD; p[1] = ADSP_SID; p[2] = g.MapHandle; p[3] = PERIOD; p[4] = i; p[5] = p[6] = p[7] = 0;
    g.Sent++;
    return !g.Api.Tx(g.Handle, h, h, h->Size, GLINK_TX_REQ_INTENT);
}

static void Compose(short *out)                 // sine from two parabolas, each note fades out; the rest of the buffer is already zero
{
    ULONG n, i, phase = 0;
    for (n = 0; n < RTL_NUMBER_OF(Notes); n++) for (i = 0; i < NOTE_SAMPLES; i++) {
        LONG x = (LONG)phase >> 16, y = x * (32768 - (x < 0 ? -x : x)) / 8192, level = i < 480 ? (LONG)i * 50 : NOTE_SAMPLES - (LONG)i;    // 10 ms rise
        LONG z = y * ((y < 0 ? -y : y) / 2) / 16384;
        if (level > NOTE_SAMPLES - (LONG)i) level = NOTE_SAMPLES - (LONG)i;
        y += (z - y) * 7 / 32;
        *out++ = (short)(y * (AMPLITUDE * level / NOTE_SAMPLES) / 32768);
        phase += (ULONG)(((ULONGLONG)Notes[n] << 32) / 48000);
    }
}

// Reads the MMU registers back (power is held): stream 0x1801 must be translated by bank 22 and the bank must be on. Otherwise the ADSP
// would reach physical memory at our address and the phone would hang, so then nothing is handed over.
static BOOLEAN CheckStream(PCWSTR name)
{
    ULONG v[12] = { 0 }, i, n;
#define GR(o) READ_REGISTER_ULONG((volatile ULONG *)(g.Global + (o)))
#define BR(o) READ_REGISTER_ULONG((volatile ULONG *)(g.Bank + (o)))
    v[0] = GR(0x20); v[1] = GR(0x24); n = v[0] & 0xFF;
    for (i = 0; i < n; i++) {
        ULONG m = GR(0x800 + 4 * i);
        if (m >> 31 && !((SMMU_STREAM ^ m) & 0x7FFF & ~(m >> 16))) { v[2]++; v[3] = m; v[4] = GR(0xC00 + 4 * i); }
    }
    v[5] = BR(0x00); v[6] = BR(0x20); v[7] = BR(0x24); v[8] = BR(0x30); v[9] = BR(0x58); v[10] = BR(0x60); v[11] = BR(0x64);    // SCTLR TTBR0 TCR FSR FAR
    Put(name, REG_BINARY, v, sizeof v);
    return !(v[1] >> 31) && 2u << (v[1] >> 28 & 7) == SMMU_BANKPAGE && v[2] == 1 && !(v[4] >> 16 & 3) && (v[4] & 0xFF) == SMMU_BANK && v[5] & 1
        && (v[6] >> 12 || v[7] & 0xFFFF) && !(v[9] & SMMU_FAULTS);
}

static NTSTATUS Memory(void)
{
    PHYSICAL_ADDRESS lo, hi, a; LONG r; ULONGLONG at;
    lo.QuadPart = 0; hi.QuadPart = 0x400000000; a.QuadPart = 0;
    if (g.Smmu.IsIommu()) return STATUS_NOT_SUPPORTED;
    r = g.Smmu.GetBanks(g.Smmu.Hdr.Context, SMMU_CLIENT, &g.Banks);
    if (r || !g.Banks.Count || g.Banks.Count > 12 || g.Banks.E[0].Bank != SMMU_BANK || !g.Banks.E[0].Handle) return STATUS_NOT_FOUND;
    // same allocation as qcadcm7280.sys: whole size required, contiguous if possible, write combined
    g.Mdl = MmAllocatePagesForMdlEx(lo, hi, a, TOTAL_SIZE, MmWriteCombined, MM_ALLOCATE_FULLY_REQUIRED | MM_ALLOCATE_PREFER_CONTIGUOUS);
    if (!g.Mdl) return STATUS_INSUFFICIENT_RESOURCES;
    g.Sound = MmMapLockedPagesSpecifyCache(g.Mdl, KernelMode, MmWriteCombined, NULL, FALSE, HighPagePriority | MdlMappingNoExecute);
    if (!g.Sound) return STATUS_INSUFFICIENT_RESOURCES;
    RtlZeroMemory(g.Sound, TOTAL_SIZE);
    Compose(g.Sound + GUARD / 2);
    __dsb(_ARM64_BARRIER_SY);
    if (g.Smmu.Power(g.Smmu.Hdr.Context, TRUE, SMMU_CLIENT)) return STATUS_POWER_STATE_INVALID;
    g.Powered = TRUE;
    g.Space = g.Smmu.Create(IOVA_BASE, IOVA_SIZE, 0); if (!g.Space) return STATUS_NO_MEMORY;
    g.Assoc = g.Smmu.Assoc(g.Space, g.Banks.E[0].Handle, 0); if (!g.Assoc) return STATUS_DEVICE_BUSY;
    r = g.Smmu.Activate(g.Assoc); if (r) return r; g.Active = TRUE;
    g.Range = g.Smmu.Reserve(g.Space, TOTAL_SIZE, 2, 0x1E1); if (!g.Range) return STATUS_NO_MEMORY;
    r = g.Smmu.Back(g.Range, g.Mdl); if (r) return r; g.Backed = TRUE;
    at = g.Smmu.Address(g.Range);
    if (at < IOVA_BASE || at > IOVA_BASE + IOVA_SIZE - TOTAL_SIZE || at & 0xFFF) return STATUS_INVALID_ADDRESS;
    g.Address = (ULONG)at; PutU(L"Address", g.Address);
    a.QuadPart = SMMU_PHYS; g.Global = MmMapIoSpaceEx(a, 0x1000, PAGE_READONLY | PAGE_NOCACHE);
    a.QuadPart = SMMU_PHYS + (SMMU_BANKPAGE + SMMU_BANK) * 0x1000; g.Bank = MmMapIoSpaceEx(a, 0x1000, PAGE_READONLY | PAGE_NOCACHE);
    if (!g.Global || !g.Bank) return STATUS_INSUFFICIENT_RESOURCES;
    return CheckStream(L"SmmuBefore") ? STATUS_SUCCESS : STATUS_DEVICE_CONFIGURATION_ERROR;
}
// Only after the ADSP confirmed that it no longer uses the buffer. A failed step stops here: what is left stays until the restart.
static BOOLEAN MemoryFree(void)
{
    if (g.Global && g.Bank) CheckStream(L"SmmuAfter");
    if (g.Global) MmUnmapIoSpace((PVOID)g.Global, 0x1000);
    if (g.Bank) MmUnmapIoSpace((PVOID)g.Bank, 0x1000);
    if (g.Backed && g.Smmu.Unback(g.Range)) return FALSE;
    if (g.Range && g.Smmu.Unreserve(g.Range)) return FALSE;
    if (g.Active && g.Smmu.Deactivate(g.Assoc)) return FALSE;
    if (g.Assoc && g.Smmu.Deassoc(g.Assoc)) return FALSE;
    if (g.Space && g.Smmu.Free(g.Space)) return FALSE;
    if (g.Powered) g.Smmu.Power(g.Smmu.Hdr.Context, FALSE, SMMU_CLIENT);
    if (g.Sound) MmUnmapLockedPages(g.Sound, g.Mdl);
    if (g.Mdl) { MmFreePagesFromMdl(g.Mdl); ExFreePool(g.Mdl); }
    return TRUE;
}

// The registers answer only while the ADSP keeps the audio block powered, so this is called only after both votes succeeded.
static BOOLEAN PinsOn(void)
{
    PHYSICAL_ADDRESS a; ULONG i, now[4]; BOOLEAN ok = TRUE;
    a.QuadPart = LPI_PINS_PHYS;
    g.Pins = MmMapIoSpaceEx(a, 4 * LPI_PIN_STEP, PAGE_READWRITE | PAGE_NOCACHE);
    if (!g.Pins) return FALSE;
    for (i = 0; i < 4; i++) g.OldPin[i] = READ_REGISTER_ULONG((volatile ULONG *)(g.Pins + i * LPI_PIN_STEP));
    Put(L"PinsBefore", REG_BINARY, g.OldPin, sizeof g.OldPin);
    if (g.Key) ZwFlushKey(g.Key);
    g.PinsSet = TRUE;
    for (i = 0; i < 4; i++) {
        volatile ULONG *r = (volatile ULONG *)(g.Pins + i * LPI_PIN_STEP);
        WRITE_REGISTER_ULONG(r + 1, 2);         // output value high before output enable
        WRITE_REGISTER_ULONG(r, (g.OldPin[i] & ~LPI_PIN_MASK) | LPI_PIN_CFG);
        now[i] = READ_REGISTER_ULONG(r);
        if ((now[i] & LPI_PIN_MASK) != LPI_PIN_CFG) ok = FALSE;
    }
    Put(L"PinsActive", REG_BINARY, now, sizeof now);
    return ok;
}

static NTSTATUS Open(PCWSTR path, HANDLE *h)
{
    OBJECT_ATTRIBUTES oa; UNICODE_STRING n; IO_STATUS_BLOCK io;
    RtlInitUnicodeString(&n, path);
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    return ZwCreateFile(h, GENERIC_READ | GENERIC_WRITE, &oa, &io, NULL, 0, 0, FILE_OPEN, 0, NULL, 0);
}

// One control request (or, with code 0, a plain write), at most 3 seconds.
static NTSTATUS Control(HANDLE h, ULONG code, void *in, ULONG inSize, void *out, ULONG outSize)
{
    HANDLE ev; OBJECT_ATTRIBUTES oa; LARGE_INTEGER t; NTSTATUS s;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    s = ZwCreateEvent(&ev, EVENT_ALL_ACCESS, &oa, NotificationEvent, FALSE);
    if (!NT_SUCCESS(s)) return s;
    if (code) s = ZwDeviceIoControlFile(h, ev, NULL, NULL, &g.Io, code, in, inSize, out, outSize);
    else { t.QuadPart = 0; s = ZwWriteFile(h, ev, NULL, NULL, &g.Io, in, inSize, &t, NULL); }
    if (s == STATUS_PENDING) {
        t.QuadPart = -3 * 10000000LL;
        if (ZwWaitForSingleObject(ev, FALSE, &t) != STATUS_SUCCESS) { InterlockedExchange(&g.Stuck, 1); return STATUS_IO_TIMEOUT; }
        s = g.Io.Status;
    }
    ZwClose(ev);
    return s;
}

// The connection number Windows assigned to the amplifier at this boot (first I2C connection of the device).
static NTSTATUS FindConnection(LARGE_INTEGER *id)
{
    OBJECT_ATTRIBUTES oa; UNICODE_STRING n; HANDLE k; ULONG len, i; NTSTATUS s;
    KEY_VALUE_PARTIAL_INFORMATION *v = (void *)g.Res; CM_RESOURCE_LIST *r; CM_PARTIAL_RESOURCE_LIST *p;
    RtlInitUnicodeString(&n, ENUM_KEY);
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    s = ZwOpenKey(&k, KEY_QUERY_VALUE, &oa);
    if (!NT_SUCCESS(s)) return s;
    RtlInitUnicodeString(&n, L"BootConfig");
    s = ZwQueryValueKey(k, &n, KeyValuePartialInformation, v, sizeof g.Res, &len);
    ZwClose(k);
    if (!NT_SUCCESS(s)) return s;
    len = v->DataLength;
    if (len < FIELD_OFFSET(CM_RESOURCE_LIST, List[0].PartialResourceList.PartialDescriptors)) return STATUS_NOT_FOUND;
    r = (CM_RESOURCE_LIST *)g.Info;             // copied, because the data in the value is only 4-byte aligned
    if (len > sizeof g.Info) return STATUS_BUFFER_OVERFLOW;
    RtlCopyMemory(g.Info, v->Data, len);
    p = &r->List[0].PartialResourceList;
    if (r->Count != 1 || p->Count > (len - FIELD_OFFSET(CM_RESOURCE_LIST, List[0].PartialResourceList.PartialDescriptors)) / sizeof p->PartialDescriptors[0]) return STATUS_NOT_FOUND;
    for (i = 0; i < p->Count; i++) {
        CM_PARTIAL_RESOURCE_DESCRIPTOR *d = &p->PartialDescriptors[i];
        if (d->Type == CmResourceTypeConnection && d->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_SERIAL && d->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C) {
            id->LowPart = d->u.Connection.IdLowPart; id->HighPart = d->u.Connection.IdHighPart;
            return STATUS_SUCCESS;
        }
    }
    return STATUS_NOT_FOUND;
}

// Asks Windows what this connection is and accepts only address 0x34 on \_SB.I2C2: a stale number must not reach another chip.
static NTSTATUS CheckConnection(LARGE_INTEGER id)
{
    HANDLE h; NTSTATUS s; ULONG n, i; PNP_SERIAL_BUS_DESCRIPTOR d; USHORT addr; static const char bus[] = "\\_SB.I2C2";
    RH_QUERY_CONNECTION_PROPERTIES_OUTPUT_BUFFER *o = (void *)g.Info;
    s = Open(RESOURCE_HUB_DEVICE_NAME, &h);
    if (!NT_SUCCESS(s)) return s;
    g.Q.Version = RH_QUERY_CONNECTION_PROPERTIES_INPUT_VERSION; g.Q.QueryType = ConnectionIdType; g.Q.u.ConnectionId = id;
    RtlZeroMemory(g.Info, sizeof g.Info);
    s = Control(h, IOCTL_RH_QUERY_CONNECTION_PROPERTIES, &g.Q, sizeof g.Q, g.Info, sizeof g.Info);
    if (g.Stuck) return s;
    ZwClose(h);
    if (!NT_SUCCESS(s)) return s;
    n = o->PropertiesLength;
    if (n > sizeof g.Info - FIELD_OFFSET(RH_QUERY_CONNECTION_PROPERTIES_OUTPUT_BUFFER, ConnectionProperties) || n < sizeof d + 6) return STATUS_INVALID_BUFFER_SIZE;
    Put(L"Connection", REG_BINARY, o->ConnectionProperties, n);
    RtlCopyMemory(&d, o->ConnectionProperties, sizeof d);
    RtlCopyMemory(&addr, o->ConnectionProperties + sizeof d + 4, 2);                    // ULONG speed, USHORT address
    if (d.Tag != SERIAL_BUS_DESCRIPTOR || d.SerialBusType != SERIAL_BUS_I2C_DESCRIPTOR_TYPE || addr != AMP_ADDRESS) return STATUS_OBJECT_TYPE_MISMATCH;
    for (i = sizeof d + 6; i + sizeof bus <= n; i++)
        if (RtlCompareMemory(o->ConnectionProperties + i, bus, sizeof bus) == sizeof bus) return STATUS_SUCCESS;
    return STATUS_OBJECT_TYPE_MISMATCH;
}

static USHORT Rd(UCHAR reg)
{
    NTSTATUS s;
    if (g.Stuck) return 0;
    g.Out[0] = reg; g.Val[0] = g.Val[1] = 0; g.Io.Information = 0;
    SPB_TRANSFER_LIST_INIT(&g.Seq.List, 2);
    g.Seq.List.Transfers[0] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(SpbTransferDirectionToDevice, 0, g.Out, 1);
    (&g.Seq.List.Transfers[0])[1] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(SpbTransferDirectionFromDevice, 0, g.Val, 2);
    s = Control(g.Amp, IOCTL_SPB_EXECUTE_SEQUENCE, &g.Seq, sizeof g.Seq, NULL, 0);
    if (NT_SUCCESS(s) && g.Io.Information != 3) s = STATUS_DEVICE_DATA_ERROR;
    if (!NT_SUCCESS(s)) { if (NT_SUCCESS(g.AmpStatus)) g.AmpStatus = s; return 0; }
    return (USHORT)(g.Val[0] << 8 | g.Val[1]);
}
static void Wr(UCHAR reg, USHORT v)
{
    NTSTATUS s;
    if (g.Stuck) return;
    g.Out[0] = reg; g.Out[1] = (UCHAR)(v >> 8); g.Out[2] = (UCHAR)v; g.Io.Information = 0;
    s = Control(g.Amp, 0, g.Out, 3, NULL, 0);
    if (NT_SUCCESS(s) && g.Io.Information != 3) s = STATUS_DEVICE_DATA_ERROR;
    if (!NT_SUCCESS(s) && NT_SUCCESS(g.AmpStatus)) g.AmpStatus = s;
}
static void Field(USHORT f, USHORT v)           // f = 0xRRPL: register, position, length - 1; nothing is written after a failed read
{
    UCHAR reg = (UCHAR)(f >> 8); ULONG pos = f >> 4 & 15, mask = ((2u << (f & 15)) - 1) << pos; USHORT old, n;
    old = Rd(reg);
    if (!NT_SUCCESS(g.AmpStatus)) return;
    n = (USHORT)((old & ~mask) | ((ULONG)v << pos & mask));
    if (n != old) Wr(reg, n);
}

#define F_PWDN     0x0000
#define F_AMPE     0x0030
#define F_DCA      0x0040
#define F_MANSCONF 0x0120
#define F_AUDFS    0x0203
#define F_AMPGAIN  0x5257
static const USHORT Init[][2] = {               // revision 0x1a78
    { 0x01, 0x2E18 }, { 0x02, 0x0628 }, { 0x04, 0x0241 }, { 0x52, 0x587C }, { 0x61, 0x0183 }, { 0x63, 0x055A }, { 0x65, 0x0542 },
    { 0x70, 0xB7FF }, { 0x71, 0x303E }, { 0x83, 0x009A }, { 0x84, 0x0211 }, { 0x8C, 0x0210 }, { 0xCE, 0x2202 }, { 0xD5, 0x0000 } };
static const USHORT Fields[][2] = {             // speaker device (32 fields), 48 kHz, music profile (7 fields)
    { 0x20C3, 2 }, { 0x2144, 0x1F }, { 0x2224, 0x17 }, { 0x2013, 1 }, { 0x2330, 1 }, { 0x2340, 1 }, { 0x2603, 0 }, { 0x2643, 1 }, { 0x2300, 1 }, { 0x2310, 0 },
    { 0x26C3, 0 }, { 0x2703, 1 }, { 0x6802, 1 }, { 0x6831, 1 }, { 0x6851, 2 }, { 0x8790, 0 }, { 0x70F0, 1 }, { 0x0401, 1 }, { 0x70E0, 0 }, { 0x7003, 0xA },
    { 0x5F63, 4 }, { 0x5F23, 0xF }, { 0x7444, 9 }, { 0x7584, 0xD }, { 0x7695, 0x3F }, { 0x6A02, 7 }, { 0x6305, 0x1A }, { 0x6365, 1 }, { 0x6505, 1 }, { 0x6565, 1 },
    { 0x6105, 3 }, { 0x6165, 0x2C }, { F_AUDFS, 8 }, { 0x0255, 0x31 }, { F_DCA, 1 }, { 0x64E1, 0 }, { 0x60E1, 0 }, { 0x62E1, 0 }, { 0xB190, 0 }, { 0x5F63, 4 } };
static const USHORT Expect[][2] = {             // read from the working amplifier in Linux; 0x52 with our gain
    { 0x02, 0x0628 }, { 0x20, 0x2883 }, { 0x21, 0xC1F0 }, { 0x22, 0x045C }, { 0x23, 0x0019 }, { 0x26, 0x0010 }, { 0x27, 0x0001 }, { 0x70, 0xB7FA },
    { 0x52, (0x587C & ~0x1FE0) | AMP_GAIN << 5 } };

static void Dump(PCWSTR name)                   // register << 24 | 00 ok, FF error << 16 | value
{
    static const UCHAR r[] = { 0x03, 0x00, 0x01, 0x02, 0x10, 0x11, 0x13, 0x14, 0x20, 0x21, 0x22, 0x23, 0x52, 0x6E, 0x70 };
    ULONG v[RTL_NUMBER_OF(r)], i; NTSTATUS keep = g.AmpStatus;
    for (i = 0; i < RTL_NUMBER_OF(r); i++) { g.AmpStatus = STATUS_SUCCESS; v[i] = Rd(r[i]); v[i] |= (ULONG)r[i] << 24 | (NT_SUCCESS(g.AmpStatus) && !g.Stuck ? 0 : 0x00FF0000); }
    g.AmpStatus = keep;
    Put(name, REG_BINARY, v, sizeof v);
}
static void AmpOff(void)
{
    ULONG k; USHORT v;
    for (k = 0; k < 3 && !g.Stuck; k++) {
        g.AmpStatus = STATUS_SUCCESS; Field(F_AMPE, 0); Field(F_PWDN, 1);
        v = Rd(0x00);
        if (NT_SUCCESS(g.AmpStatus) && (v & 9) == 1) break;
        Wr(0x00, 0x0201);                       // the whole register, in case reading does not work
    }
    PutU(L"AmpOffTries", k);
}

// Needs a running bit clock. The output stage is enabled only if every setting reads back as expected.
static BOOLEAN AmpOn(void)
{
    ULONG i; USHORT v, bad = 0;
    g.AmpStatus = STATUS_SUCCESS; g.AmpTouched = TRUE;
    Wr(0x00, 0x0002); Sleep(2);                 // chip reset
    Wr(0x0F, 0x5A6B); v = Rd(0xFB); Wr(0xA0, v ^ 0x5A); Wr(0x0F, 0x5A6B); Field(0xA107, 0x5A);      // register keys
    for (i = 0; i < RTL_NUMBER_OF(Init) && NT_SUCCESS(g.AmpStatus); i++) Wr((UCHAR)Init[i][0], Init[i][1]);
    for (i = 0; i < RTL_NUMBER_OF(Fields) && NT_SUCCESS(g.AmpStatus); i++) Field(Fields[i][0], Fields[i][1]);
    Field(F_DCA, 0); Field(F_AMPGAIN, AMP_GAIN);
    for (i = 0; i < RTL_NUMBER_OF(Expect) && NT_SUCCESS(g.AmpStatus); i++) if (Rd((UCHAR)Expect[i][0]) != Expect[i][1]) bad = Expect[i][0];
    PutU(L"AmpStatus", (ULONG)g.AmpStatus); PutU(L"AmpMismatch", bad);
    if (!NT_SUCCESS(g.AmpStatus) || bad) return FALSE;
    Field(F_MANSCONF, 1); Field(F_PWDN, 0);
    for (i = 0; i < 50 && NT_SUCCESS(g.AmpStatus); i++) { if (Rd(0x10) & 0x40) break; Sleep(2); }   // CLKS: clocks stable
    PutU(L"AmpClockPolls", i);
    if (i == 50 || !NT_SUCCESS(g.AmpStatus)) return FALSE;
    Field(F_AMPE, 1);
    v = Rd(0x00);
    return NT_SUCCESS(g.AmpStatus) && (v & 9) == 8 && Rd(0x52) == Expect[RTL_NUMBER_OF(Expect) - 1][1];
}

static NTSTATUS FindAmp(void)
{
    LARGE_INTEGER id; NTSTATUS s; ULONG i; USHORT v;
    WCHAR path[] = RESOURCE_HUB_DEVICE_NAME_PREFIX L"0000000000000000"; PWCHAR e = path + RTL_NUMBER_OF(path) - 2;
    id.QuadPart = 0;
    s = FindConnection(&id);
    if (NT_SUCCESS(s)) s = CheckConnection(id);
    if (!NT_SUCCESS(s)) return s;
    for (i = 0; i < 16; i++) *e-- = L"0123456789abcdef"[(ULONGLONG)id.QuadPart >> 4 * i & 15];
    s = Open(path, &g.Amp);
    if (!NT_SUCCESS(s)) { g.Amp = NULL; return s; }
    v = Rd(0x03); PutU(L"ChipId", v);
    if (!NT_SUCCESS(g.AmpStatus)) return g.AmpStatus;
    return v == 0x1A78 ? STATUS_SUCCESS : STATUS_OBJECT_TYPE_MISMATCH;      // the settings are for this revision only
}

// Returns 100 when the ADSP has read the whole melody, otherwise 200 + the step that failed.
static ULONG Play(void)
{
    ULONG i, k; LONG r; NTSTATUS s; BOOLEAN dumped = FALSE;
    Stage(1); s = FindAmp(); PutU(L"AmpFindStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) return 201;
    Stage(2); s = Memory(); PutU(L"MemoryStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) return 202;
    Stage(3); r = g.Api.Open(&g.Cfg, &g.Handle); PutU(L"OpenResult", (ULONG)r);
    if (r || !g.Handle) { g.Handle = NULL; return 203; }
    if (!WaitFor(W_CONNECT, 5000)) return 203;
    for (i = 0; i < FIRST_INTENTS; i++) AddIntent(g.Handle, INTENT_SIZE);
    Stage(4); if (!Cmd(APR_SVC_CORE, CORE_GET_STATE, NULL, 0, CORE_STATE_RSP) || !g.Answer[0]) return 204;
    Stage(5); if (!Vote(0) || !Vote(1)) return 205;
    Stage(6); if (!PinsOn()) return 206;
    Stage(7); g.ClockOn = TRUE; if (!Clock(3072000)) return 207;
    Stage(8); if (!PortConfig()) return 208;
    Stage(9); g.PortOn = TRUE; if (!Port(AFE_PORT_START)) return 209;
    Stage(10); if (!MemMap()) return 210;
    Stage(11); if (!StreamOpen()) return 211;
    Stage(12); if (!DeviceOpen()) return 212;
    Stage(13); if (!Route()) return 213;
    Stage(14); if (!Format()) return 214;
    Stage(15);
    for (k = 1; ; k++) {                        // Linux sometimes needed a second try
        PutU(L"AmpTries", k);
        if (AmpOn()) break;
        Dump(L"AmpFailed"); AmpOff();
        if (k == 4 || g.Stuck || g.RemoteGone) return 215;
        Sleep(20);
    }
    Stage(16);                                  // from here on the ADSP reads our memory
    g.Start = KeQueryInterruptTime();
    while (g.Sent < QUEUED) if (!Write()) return 216;
    if (!StreamRun()) return 216;
    Stage(17);
    while (g.Done < PERIODS) {
        if (!WaitFor(W_BUFFER, 2000)) return 217;
        if (g.Sent < PERIODS && !Write()) return 217;
        if (!dumped && g.Done >= 2) { dumped = TRUE; Dump(L"AmpPlaying"); if (g.Stuck) return 217; }
    }
    WaitFor(W_TIME, 200);
    return 100;
}

// Everything back in reverse order. Without the ADSP the pin registers have no power, then they are left alone.
static void Undo(void)
{
    ULONG i; BOOLEAN unused = !g.RemoteGone;    // the ADSP no longer uses our memory
    Stage(20); if (g.AmpTouched) { AmpOff(); Dump(L"AmpOff"); }
    Stage(21); if (g.StreamOpen && !CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_CLOSE, NULL, 0, 0)) unused = FALSE;
    Stage(22); if (g.CoppOpen) CmdPort(APR_SVC_ADM, PORT_SPEAKER, g.Copp, ADM_CLOSE, NULL, 0, 0);
    Stage(23); if (g.Mapped && (!unused || !g.MapHandle || !Cmd(APR_SVC_ASM, ASM_MEM_UNMAP, &g.MapHandle, sizeof g.MapHandle, 0))) unused = FALSE;
    Stage(24); if (g.PortOn) Port(AFE_PORT_STOP);
    Stage(25); if (g.ClockOn) Clock(0);
    Stage(26);
    if (g.PinsSet && !g.RemoteGone) for (i = 0; i < 4; i++) WRITE_REGISTER_ULONG((volatile ULONG *)(g.Pins + i * LPI_PIN_STEP), g.OldPin[i]);
    if (g.PinsSet && !g.RemoteGone) (void)READ_REGISTER_ULONG((volatile ULONG *)g.Pins);    // the writes must arrive before the power goes
    if (g.Pins) MmUnmapIoSpace((PVOID)g.Pins, 4 * LPI_PIN_STEP);
    Stage(27);
    for (i = 2; i--;) if (g.Voted[i]) { ULONG v[2] = { 3 + i, 0 }; v[1] = g.Vote[i]; Cmd(APR_SVC_AFE, AFE_DEVOTE, v, sizeof v, 0); }
    if (g.Amp && !g.Stuck) ZwClose(g.Amp);
    Stage(28); if (unused && !MemoryFree()) unused = FALSE;
    PutU(L"MemoryKept", !unused);               // 1: memory, mapping and power stay until the restart, because the ADSP might still read
}

static void Run(void *ctx)
{
    ULONG r;
    UNREFERENCED_PARAMETER(ctx);
    r = Play(); PutU(L"PlayResult", r);
    Undo();
    PutU(L"BuffersSent", g.Sent); PutU(L"BuffersDone", g.Done); PutU(L"WriteError", g.WriteError); Put(L"DoneMs", REG_BINARY, g.DoneMs, sizeof g.DoneMs);
    PutU(L"RxCount", g.RxCount); PutU(L"TxAbort", (ULONG)g.TxAbort); PutU(L"Dropped", (ULONG)g.Dropped); PutU(L"RemoteGone", (ULONG)g.RemoteGone); PutU(L"I2cStuck", (ULONG)g.Stuck);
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

static NTSTATUS Query(const GUID *cls, const GUID *api, USHORT size, USHORT version, INTERFACE *out)
{
    PWSTR list = NULL; UNICODE_STRING name; PFILE_OBJECT fo; PDEVICE_OBJECT dev; KEVENT ev; IO_STATUS_BLOCK io; PIRP irp; PIO_STACK_LOCATION sp;
    NTSTATUS s = IoGetDeviceInterfaces(cls, NULL, 0, &list);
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
    sp->Parameters.QueryInterface.InterfaceType = api;
    sp->Parameters.QueryInterface.Size = size;
    sp->Parameters.QueryInterface.Version = version;
    sp->Parameters.QueryInterface.Interface = out;
    sp->Parameters.QueryInterface.InterfaceSpecificData = NULL;
    s = IoCallDriver(dev, irp);
    if (s == STATUS_PENDING) { KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL); s = io.Status; }
    if (NT_SUCCESS(s) && out->Size != size) s = STATUS_REVISION_MISMATCH;
    if (!NT_SUCCESS(s)) ObDereferenceObject(fo);    // on success the reference is kept, the other driver must stay
    return s;
}
static NTSTATUS FindGlink(void)
{
    void **f; ULONG i; NTSTATUS s = Query(&GLINK_DEVICE, &GLINK_API, GLINK_API_SIZE, GLINK_API_VERSION, &g.Api.Hdr);
    if (NT_SUCCESS(s)) for (f = &g.Api.LinkRegister, i = 0; i < (GLINK_API_SIZE - sizeof(INTERFACE)) / sizeof(void *); i++) {
        LONGLONG d = (LONGLONG)((ULONG_PTR)f[i] - (ULONG_PTR)g.Api.Open);       // all functions live in one small driver
        if (!f[i] || d > 0x40000 || d < -0x40000) s = STATUS_REVISION_MISMATCH;
    }
    return s;
}
static NTSTATUS FindSmmu(void)
{
    ULONG i; NTSTATUS s = Query(&SMMU_DEVICE, &SMMU_API, SMMU_API_SIZE, SMMU_API_VERSION, &g.Smmu.Hdr);
    if (NT_SUCCESS(s)) for (i = 0; i < RTL_NUMBER_OF(SmmuLayout); i++)
        if ((LONGLONG)(*(ULONG_PTR *)((UCHAR *)&g.Smmu + SmmuLayout[i].Offset) - (ULONG_PTR)g.Smmu.GetBanks) != SmmuLayout[i].Distance) s = STATUS_REVISION_MISMATCH;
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
    PutU(L"PlayResult", 0); Stage(0);
    s = FindGlink();
    PutU(L"GlinkStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) goto fail;
    s = FindSmmu();
    PutU(L"SmmuStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) goto fail;
    g.Cfg.Transport = "SMEM"; g.Cfg.RemoteSs = "lpass"; g.Cfg.Name = "apr_audio_svc"; g.Cfg.Priv = &g;
    g.Cfg.Rx = OnRx; g.Cfg.TxDone = OnTxDone; g.Cfg.State = OnState; g.Cfg.RxIntentReq = OnRxIntentReq;
    g.Cfg.RxAbort = OnRxAbort; g.Cfg.TxAbort = OnTxAbort; g.Cfg.IntentTimeoutMs = 2000;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    s = PsCreateSystemThread(&th, THREAD_ALL_ACCESS, &oa, NULL, NULL, Run, NULL);
    if (!NT_SUCCESS(s)) goto fail;
    ZwClose(th);
    t.QuadPart = -28 * 10000000LL;
    KeWaitForSingleObject(&g.Finished, Executive, KernelMode, FALSE, &t);
    return STATUS_SUCCESS;
fail:
    ZwClose(g.Key); g.Key = NULL;
    return s;
}
