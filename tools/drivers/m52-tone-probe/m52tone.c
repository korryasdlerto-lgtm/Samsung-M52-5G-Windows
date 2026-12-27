// SPDX-License-Identifier: BSD-2-Clause
// m52tone: test driver. Plays three short quiet beeps in the loud speaker and then switches everything off again.
// The beeps come from the DTMF generator inside the ADSP (AFE service), so no audio buffer is shared with the ADSP.
// Order of steps and all values follow the working Linux port, see README.md. Loaded by hand (sc start m52tone).
// Results: HKLM\SYSTEM\CurrentControlSet\Services\m52tone\Result. No unload routine: GLINK keeps pointers to the callbacks until a restart.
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
#define AFE_DTMF         0x00010102             // techpack/audio/include/dsp/apr_audio-v2.h
#define PORT_SPEAKER     0x1016                 // QUINARY_MI2S_RX

// Loudness. The amplifier gain field is linear, 195 is the normal value: 48 keeps even a full scale signal 12 dB below it.
#define AMP_GAIN 48
static const USHORT BeepGain[] = { 0x200, 0x400, 0x800 };   // unit not documented, presumably 0x2000 = full scale
#define BEEP_MS 1000

// Audio pins 6-9 (clock, word select, data 0, data 1): function 2 (i2s1), drive 4 mA, no pull, output enable, as in the Linux port.
#define LPI_PINS_PHYS 0x033C6000
#define LPI_PIN_STEP  0x1000
#define LPI_PIN_CFG   0x248                     // bits 1:0 pull, 5:2 function, 8:6 drive / 2 - 1, 9 output enable
#define LPI_PIN_MASK  0x3FF

#define INTENT_SIZE 1024
#define FIRST_INTENTS 8
#define MAX_INTENTS 32                          // also the size of the receive ring, so it cannot overflow
#define MAX_CMDS 24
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
    HANDLE Key;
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
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "m52tone: stage %lu\n", s);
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
static BOOLEAN Beep(USHORT gain)                // key "1": 697 + 1209 Hz
{
#pragma pack(push, 4)
    struct { LONGLONG Ms; USHORT High, Low, Gain, Ports, Port, Rsv; } p = { BEEP_MS, 1209, 697, gain, 1, PORT_SPEAKER, 0 };
#pragma pack(pop)
    _Static_assert(sizeof p == 20, "size");
    return Cmd(APR_SVC_AFE, AFE_DTMF, &p, sizeof p, 0);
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

// Returns 100 when all beeps were accepted, otherwise 200 + the step that failed.
static ULONG Play(void)
{
    ULONG i, k; LONG r; NTSTATUS s;
    static const PCWSTR name[] = { L"Beep1", L"Beep2", L"Beep3" };
    Stage(1); s = FindAmp(); PutU(L"AmpFindStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) return 201;
    Stage(2); r = g.Api.Open(&g.Cfg, &g.Handle); PutU(L"OpenResult", (ULONG)r);
    if (r || !g.Handle) { g.Handle = NULL; return 202; }
    if (!WaitFor(W_CONNECT, 5000)) return 202;
    for (i = 0; i < FIRST_INTENTS; i++) AddIntent(g.Handle, INTENT_SIZE);
    Stage(3); if (!Cmd(APR_SVC_CORE, CORE_GET_STATE, NULL, 0, CORE_STATE_RSP) || !g.Answer[0]) return 203;
    Stage(4); if (!Vote(0) || !Vote(1)) return 204;
    Stage(5); if (!PinsOn()) return 205;
    Stage(6); g.ClockOn = TRUE; if (!Clock(3072000)) return 206;
    Stage(7); if (!PortConfig()) return 207;
    Stage(8); g.PortOn = TRUE; if (!Port(AFE_PORT_START)) return 208;
    Stage(9);
    for (k = 1; ; k++) {                        // Linux sometimes needed a second try
        PutU(L"AmpTries", k);
        if (AmpOn()) break;
        Dump(L"AmpFailed"); AmpOff();
        if (k == 4 || g.Stuck || g.RemoteGone) return 209;
        Sleep(20);
    }
    Dump(L"AmpSilent");
    for (i = 0; i < RTL_NUMBER_OF(BeepGain); i++) {
        Stage(10 + i);
        if (!Beep(BeepGain[i])) return 210 + i;
        WaitFor(W_TIME, BEEP_MS / 2); Dump(name[i]); WaitFor(W_TIME, BEEP_MS / 2 + 400);
        if (g.RemoteGone || g.Stuck) return 210 + i;
    }
    return 100;
}

// Everything back in reverse order. Without the ADSP the pin registers have no power, then they are left alone.
static void Undo(void)
{
    ULONG i;
    Stage(20); if (g.AmpTouched) { AmpOff(); Dump(L"AmpOff"); }
    Stage(21); if (g.PortOn) Port(AFE_PORT_STOP);
    Stage(22); if (g.ClockOn) Clock(0);
    Stage(23);
    if (g.PinsSet && !g.RemoteGone) for (i = 0; i < 4; i++) WRITE_REGISTER_ULONG((volatile ULONG *)(g.Pins + i * LPI_PIN_STEP), g.OldPin[i]);
    if (g.PinsSet && !g.RemoteGone) (void)READ_REGISTER_ULONG((volatile ULONG *)g.Pins);    // the writes must arrive before the power goes
    if (g.Pins) MmUnmapIoSpace((PVOID)g.Pins, 4 * LPI_PIN_STEP);
    Stage(24);
    for (i = 2; i--;) if (g.Voted[i]) { ULONG v[2] = { 3 + i, 0 }; v[1] = g.Vote[i]; Cmd(APR_SVC_AFE, AFE_DEVOTE, v, sizeof v, 0); }
    if (g.Amp && !g.Stuck) ZwClose(g.Amp);
}

static void Run(void *ctx)
{
    ULONG r;
    UNREFERENCED_PARAMETER(ctx);
    r = Play(); PutU(L"PlayResult", r);
    Undo();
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
    PutU(L"PlayResult", 0); Stage(0);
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
