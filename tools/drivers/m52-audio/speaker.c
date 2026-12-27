// SPDX-License-Identifier: BSD-2-Clause
// Hardware part of the M52 audio driver: ADSP (APR over GLINK), system MMU, audio pins, TFA9878 amplifier; the microphones are in mic.c,
// the earpiece in ear.c. One thread does everything. It takes 10 ms steps from the Windows audio rings, mixes them to mono and hands them to the
// ADSP from buffers of its own, so the ADSP never reads memory that Windows can free. Recorded buffers are copied the other way. Speaker values
// and order are those of the tested m52melody driver, microphone values those of m52mic, earpiece values those of m52ear, see README.md.
// Memory, ADSP channel and votes are shared: switched on with the first of speaker, microphones and earpiece, off with the last.
#include <ntifs.h>
#include <reshub.h>
#include <spb.h>
#include "speaker.h"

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
#define APR_SVC_MVM      9                      // voice services, voice.c
#define APR_SVC_CVS      10
#define APR_SVC_CVP      11
#define APR_BASIC_RSP    0x000110E8
#define APR_RSP_ACCEPTED 0x000100BE                  // "taken, working on it": the voice services send it before the real answer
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
#define MIC_SESSION      2                      // MultiMedia2, as in Linux
#define MIC_PORT         (MIC_SESSION << 8 | 1)
#define EAR_SESSION      3                      // MultiMedia3: its own playback session, the speaker keeps session 1
#define EAR_PORT         (EAR_SESSION << 8 | 1)
#define PORT_SPEAKER     0x1016                 // QUINARY_MI2S_RX

// Loudness. The amplifier gain field is linear. 195 is the normal value, the Linux port uses it too, also without speaker protection.
// Do not go above it. Up to 1.0.2 it was 48 (12 dB lower).
#define AMP_GAIN 195

// Queue to the ADSP. The clock of the steps follows the ADSP: it is slowed down or sped up slightly to keep TARGET buffers waiting.
#define MONO      (SPK_FRAMES * 2)              // bytes of one step for the ADSP
#define SLOT      1024                          // distance of the buffers
#define SLOTS     16
#define TARGET    6
#define MAX_QUEUE 12
#define STEP_TIME 100000                        // 10 ms in 100 ns
#define GUARD     0x10000                       // silent pages before and after, mapped for the system MMU but never given to the ADSP
#define SOUND_SIZE (SLOT * SLOTS)
#define MIC_PERIOD (2 * SPK_STEP)               // one recorded buffer: 20 ms, stereo, as tested in m52mic
#define MIC_SLOT   4096
#define MIC_SLOTS  8
#define MIC_SIZE   (MIC_SLOT * MIC_SLOTS)
#define MIC_AT     (GUARD + SOUND_SIZE)         // recorded buffers follow the sound buffers
#define EAR_SLOT   2048                         // earpiece: one step in stereo (SPK_STEP), the port takes 2 channels
#define EAR_SLOTS  16
#define EAR_SIZE   (EAR_SLOT * EAR_SLOTS)
#define EAR_AT     (MIC_AT + MIC_SIZE)          // earpiece buffers follow the recorded buffers
#define NS_SIZE    8192                          // 1.5.0: voice topologies for the ADSP, only while they are registered (ns.c)
#define NS_AT      (EAR_AT + EAR_SIZE)
#define TOTAL_SIZE (SOUND_SIZE + MIC_SIZE + EAR_SIZE + NS_SIZE + 2 * GUARD)
C_ASSERT(MONO <= SLOT && MAX_QUEUE < SLOTS && SOUND_SIZE % 4096 == 0 && MIC_PERIOD <= MIC_SLOT && SPK_STEP <= EAR_SLOT && MAX_QUEUE < EAR_SLOTS && EAR_SIZE % 4096 == 0);
#define SECOND    10000000ULL
#define START_DELAY 40                          // 1.5.1: hands off the hardware for so many seconds after the start of Windows (180 before); value StartDelay, 0 = no pause
#define STARTING  (180 * SECOND)                // 1.5.1: a failure before this is not counted: the ADSP, I2C or the codec supply may still be on their way
#define IDLE_OFF  (2 * SECOND)
#define RETRY     (10 * SECOND)
#define MAX_FAILS 3

// Audio pins 6-9 (clock, word select, data 0, data 1): function 2 (i2s1), drive 4 mA, no pull, output enable, as in the Linux port.
#define LPI_PINS_PHYS 0x033C6000
#define LPI_PIN_STEP  0x1000
#define LPI_PIN_CFG   0x248                     // bits 1:0 pull, 5:2 function, 8:6 drive / 2 - 1, 9 output enable
#define LPI_PIN_MASK  0x3FF

#define INTENT_SIZE 1024
#define FIRST_INTENTS 8
#define MAX_INTENTS 32                          // also the size of the receive ring, so it cannot overflow
#define MAX_CMDS 64
#define AMP_ADDRESS 0x34

static struct {
    GLINK_DDI Api;
    GLINK_OPEN Cfg;
    void *Handle;
    KSPIN_LOCK Lock;
    KEVENT Work;
    struct { void *Ptr; SIZE_T Size; } Ring[MAX_INTENTS];
    ULONG Head, Tail;
    volatile LONG Intents, Connected, RemoteGone, LocalGone, TxDone, TxAbort, Dropped;
    struct { APR_HDR H; ULONG P[32]; } Tx[MAX_CMDS];    // GLINK may read a slot until tx done; commands are sent one by one, so it is free long before it is used again
    struct { APR_HDR H; ULONG P[400]; } Big; BOOLEAN BigLost;      // 1.5.0: a command larger than a slot (voice calibration); lost: no answer, GLINK may still read it
    struct { ULONG Opcode, SendResult, AnswerOpcode, Answer[2]; } Log[MAX_CMDS];
    ULONG Cmds, RxCount, WaitToken, AnswerOpcode, Answer[2]; USHORT AnswerPort;
    struct { APR_HDR H; ULONG P[8]; } Wr[SLOTS];        // sound buffers handed over
    ULONG Sent, Done, WriteError, Serial; ULONGLONG LastDone;
    // control
    KSPIN_LOCK StreamLock; SPK_STREAM *Stream, *MicStream, *EarStream; PEX_TIMER Timer; KEVENT Settled, MicSettled, EarSettled, Asleep; KMUTEX Setup;
    volatile LONG Want, MicWant, EarWant, Sleep; volatile ULONGLONG WantOff, MicWantOff, EarWantOff;
    BOOLEAN Thread, On, Broken, Blocked, Guarded, Proven; ULONG Fails; ULONGLONG RetryAt; LARGE_INTEGER Connection;
    BOOLEAN BaseOn, MicOn, MicBlocked, MicGuarded, MicProven, SpkKept, MicKept, NsKept; ULONG MicFails; ULONGLONG MicRetryAt;
    BOOLEAN EarOn, EarBlocked, EarGuarded, EarProven, EarKept; ULONG EarFails; ULONGLONG EarRetryAt;
    BOOLEAN VoiceOn, VoiceCall; ULONG VoiceSim, VoiceFails;   /* 1.4.2: VoiceSim 1 or 2 */ ULONGLONG VoiceRetryAt, VoicePollAt, VoiceOffAt;   // 1.3.0: voice of a modem call
    ULONG Accepted;                             // 1.3.1: "accepted" packets skipped while waiting for an answer
    BOOLEAN VoiceMute;                          // 1.3.2: microphone of the call muted (Parameters\VoiceMute)
    BOOLEAN VoiceSpeaker; ULONG VoiceVolEar, VoiceVolSpk, VoiceRouteChanges;
    ULONG VoiceBridge; BOOLEAN BridgeFailed;    // 1.4.0: Parameters\VoiceBridge 0/1/2; the bridge was refused in this call (tried again when the value changes)  // 1.3.3: loud speaker wanted (VoiceSpeaker), volume levels 0..10 (VoiceVolumeEar/VoiceVolumeSpeaker)
    LONG Level; short Last;                             // filtered queue length * 256; last sample, for fading out
    struct { ULONG Steps, Empty, Late, Skipped, MinQueue, MaxQueue, MaxGapMs; } Stat;
    HANDLE Key, Param;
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
    ULONGLONG StartAt; ULONG EarlyFails; BOOLEAN WasOn;     // 1.5.1
    NTSTATUS AmpStatus;                         // first I2C error since it was cleared
    RH_QUERY_CONNECTION_PROPERTIES_INPUT_BUFFER Q;
    __declspec(align(8)) UCHAR Info[512];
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
static void Flush(void) { if (g.Key && !g.Proven) ZwFlushKey(g.Key); }
static void Stage(ULONG s)                      // on disk until the hardware has worked once since the start, so the last stage survives a crash
{
    PutU(L"Stage", s); Flush();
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

static void MicDone(const APR_HDR *hd, const ULONG *w);
static void EarDone(const APR_HDR *hd, const ULONG *w);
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
            if (hl >= sizeof hd && hl <= n && hd.SrcDomain == APR_DOMAIN_ADSP && g.WaitToken && hd.Token == g.WaitToken && hd.Opcode == APR_RSP_ACCEPTED) {
                g.Accepted++;                                                // not the answer: keep waiting (Linux q6voice ignores it too)
            } else if (hl >= sizeof hd && hl <= n && hd.SrcDomain == APR_DOMAIN_ADSP && g.WaitToken && hd.Token == g.WaitToken) {
                g.WaitToken = 0; g.AnswerOpcode = hd.Opcode; g.AnswerPort = hd.SrcPort; g.Answer[0] = g.Answer[1] = 0;
                RtlCopyMemory(g.Answer, (UCHAR *)p + hl, min(n - hl, sizeof g.Answer));
            } else if (hl >= sizeof hd && hl <= n && hd.SrcDomain == APR_DOMAIN_ADSP && hd.SrcSvc == APR_SVC_ASM) {
                ULONG w[6] = { 0 };
                RtlCopyMemory(w, (UCHAR *)p + hl, min(n - hl, sizeof w));
                if (hd.SrcPort == MIC_PORT) MicDone(&hd, w);
                else if (hd.SrcPort == EAR_PORT) EarDone(&hd, w);
                else if (hd.Opcode == ASM_WRITE_DONE) {                      // address, map handle, status; in the order they were sent
                    ULONG k = g.Done % SLOTS;
                    if (g.Done != g.Sent && hd.Token == g.Wr[k].H.Token && w[0] == g.Wr[k].P[0] && w[1] == ADSP_SID && !w[3]) {
                        ULONGLONG now = KeQueryInterruptTime(); ULONG ms = (ULONG)((now - g.LastDone) / 10000);
                        if (ms > g.Stat.MaxGapMs) g.Stat.MaxGapMs = ms;
                        g.LastDone = now; g.Done++;
                    } else if (!g.WriteError) g.WriteError = w[3] ? w[3] : 0xFFFF;
                } else if (hd.Opcode == APR_BASIC_RSP && w[0] == ASM_WRITE && w[1] && !g.WriteError) g.WriteError = w[1];
            }
        }
        g.Api.RxDone(g.Handle, p, !g.RemoteGone);
    }
}

enum { W_CONNECT, W_ANSWER, W_PLAYED };
static BOOLEAN WaitFor(ULONG what, ULONG ms)
{
    ULONGLONG end = KeQueryInterruptTime() + ms * 10000ULL;
    for (;;) {
        ULONGLONG now; LARGE_INTEGER t;
        Drain();
        if (what == W_CONNECT && g.Connected) return TRUE;
        if (what == W_ANSWER && !g.WaitToken) return TRUE;
        if (what == W_PLAYED && (g.Done == g.Sent || g.WriteError)) return !g.WriteError;
        now = KeQueryInterruptTime();
        if (now >= end || g.RemoteGone) return FALSE;
        t.QuadPart = -(LONGLONG)(end - now);
        KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, &t);
    }
}
static void Pause(ULONG ms) { LARGE_INTEGER t; t.QuadPart = -(LONGLONG)ms * 10000; KeDelayExecutionThread(KernelMode, FALSE, &t); }

// Sends one command and waits for its answer. TRUE: the ADSP answered with "rsp", or with a plain result without error if rsp is 0.
static BOOLEAN CmdPort(UCHAR svc, USHORT src, USHORT dst, ULONG opcode, const void *data, ULONG size, ULONG rsp)
{
    ULONG i = g.Cmds % MAX_CMDS; APR_HDR *h; BOOLEAN ok = FALSE;    // a ring: speaker and microphones may stay on for long; the log keeps the last 64
    BOOLEAN big = size > sizeof g.Tx[0].P;
    g.AnswerOpcode = g.Answer[0] = g.Answer[1] = 0;                 // nothing from an earlier command, also if this one is not sent
    if (g.RemoteGone || size > sizeof g.Big.P || (big && g.BigLost)) return FALSE;
    g.Cmds++; h = big ? &g.Big.H : &g.Tx[i].H;
    if (size) RtlCopyMemory(h + 1, data, size);
    h->Field = APR_SEQ_CMD; h->Size = (USHORT)(sizeof *h + size);
    h->SrcSvc = h->DstSvc = svc; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = src; h->DstPort = dst; h->Token = 0x4d400000 + (++g.Serial & 0xFFFFF); h->Opcode = opcode;
    g.AnswerOpcode = g.Answer[0] = g.Answer[1] = 0; g.AnswerPort = 0; g.WaitToken = h->Token;
    g.Log[i].Opcode = opcode;
    g.Log[i].SendResult = (ULONG)g.Api.Tx(g.Handle, h, h, h->Size, GLINK_TX_REQ_INTENT);
    if (!g.Log[i].SendResult && WaitFor(W_ANSWER, 3000))
        ok = rsp ? g.AnswerOpcode == rsp : g.AnswerOpcode == APR_BASIC_RSP && g.Answer[0] == opcode && !g.Answer[1];
    g.WaitToken = 0;
    if (big && !g.AnswerOpcode) g.BigLost = TRUE;
    g.Log[i].AnswerOpcode = g.AnswerOpcode; g.Log[i].Answer[0] = g.Answer[0]; g.Log[i].Answer[1] = g.Answer[1];
    if (!ok || !g.Proven) Put(L"Commands", REG_BINARY, g.Log, min(g.Cmds, MAX_CMDS) * sizeof g.Log[0]);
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
static BOOLEAN Write(const short *mono)         // hands over one step (NULL = silence), does not wait
{
    ULONG i = g.Sent % SLOTS, *p = g.Wr[i].P; APR_HDR *h = &g.Wr[i].H; short *to = g.Sound + (GUARD + i * SLOT) / 2;
    if (mono) RtlCopyMemory(to, mono, MONO); else RtlZeroMemory(to, MONO);
    __dsb(_ARM64_BARRIER_SY);
    h->Field = APR_SEQ_CMD; h->Size = sizeof g.Wr[0]; h->SrcSvc = h->DstSvc = APR_SVC_ASM; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = h->DstPort = STREAM_PORT; h->Token = 0x4d360000 | (g.Sent & 0xFFFF); h->Opcode = ASM_WRITE;
    p[0] = g.Address + GUARD + i * SLOT; p[1] = ADSP_SID; p[2] = g.MapHandle; p[3] = MONO; p[4] = g.Sent; p[5] = p[6] = p[7] = 0;
    g.Sent++;
    if (!g.Api.Tx(g.Handle, h, h, h->Size, GLINK_TX_REQ_INTENT)) return TRUE;
    if (!g.WriteError) g.WriteError = 0xFFFE;
    return FALSE;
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

// The pages are allocated once and kept. The mapping exists only while the hardware is on.
static NTSTATUS Memory(void)
{
    PHYSICAL_ADDRESS lo, hi, a; LONG r; ULONGLONG at;
    lo.QuadPart = 0; hi.QuadPart = 0x400000000; a.QuadPart = 0;
    if (g.Smmu.IsIommu()) return STATUS_NOT_SUPPORTED;
    r = g.Smmu.GetBanks(g.Smmu.Hdr.Context, SMMU_CLIENT, &g.Banks);
    if (r || !g.Banks.Count || g.Banks.Count > 12 || g.Banks.E[0].Bank != SMMU_BANK || !g.Banks.E[0].Handle) return STATUS_NOT_FOUND;
    // same allocation as qcadcm7280.sys: whole size required, contiguous if possible, write combined
    if (!g.Mdl) g.Mdl = MmAllocatePagesForMdlEx(lo, hi, a, TOTAL_SIZE, MmWriteCombined, MM_ALLOCATE_FULLY_REQUIRED | MM_ALLOCATE_PREFER_CONTIGUOUS);
    if (!g.Mdl) return STATUS_INSUFFICIENT_RESOURCES;
    if (!g.Sound) g.Sound = MmMapLockedPagesSpecifyCache(g.Mdl, KernelMode, MmWriteCombined, NULL, FALSE, HighPagePriority | MdlMappingNoExecute);
    if (!g.Sound) return STATUS_INSUFFICIENT_RESOURCES;
    RtlZeroMemory(g.Sound, TOTAL_SIZE);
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
    if (g.Global && g.Bank && !CheckStream(L"SmmuAfter") && g.Proven) Put(L"SmmuFault", REG_DWORD, &g.Cmds, sizeof g.Cmds);
    if (g.Global) MmUnmapIoSpace((PVOID)g.Global, 0x1000);
    if (g.Bank) MmUnmapIoSpace((PVOID)g.Bank, 0x1000);
    g.Global = g.Bank = NULL;
    if (g.Backed && g.Smmu.Unback(g.Range)) return FALSE;
    g.Backed = FALSE;
    if (g.Range && g.Smmu.Unreserve(g.Range)) return FALSE;
    g.Range = NULL;
    if (g.Active && g.Smmu.Deactivate(g.Assoc)) return FALSE;
    g.Active = FALSE;
    if (g.Assoc && g.Smmu.Deassoc(g.Assoc)) return FALSE;
    g.Assoc = NULL;
    if (g.Space && g.Smmu.Free(g.Space)) return FALSE;
    g.Space = NULL;
    if (g.Powered) g.Smmu.Power(g.Smmu.Hdr.Context, FALSE, SMMU_CLIENT);
    g.Powered = FALSE;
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
    Flush();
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
    Wr(0x00, 0x0002); Pause(2);                 // chip reset
    Wr(0x0F, 0x5A6B); v = Rd(0xFB); Wr(0xA0, v ^ 0x5A); Wr(0x0F, 0x5A6B); Field(0xA107, 0x5A);      // register keys
    for (i = 0; i < RTL_NUMBER_OF(Init) && NT_SUCCESS(g.AmpStatus); i++) Wr((UCHAR)Init[i][0], Init[i][1]);
    for (i = 0; i < RTL_NUMBER_OF(Fields) && NT_SUCCESS(g.AmpStatus); i++) Field(Fields[i][0], Fields[i][1]);
    Field(F_DCA, 0); Field(F_AMPGAIN, AMP_GAIN);
    for (i = 0; i < RTL_NUMBER_OF(Expect) && NT_SUCCESS(g.AmpStatus); i++) if (Rd((UCHAR)Expect[i][0]) != Expect[i][1]) bad = Expect[i][0];
    PutU(L"AmpStatus", (ULONG)g.AmpStatus); PutU(L"AmpMismatch", bad);
    if (!NT_SUCCESS(g.AmpStatus) || bad) return FALSE;
    Field(F_MANSCONF, 1); Field(F_PWDN, 0);
    for (i = 0; i < 50 && NT_SUCCESS(g.AmpStatus); i++) { if (Rd(0x10) & 0x40) break; Pause(2); }   // CLKS: clocks stable
    PutU(L"AmpClockPolls", i);
    if (i == 50 || !NT_SUCCESS(g.AmpStatus)) return FALSE;
    Field(F_AMPE, 1);
    v = Rd(0x00);
    return NT_SUCCESS(g.AmpStatus) && (v & 9) == 8 && Rd(0x52) == Expect[RTL_NUMBER_OF(Expect) - 1][1];
}

static NTSTATUS FindAmp(void)
{
    LARGE_INTEGER id = g.Connection; NTSTATUS s; ULONG i; USHORT v;
    WCHAR path[] = RESOURCE_HUB_DEVICE_NAME_PREFIX L"0000000000000000"; PWCHAR e = path + RTL_NUMBER_OF(path) - 2;
    g.AmpStatus = STATUS_SUCCESS;
    s = CheckConnection(id);
    if (!NT_SUCCESS(s)) return s;
    for (i = 0; i < 16; i++) *e-- = L"0123456789abcdef"[(ULONGLONG)id.QuadPart >> 4 * i & 15];
    s = Open(path, &g.Amp);
    if (!NT_SUCCESS(s)) { g.Amp = NULL; return s; }
    v = Rd(0x03); PutU(L"ChipId", v);
    s = !NT_SUCCESS(g.AmpStatus) ? g.AmpStatus : v == 0x1A78 ? STATUS_SUCCESS : STATUS_OBJECT_TYPE_MISMATCH;      // the settings are for this revision only
    if (!NT_SUCCESS(s) && !g.Stuck) { ZwClose(g.Amp); g.Amp = NULL; }       // the next try checks again
    return s;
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

// The part shared by speaker, microphones and earpiece: memory, ADSP channel, votes. 0 or the step that failed (2-5).
static ULONG BaseOn(void (*stage)(ULONG))
{
    ULONG i, k; NTSTATUS s;
    if (g.BaseOn) return 0;
    g.Cmds = 0;
    stage(2); s = g.Smmu.Hdr.Size ? STATUS_SUCCESS : FindSmmu();
    if (!NT_SUCCESS(s)) RtlZeroMemory(&g.Smmu, sizeof g.Smmu); else s = Memory();
    PutU(L"MemoryStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) return 2;
    stage(3);
    if (!g.Handle) {
        s = FindGlink(); PutU(L"GlinkStatus", (ULONG)s);
        if (!NT_SUCCESS(s)) return 3;
        k = (ULONG)g.Api.Open(&g.Cfg, &g.Handle); PutU(L"OpenResult", k);
        if (k || !g.Handle) { g.Handle = NULL; return 3; }
    }
    if (!WaitFor(W_CONNECT, 3000)) return 3;
    if (!g.Intents) for (i = 0; i < FIRST_INTENTS; i++) AddIntent(g.Handle, INTENT_SIZE);
    stage(4); if (!Cmd(APR_SVC_CORE, CORE_GET_STATE, NULL, 0, CORE_STATE_RSP) || !g.Answer[0]) return 4;
    stage(5); if (!Vote(0) || !Vote(1)) return 5;
    g.BaseOn = TRUE;
    return 0;
}
// Only when none of speaker, microphones and earpiece is on, also after a failed start. If the ADSP might still use the memory, buffer, mapping
// and power stay as they are and the hardware is not used again before a restart.
static void BaseOff(void)
{
    ULONG i; BOOLEAN unused = !g.RemoteGone && !g.SpkKept && !g.MicKept && !g.EarKept && !g.NsKept;
    for (i = 2; i--;) if (g.Voted[i]) { ULONG v[2] = { 3 + i, 0 }; v[1] = g.Vote[i]; Cmd(APR_SVC_AFE, AFE_DEVOTE, v, sizeof v, 0); }
    g.Voted[0] = g.Voted[1] = FALSE;
    if (unused && !MemoryFree()) unused = FALSE;
    if (!unused || g.RemoteGone || g.Stuck) g.Broken = TRUE;
    PutU(L"MemoryKept", !unused);
    g.BaseOn = FALSE;
}

// Switches the speaker on. 0 = playing silence, otherwise the step that failed.
static ULONG TurnOn(void)
{
    ULONG k, r; NTSTATUS s;
    g.Sent = g.Done = g.WriteError = g.MapHandle = 0; g.AmpTouched = FALSE; RtlZeroMemory(&g.Stat, sizeof g.Stat); g.Stat.MinQueue = ~0u;
    Stage(1); s = g.Amp ? STATUS_SUCCESS : FindAmp(); PutU(L"AmpFindStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) return 1;
    r = BaseOn(Stage); if (r) return r;
    Stage(6); if (!PinsOn()) return 6;
    Stage(7); g.ClockOn = TRUE; if (!Clock(3072000)) return 7;
    Stage(8); if (!PortConfig()) return 8;
    Stage(9); g.PortOn = TRUE; if (!Port(AFE_PORT_START)) return 9;
    Stage(10); if (!MemMap()) return 10;
    Stage(11); if (!StreamOpen()) return 11;
    Stage(12); if (!DeviceOpen()) return 12;
    Stage(13); if (!Route()) return 13;
    Stage(14); if (!Format()) return 14;
    Stage(15);
    for (k = 1; ; k++) {                        // Linux sometimes needed a second try
        if (AmpOn()) break;
        Dump(L"AmpFailed"); AmpOff();
        if (k == 4 || g.Stuck || g.RemoteGone) return 15;
        Pause(20);
    }
    Stage(16);                                  // from here on the ADSP reads our buffer
    g.LastDone = KeQueryInterruptTime();
    while (g.Sent < TARGET) if (!Write(NULL)) return 16;
    if (!StreamRun()) return 16;
    g.Level = TARGET * 256; g.On = TRUE;
    Stage(100);
    return 0;
}

// The speaker back in reverse order, also after a failed start. Without the ADSP the pin registers have no power, then they are left alone.
static void SpkOff(void)
{
    ULONG i; BOOLEAN unused = !g.RemoteGone;    // the ADSP no longer uses our buffer
    if (g.On && !g.WriteError && !g.Stuck) PutU(L"Played", WaitFor(W_PLAYED, 300));        // let the queue run empty, as in the test
    g.On = FALSE;
    if (g.AmpTouched) AmpOff();
    if (g.StreamOpen && !CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_CLOSE, NULL, 0, 0)) unused = FALSE;
    if (g.CoppOpen) CmdPort(APR_SVC_ADM, PORT_SPEAKER, g.Copp, ADM_CLOSE, NULL, 0, 0);
    if (g.Mapped && (!unused || !g.MapHandle || !Cmd(APR_SVC_ASM, ASM_MEM_UNMAP, &g.MapHandle, sizeof g.MapHandle, 0))) unused = FALSE;
    if (g.PortOn) Port(AFE_PORT_STOP);
    if (g.ClockOn) Clock(0);
    if (g.PinsSet && !g.RemoteGone) for (i = 0; i < 4; i++) WRITE_REGISTER_ULONG((volatile ULONG *)(g.Pins + i * LPI_PIN_STEP), g.OldPin[i]);
    if (g.PinsSet && !g.RemoteGone) (void)READ_REGISTER_ULONG((volatile ULONG *)g.Pins);    // the writes must arrive before the power goes
    if (g.Pins) MmUnmapIoSpace((PVOID)g.Pins, 4 * LPI_PIN_STEP);
    g.AmpTouched = g.StreamOpen = g.CoppOpen = g.PortOn = g.ClockOn = g.PinsSet = g.Mapped = FALSE; g.Pins = NULL;
    if (!unused) g.SpkKept = TRUE;
    if (g.Stuck) g.Broken = TRUE;
    PutU(L"WriteError", g.WriteError); Put(L"Statistics", REG_BINARY, &g.Stat, sizeof g.Stat);
}

#include "mic.c"
#include "ear.c"
static ULONG ParamValue(PCWSTR name);
#include "ns.c"
#include "voice.c"
#include "bridge.c"
static void MicOff(void) { if (g.VoiceOn || vc.Mvm) VoiceTurnOff(); MicTurnOff(); if (!g.EarOn) CoreOff(); if (!g.On && !g.EarOn) BaseOff(); }
static void EarOff(void) { if (g.VoiceOn || vc.Mvm) VoiceTurnOff(); EarTurnOff(); if (!g.MicOn) CoreOff(); if (!g.On && !g.MicOn) BaseOff(); }
// 1.3.3: a voice path on the loud speaker goes off before the speaker port stops
static void TurnOff(void) { if (vc.Speaker && (g.VoiceOn || vc.Mvm)) VoiceTurnOff(); SpkOff(); if (!g.MicOn && !g.EarOn) BaseOff(); }

// Takes one step from the Windows ring, mixes it to mono and passes it on. Without a running stream the ADSP gets silence.
static void SpkStep(ULONGLONG at)
{
    short mono[SPK_FRAMES]; KIRQL q; SPK_STREAM *s; ULONG i, queue; BOOLEAN sound = FALSE;
    KeAcquireSpinLock(&g.StreamLock, &q);
    s = g.Stream;
    if (s && s->Running) {
        const short *in = (const short *)s->Buf; ULONG at2 = (ULONG)(s->Pos % s->Size) / 2, end = s->Size / 2;
        if (s->Packet && s->Pos && !(s->Pos % s->Packet)) for (i = 0; i < SPK_EVENTS; i++) if (s->Event[i]) KeSetEvent(s->Event[i], IO_NO_INCREMENT, FALSE);
        for (i = 0; i < SPK_FRAMES; i++) { mono[i] = (short)((in[at2] + in[at2 + 1]) / 2); at2 += 2; if (at2 == end) at2 = 0; }    // a ring of whole pages ends inside a step
        if (s->FadeIn) for (i = 0; i < SPK_FRAMES; i++) mono[i] = (short)(mono[i] * (LONG)i / SPK_FRAMES);
        s->FadeIn = FALSE; s->Pos += SPK_STEP; s->Tick = at; s->Ticked = TRUE; sound = TRUE;
    }
    KeReleaseSpinLock(&g.StreamLock, q);
    if (!sound) for (i = 0; i < SPK_FRAMES; i++) mono[i] = (short)(g.Last * (LONG)(SPK_FRAMES - 1 - i) / SPK_FRAMES);    // no click when a stream stops
    g.Last = mono[SPK_FRAMES - 1];
    if (!g.On) return;
    queue = g.Sent - g.Done; g.Stat.Steps++;
    if (queue < g.Stat.MinQueue) g.Stat.MinQueue = queue;
    if (queue > g.Stat.MaxQueue) g.Stat.MaxQueue = queue;
    if (!queue) { g.Stat.Empty++; for (i = 1; i < TARGET; i++) if (!Write(NULL)) return; g.Level = TARGET * 256; }
    if (queue >= MAX_QUEUE) { g.Stat.Skipped++; return; }
    Write(mono);
    g.Level += ((LONG)(g.Sent - g.Done) * 256 - g.Level) / 16;
}
static void Step(ULONGLONG at) { SpkStep(at); EarStep(at); }
static ULONG StepTime(void)                     // one buffer too many: 0.2 % slower, at most 1 %; the speaker queue leads, else the earpiece queue
{
    LONG d = g.On ? (g.Level - TARGET * 256) * 200 / 256 : g.EarOn ? (ep.Level - TARGET * 256) * 200 / 256 : 0;
    return STEP_TIME + (d > 1000 ? 1000 : d < -1000 ? -1000 : d);
}

// Remembered on disk while the hardware is switched on for the first time since the start. If the phone crashes then, the next start leaves it alone.
static void SetGuard(ULONG v, BOOLEAN flush)
{
    UNICODE_STRING n;
    RtlInitUnicodeString(&n, L"Guard");
    ZwSetValueKey(g.Param, &n, 0, REG_DWORD, &v, sizeof v);
    if (flush) ZwFlushKey(g.Param);
    g.Guarded = v != 0;
}
static void SetMicGuard(ULONG v, BOOLEAN flush)     // the same for the microphones, value MicGuard
{
    UNICODE_STRING n;
    RtlInitUnicodeString(&n, L"MicGuard");
    ZwSetValueKey(g.Param, &n, 0, REG_DWORD, &v, sizeof v);
    if (flush) ZwFlushKey(g.Param);
    g.MicGuarded = v != 0;
}
static void SetEarGuard(ULONG v, BOOLEAN flush)     // the same for the earpiece, value EarGuard
{
    UNICODE_STRING n;
    RtlInitUnicodeString(&n, L"EarGuard");
    ZwSetValueKey(g.Param, &n, 0, REG_DWORD, &v, sizeof v);
    if (flush) ZwFlushKey(g.Param);
    g.EarGuarded = v != 0;
}
static ULONGLONG Later(ULONGLONG a, ULONGLONG b) { return a > b ? a : b; }
static BOOLEAN MicNeeded(void) { return g.MicWant || g.VoiceCall; }
static BOOLEAN EarNeeded(void) { return g.EarWant || g.VoiceCall; }
static BOOLEAN SpkNeeded(void) { return g.Want || (g.VoiceCall && g.VoiceSpeaker); }       // 1.3.3: the loud speaker of a call
static BOOLEAN MayTry(ULONGLONG now) { return !g.Broken && !g.Blocked && !g.RemoteGone && g.Fails < MAX_FAILS && now >= g.RetryAt && now >= g.StartAt; }
static BOOLEAN MicMayTry(ULONGLONG now) { return !g.Broken && !g.MicBlocked && !g.RemoteGone && g.MicFails < MAX_FAILS && now >= g.MicRetryAt && now >= g.StartAt; }
static BOOLEAN EarMayTry(ULONGLONG now) { return !g.Broken && !g.EarBlocked && !g.RemoteGone && g.EarFails < MAX_FAILS && now >= g.EarRetryAt && now >= g.StartAt; }
static ULONG Failed(ULONG fails)                // 1.5.1: the new number of failures; tried again after RETRY, for good only when the phone has started
{
    if (KeQueryInterruptTime() >= STARTING) return fails + 1;
    PutU(L"EarlyFails", ++g.EarlyFails);
    return fails;
}
static void FirstOn(void)                       // 1.5.1: when the first part worked, milliseconds since the start of Windows
{
    if (!g.WasOn) { g.WasOn = TRUE; PutU(L"FirstOnMs", (ULONG)(KeQueryInterruptTime() / 10000)); }
}
static BOOLEAN Running(void)                    // a playback stream (speaker or earpiece) runs
{
    KIRQL q; BOOLEAN r;
    KeAcquireSpinLock(&g.StreamLock, &q); r = (g.Stream && g.Stream->Running) || (g.EarStream && g.EarStream->Running); KeReleaseSpinLock(&g.StreamLock, q);
    return r;
}
static void OnTimer(PEX_TIMER t, PVOID c) { UNREFERENCED_PARAMETER(t); UNREFERENCED_PARAMETER(c); KeSetEvent(&g.Work, IO_NO_INCREMENT, FALSE); }

static void Run(void *ctx)
{
    ULONGLONG now, next = 0; ULONG64 count; BOOLEAN ticking = FALSE; ULONG r;
    UNREFERENCED_PARAMETER(ctx);
    KeSetPriorityThread(KeGetCurrentThread(), LOW_REALTIME_PRIORITY + 8);
    for (;;) {
        if (g.Handle) Drain();
        now = KeQueryInterruptTime();
        if (g.On && (g.WriteError || g.RemoteGone || g.Stuck || now > g.LastDone + SECOND)) {
            PutU(L"LastError", g.WriteError ? g.WriteError : g.RemoteGone ? 0x10001 : g.Stuck ? 0x10002 : 0x10003);
            TurnOff(); g.Fails = Failed(g.Fails); g.RetryAt = KeQueryInterruptTime() + RETRY;
        }
        if (g.On && (g.Sleep || (!SpkNeeded() && now > Later(g.WantOff, g.VoiceOffAt) + IDLE_OFF))) TurnOff();
        if (!g.On && SpkNeeded() && !g.Sleep && MayTry(now)) {
            if (!g.Proven) SetGuard(1, TRUE);
            r = TurnOn(); PutU(L"StartResult", r);
            if (r) { if (g.Amp) Dump(L"AmpAtError"); TurnOff(); g.Fails = Failed(g.Fails); g.RetryAt = KeQueryInterruptTime() + RETRY; if (g.Guarded) SetGuard(0, TRUE); }
            else FirstOn();
            PutU(L"Fails", g.Fails);
            ticking = FALSE;
        }
        if (g.On && g.Guarded && g.Stat.Steps >= 200) { g.Proven = TRUE; SetGuard(0, FALSE); }      // two seconds without a crash; a flush here could be heard, Windows does it soon
        if (g.On && g.Stat.Steps == 6000) g.Fails = 0;
        if (!g.On && g.Guarded) SetGuard(0, TRUE);
        KeSetEvent(&g.Settled, IO_NO_INCREMENT, FALSE);
        // voice of a call (1.3.0): the value VoiceCall keeps microphones and earpiece on; the voice path goes off before them
        now = KeQueryInterruptTime();
        if (g.Param && now >= g.VoicePollAt) {
            ULONG sim; BOOLEAN call = VoiceWanted(&sim);
            if (call && sim != g.VoiceSim) {   // 1.4.2: the call of the other SIM uses the other voice session: made again at once
                g.VoiceSim = sim; PutU(L"VoiceSimSeen", sim);
                if (g.VoiceOn) { VoiceTurnOff(); PutU(L"VoiceStage", 0); g.VoiceFails = 0; g.VoiceRetryAt = 0; }
            }
            g.VoicePollAt = now + VOICE_POLL;
            if (call != g.VoiceCall) { g.VoiceCall = call; PutU(L"VoiceCallSeen", call); if (!call) g.VoiceOffAt = now; else { g.VoiceFails = 0; g.VoiceRetryAt = 0; g.BridgeFailed = FALSE; ns.Failed = FALSE; } }
            { BOOLEAN mute = VoiceMuteWanted(); if (mute != g.VoiceMute) { g.VoiceMute = mute; PutU(L"VoiceMuteSeen", mute); VoiceApplyMute(); } }
            VoicePollRoute();                  // 1.3.3: loud speaker and volume
            NsPoll();                          // 1.5.0: second microphone and noise suppression
            { ULONG b = VoiceBridgeWanted(); if (b != g.VoiceBridge) { g.VoiceBridge = b; g.BridgeFailed = FALSE; PutU(L"VoiceBridgeSeen", b); } }
        }
        if (g.VoiceOn && (!g.VoiceCall || g.Sleep || !g.MicOn || !g.EarOn || (vc.Speaker && !g.On))) { VoiceTurnOff(); PutU(L"VoiceStage", 0); }
        if (g.VoiceOn && ns.Guarded && ns.ClearAt && now >= ns.ClearAt && !g.RemoteGone) SetNsGuard(0);
        if (g.VoiceOn && VoiceSwitchWanted()) {            // 1.5.0: another route or processing within the session; waits for the loud speaker part
            if (!VoiceRoute() || g.On) {
                r = VoiceSwitch(); PutU(L"VoiceSwitchResult", r); PutU(L"VoiceRouteChanges", ++g.VoiceRouteChanges);
                if (r) { PutU(L"VoiceAnswer", g.AnswerOpcode); PutU(L"VoiceError", g.Answer[1]); VoiceTurnOff(); ns.Failed = TRUE; g.VoiceRetryAt = KeQueryInterruptTime() + VOICE_ROUTE_PAUSE; }
                ticking = FALSE;
            }
        } else if (g.VoiceOn && vc.Speaker != VoiceRoute()) {     // 1.3.3: the vocproc takes its Rx port when it is made: a new session, 1 s later (Linux 23.10: the ADSP fell without the pause)
            VoiceTurnOff(); PutU(L"VoiceStage", 0); g.VoiceRetryAt = KeQueryInterruptTime() + VOICE_ROUTE_PAUSE; PutU(L"VoiceRouteChanges", ++g.VoiceRouteChanges);
        }
        now = KeQueryInterruptTime();
        if (g.MicOn && (m.ReadError || g.RemoteGone || now > m.LastDone + SECOND)) {
            PutU(L"MicLastError", m.ReadError ? m.ReadError : g.RemoteGone ? 0x10001 : 0x10003);
            MicOff(); g.MicFails = Failed(g.MicFails); g.MicRetryAt = KeQueryInterruptTime() + RETRY; ticking = FALSE;
        }
        if (g.MicOn && (g.Sleep || (!MicNeeded() && now > Later(g.MicWantOff, g.VoiceOffAt) + IDLE_OFF))) { MicOff(); ticking = FALSE; }
        if (!g.MicOn && MicNeeded() && !g.Sleep && MicMayTry(now)) {
            if (!g.MicProven) SetMicGuard(1, TRUE);
            r = MicTurnOn(); PutU(L"MicStartResult", r);
            if (r) { MicOff(); g.MicFails = Failed(g.MicFails); g.MicRetryAt = KeQueryInterruptTime() + RETRY; if (g.MicGuarded) SetMicGuard(0, TRUE); }
            else FirstOn();
            PutU(L"MicFails", g.MicFails);
            ticking = FALSE;                    // the speaker waited meanwhile: go on from now, no catch up past what Windows has written
        }
        if (g.MicOn) MicService(KeQueryInterruptTime());
        if (g.MicOn && g.MicGuarded && m.Copied >= MIC_FIRST) { g.MicProven = TRUE; SetMicGuard(0, FALSE); }
        if (g.MicOn && m.Copied == 3000) g.MicFails = 0;            // a minute without trouble
        if (!g.MicOn && g.MicGuarded) SetMicGuard(0, TRUE);
        KeSetEvent(&g.MicSettled, IO_NO_INCREMENT, FALSE);
        // earpiece: the same rules, its own counters
        now = KeQueryInterruptTime();
        if (g.EarOn && (ep.WriteError || g.RemoteGone || now > ep.LastDone + SECOND)) {
            PutU(L"EarLastError", ep.WriteError ? ep.WriteError : g.RemoteGone ? 0x10001 : 0x10003);
            EarOff(); g.EarFails = Failed(g.EarFails); g.EarRetryAt = KeQueryInterruptTime() + RETRY;
        }
        if (g.EarOn && (g.Sleep || (!EarNeeded() && now > Later(g.EarWantOff, g.VoiceOffAt) + IDLE_OFF))) EarOff();
        if (!g.EarOn && EarNeeded() && !g.Sleep && EarMayTry(now)) {
            if (!g.EarProven) SetEarGuard(1, TRUE);
            r = EarTurnOn(); PutU(L"EarStartResult", r);
            if (r) { EarOff(); g.EarFails = Failed(g.EarFails); g.EarRetryAt = KeQueryInterruptTime() + RETRY; if (g.EarGuarded) SetEarGuard(0, TRUE); }
            else FirstOn();
            PutU(L"EarFails", g.EarFails);
            ticking = FALSE;
        }
        if (g.EarOn && g.EarGuarded && ep.Stat.Steps >= EAR_FIRST) { g.EarProven = TRUE; SetEarGuard(0, FALSE); }
        if (g.EarOn && ep.Stat.Steps == 6000) g.EarFails = 0;
        if (!g.EarOn && g.EarGuarded) SetEarGuard(0, TRUE);
        KeSetEvent(&g.EarSettled, IO_NO_INCREMENT, FALSE);
        // voice: started once both parts run, tried again after 10 s, at most three times per call
        now = KeQueryInterruptTime();
        if (!g.VoiceOn && g.VoiceCall && g.MicOn && g.EarOn && (!VoiceRoute() || g.On) && !g.Sleep && VoiceMayTry(now)) {
            r = VoiceTurnOn(); PutU(L"VoiceStartResult", r); PutU(L"VoiceAccepted", g.Accepted);
            if (r) { PutU(L"VoiceAnswer", g.AnswerOpcode); PutU(L"VoiceError", g.Answer[1]); }     // 1.3.1: what the failed step got back
            if (r && vc.Ns) { VoiceTurnOff(); ns.Failed = TRUE; g.VoiceRetryAt = KeQueryInterruptTime() + VOICE_ROUTE_PAUSE; }     // 1.5.0: the rest of the call as in 1.4.2
            else if (r) { VoiceTurnOff(); g.VoiceFails++; g.VoiceRetryAt = KeQueryInterruptTime() + RETRY; }
            PutU(L"VoiceFails", g.VoiceFails);
            ticking = FALSE;
        }
        // 1.4.0: headset bridge, only on the earpiece route of a running voice path; one try per call and value
        {
            ULONG want = g.VoiceOn && !vc.Speaker && g.MicOn && g.EarOn && !g.Sleep ? g.VoiceBridge : 0;
            if (br.Mode && br.Mode != want) BridgeOff();
            if (!br.Mode && want && !g.BridgeFailed) {
                r = BridgeOn(want); PutU(L"BridgeResult", r);
                if (r) { PutU(L"BridgeAnswer", g.AnswerOpcode); PutU(L"BridgeError", g.Answer[1]); BridgeOff(); g.BridgeFailed = TRUE; }
            }
        }
        if (g.Sleep && !g.On && !g.MicOn && !g.EarOn) KeSetEvent(&g.Asleep, IO_NO_INCREMENT, FALSE);
        if (g.Handle && g.RemoteGone && g.Connected) { g.Connected = 0; Drain(); g.Api.Close(g.Handle); g.Handle = NULL; }     // the ADSP is gone for good
        if (!g.On && !g.EarOn && !Running()) {  // no playback steps; recording is served every 20 ms, a waiting user is looked at again later
            LARGE_INTEGER t, tm; BOOLEAN retry = (g.Want && !g.Broken && !g.Blocked && g.Fails < MAX_FAILS) || (g.MicWant && !g.Broken && !g.MicBlocked && g.MicFails < MAX_FAILS)
                || (g.EarWant && !g.Broken && !g.EarBlocked && g.EarFails < MAX_FAILS);
            t.QuadPart = -(LONGLONG)SECOND; tm.QuadPart = -20 * 10000LL;
            ticking = FALSE;
            if (g.Param) t.QuadPart = -(LONGLONG)VOICE_POLL;     // VoiceCall is read again (1.3.0); before, the thread slept until Windows wanted sound
            KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, g.MicOn ? &tm : (retry || g.Param) ? &t : NULL);
            continue;
        }
        now = KeQueryInterruptTimePrecise(&count);
        if (!ticking) { next = now; ticking = TRUE; }
        if (now > next + 5 * STEP_TIME) { next = now; g.Stat.Late++; }      // far behind: do not play catch up
        if (now >= next) { Step(next); next += StepTime(); continue; }
        ExSetTimer(g.Timer, -(LONGLONG)(next - now), 0, NULL);
        KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, NULL);
    }
}

// --- called by the Windows audio part, PASSIVE_LEVEL unless noted
NTSTATUS SpkInit(PUNICODE_STRING reg)
{
    OBJECT_ATTRIBUTES oa; UNICODE_STRING n; HANDLE root; NTSTATUS s; ULONG len; KEY_VALUE_PARTIAL_INFORMATION *v = (void *)g.Info;
    KeInitializeSpinLock(&g.Lock); KeInitializeSpinLock(&g.StreamLock); KeInitializeMutex(&g.Setup, 0);
    KeInitializeEvent(&g.Work, SynchronizationEvent, FALSE);
    KeInitializeEvent(&g.Settled, NotificationEvent, FALSE);
    KeInitializeEvent(&g.MicSettled, NotificationEvent, FALSE);
    KeInitializeEvent(&g.EarSettled, NotificationEvent, FALSE);
    KeInitializeEvent(&g.Asleep, NotificationEvent, FALSE);
    g.VoiceVolEar = VOICE_EAR_LEVEL; g.VoiceVolSpk = VOICE_SPK_LEVEL;     // 1.3.3: until the first poll
    InitializeObjectAttributes(&oa, reg, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    s = ZwOpenKey(&root, KEY_CREATE_SUB_KEY, &oa);
    if (!NT_SUCCESS(s)) return s;
    RtlInitUnicodeString(&n, L"Result");
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, root, NULL);
    s = ZwCreateKey(&g.Key, KEY_SET_VALUE, &oa, 0, NULL, REG_OPTION_NON_VOLATILE, NULL);
    if (NT_SUCCESS(s)) {
        RtlInitUnicodeString(&n, L"Parameters");
        InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, root, NULL);
        s = ZwCreateKey(&g.Param, KEY_SET_VALUE | KEY_QUERY_VALUE, &oa, 0, NULL, REG_OPTION_NON_VOLATILE, NULL);
    }
    ZwClose(root);
    if (!NT_SUCCESS(s)) return s;
    RtlInitUnicodeString(&n, L"Guard");
    if (NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof g.Info, &len)) && v->DataLength == 4 && *(ULONG *)v->Data) g.Blocked = TRUE;
    PutU(L"Blocked", g.Blocked);
    RtlInitUnicodeString(&n, L"MicGuard");
    if (NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof g.Info, &len)) && v->DataLength == 4 && *(ULONG *)v->Data) g.MicBlocked = TRUE;
    PutU(L"MicBlocked", g.MicBlocked);
    RtlInitUnicodeString(&n, L"EarGuard");
    if (NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof g.Info, &len)) && v->DataLength == 4 && *(ULONG *)v->Data) g.EarBlocked = TRUE;
    PutU(L"EarBlocked", g.EarBlocked);
    RtlInitUnicodeString(&n, L"NsGuard");
    if (NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof g.Info, &len)) && v->DataLength == 4 && *(ULONG *)v->Data) ns.Blocked = TRUE;
    PutU(L"NsBlocked", ns.Blocked);
    {
        ULONG d = START_DELAY;
        RtlInitUnicodeString(&n, L"StartDelay");
        if (NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof g.Info, &len)) && v->DataLength == 4) d = *(ULONG *)v->Data;
        if (d > STARTING / SECOND) d = (ULONG)(STARTING / SECOND);
        g.StartAt = d * SECOND;
        PutU(L"StartDelaySeen", d); PutU(L"EarlyFails", 0); PutU(L"FirstOnMs", 0);
    }
    g.Cfg.Transport = "SMEM"; g.Cfg.RemoteSs = "lpass"; g.Cfg.Name = "apr_audio_svc"; g.Cfg.Priv = &g;
    g.Cfg.Rx = OnRx; g.Cfg.TxDone = OnTxDone; g.Cfg.State = OnState; g.Cfg.RxIntentReq = OnRxIntentReq;
    g.Cfg.RxAbort = OnRxAbort; g.Cfg.TxAbort = OnTxAbort; g.Cfg.IntentTimeoutMs = 2000;
    g.Timer = ExAllocateTimer(OnTimer, NULL, EX_TIMER_HIGH_RESOLUTION);
    return g.Timer ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES;
}
NTSTATUS SpkStart(LARGE_INTEGER connection)
{
    OBJECT_ATTRIBUTES oa; HANDLE th; NTSTATUS s = STATUS_SUCCESS;
    KeWaitForSingleObject(&g.Setup, Executive, KernelMode, FALSE, NULL);
    if (!g.Amp) g.Connection = connection;
    if (!g.Thread) {
        InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
        s = PsCreateSystemThread(&th, THREAD_ALL_ACCESS, &oa, NULL, NULL, Run, NULL);
        if (NT_SUCCESS(s)) { ZwClose(th); g.Thread = TRUE; }
    }
    KeReleaseMutex(&g.Setup, FALSE);
    return s;
}
void SpkWant(BOOLEAN on)
{
    if (!on) g.WantOff = KeQueryInterruptTime();
    InterlockedExchange(&g.Want, on);
    if (on) KeClearEvent(&g.Settled);
    KeSetEvent(&g.Work, IO_NO_INCREMENT, FALSE);
}
void SpkWaitReady(ULONG ms)
{
    LARGE_INTEGER t; t.QuadPart = -(LONGLONG)ms * 10000;
    KeWaitForSingleObject(&g.Settled, Executive, KernelMode, FALSE, &t);
}
void MicWant(BOOLEAN on)
{
    if (!on) g.MicWantOff = KeQueryInterruptTime();
    InterlockedExchange(&g.MicWant, on);
    if (on) KeClearEvent(&g.MicSettled);
    KeSetEvent(&g.Work, IO_NO_INCREMENT, FALSE);
}
void MicWaitReady(ULONG ms)
{
    LARGE_INTEGER t; t.QuadPart = -(LONGLONG)ms * 10000;
    KeWaitForSingleObject(&g.MicSettled, Executive, KernelMode, FALSE, &t);
}
void EarWant(BOOLEAN on)
{
    if (!on) g.EarWantOff = KeQueryInterruptTime();
    InterlockedExchange(&g.EarWant, on);
    if (on) KeClearEvent(&g.EarSettled);
    KeSetEvent(&g.Work, IO_NO_INCREMENT, FALSE);
}
void EarWaitReady(ULONG ms)
{
    LARGE_INTEGER t; t.QuadPart = -(LONGLONG)ms * 10000;
    KeWaitForSingleObject(&g.EarSettled, Executive, KernelMode, FALSE, &t);
}
void SpkSleep(BOOLEAN sleep)
{
    LARGE_INTEGER t; t.QuadPart = -20 * (LONGLONG)SECOND;
    if (sleep) KeClearEvent(&g.Asleep);
    InterlockedExchange(&g.Sleep, sleep);
    KeSetEvent(&g.Work, IO_NO_INCREMENT, FALSE);
    if (sleep && g.Thread) KeWaitForSingleObject(&g.Asleep, Executive, KernelMode, FALSE, &t);
}
BOOLEAN SpkAttach(SPK_STREAM *s)
{
    KIRQL q; BOOLEAN ok;
    SPK_STREAM **slot = s->Capture ? &g.MicStream : s->Ear ? &g.EarStream : &g.Stream;
    KeAcquireSpinLock(&g.StreamLock, &q); ok = !*slot || *slot == s; if (ok) *slot = s; KeReleaseSpinLock(&g.StreamLock, q);
    return ok;
}
void SpkDetach(SPK_STREAM *s)                   // after this the ring is no longer read
{
    KIRQL q;
    KeAcquireSpinLock(&g.StreamLock, &q); s->Running = FALSE; if (g.Stream == s) g.Stream = NULL; if (g.MicStream == s) g.MicStream = NULL; if (g.EarStream == s) g.EarStream = NULL;
    KeReleaseSpinLock(&g.StreamLock, q);
}
void SpkRun(SPK_STREAM *s, BOOLEAN run)
{
    KIRQL q;
    KeAcquireSpinLock(&g.StreamLock, &q);
    if (run && !s->Running) { s->Ticked = FALSE; s->FadeIn = TRUE; }
    s->Running = run && (s->Capture ? g.MicStream : s->Ear ? g.EarStream : g.Stream) == s && s->Buf && s->Size;
    KeReleaseSpinLock(&g.StreamLock, q);
    KeSetEvent(&g.Work, IO_NO_INCREMENT, FALSE);
}
void SpkReset(SPK_STREAM *s)
{
    KIRQL q;
    KeAcquireSpinLock(&g.StreamLock, &q); s->Running = s->Ticked = FALSE; s->Pos = 0; KeReleaseSpinLock(&g.StreamLock, q);
}
BOOLEAN SpkEvent(SPK_STREAM *s, PKEVENT e, BOOLEAN add)
{
    KIRQL q; ULONG i; BOOLEAN ok = FALSE;
    KeAcquireSpinLock(&g.StreamLock, &q);
    for (i = 0; i < SPK_EVENTS && !ok; i++) if (s->Event[i] == (add ? NULL : e)) { s->Event[i] = add ? e : NULL; ok = TRUE; }
    KeReleaseSpinLock(&g.StreamLock, q);
    return ok;
}
ULONGLONG SpkPosition(SPK_STREAM *s, ULONGLONG *taken)      // any IRQL up to DISPATCH_LEVEL
{
    KIRQL q; ULONGLONG p, now; ULONG64 c;
    KeAcquireSpinLock(&g.StreamLock, &q);
    p = *taken = s->Pos;                        // recording: what has been written so far
    if (!s->Capture && s->Running && s->Ticked) {
        now = KeQueryInterruptTimePrecise(&c);
        now = now > s->Tick ? (now - s->Tick) * SPK_RATE / SECOND : 0;
        p -= SPK_STEP; p += (now < SPK_FRAMES ? now : SPK_FRAMES) * SPK_FRAME;
    }
    KeReleaseSpinLock(&g.StreamLock, q);
    return p;
}
