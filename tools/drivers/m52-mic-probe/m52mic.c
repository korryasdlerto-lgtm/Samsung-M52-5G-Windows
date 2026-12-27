// SPDX-License-Identifier: BSD-2-Clause
// m52mic: test driver. Records 5 seconds from both microphones into memory (left: bottom AMIC1, right: top AMIC4), writes them to
// C:\m52mic\record.wav, stores loudness per half second and puts everything back.
// Path and all values follow the working Linux port: AMIC1 -> WCD9385 ADC1 -> SoundWire TX port 1 -> TX macro decimator 0, and
// AMIC4 -> ADC3 (input INP4) -> SoundWire TX port 2 -> TX macro input SWR_MIC4 -> decimator 1; both
// -> ADSP port TX_CODEC_DMA_TX_3 (2 channels) -> ADM -> ASM -> memory. See README.md. Loaded by hand (sc start m52mic).
// Results: HKLM\SYSTEM\CurrentControlSet\Services\m52mic\Result. No unload routine: GLINK keeps pointers to the callbacks until a restart.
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
#define APR_SVC_ASM      7
#define APR_SVC_ADM      8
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
#define CLK_TX_MCLK      0x30C                  // both 19.2 MHz
#define CLK_TX_NPL       0x30D
#define ADM_MAP          0x00010325             // sound/soc/qcom/qdsp6/q6adm.c
#define ADM_OPEN         0x00010326
#define ADM_CLOSE        0x00010327
#define ADM_OPEN_RSP     0x00010329
#define ASM_CLOSE        0x00010BCD             // sound/soc/qcom/qdsp6/q6asm.c
#define ASM_ENC_PARAM    0x00010C10
#define ASM_MEM_MAP      0x00010D92
#define ASM_MEM_MAP_RSP  0x00010D93
#define ASM_MEM_UNMAP    0x00010D94
#define ASM_READ_DONE    0x00010D9A
#define ASM_RUN          0x00010DAA
#define ASM_READ         0x00010DAC
#define ASM_OPEN_READ    0x00010DB4
#define SESSION          1
#define STREAM_PORT      (SESSION << 8 | 1)
#define PORT_MIC         0xB037                 // TX_CODEC_DMA_TX_3, the port the Linux port records from

// Linux values (UCM profile and device tree of the phone)
#define CHANNELS   2                            // channel 0: decimator 0 (bottom microphone), channel 1: decimator 1 (top microphone)
#define RATE       48000
#define ADC_GAIN   16                           // "ADC1 Volume", also "ADC3 Volume"
#define DEC_GAIN   10                           // "TX_DEC0 Volume" 94 = +10 dB, also decimator 1
#define MICB_VOUT  16                           // 1.8 V
// SoundWire TX ports as in the final Linux device tree (Samsung layout): port 1 (ADC1) sample interval 1, offset 0, lane 1;
// port 2 (ADC3) sample interval 1, offset 1, lane 0. Each port carries one channel (bit 0).
static const struct { UCHAR Port, Si, Off, Lane; } Ports[] = { { 1, 1, 0, 1 }, { 2, 1, 1, 0 } };

// Recording: 20 ms buffers, 8 of them handed to the ADSP at a time, 5 seconds kept.
#define PERIOD     (RATE / 50 * CHANNELS * 2)   // 3840 bytes
#define SLOT       4096
#define SLOTS      8
#define PERIODS    250
#define WINDOW     25                           // half a second
#define GUARD      0x10000                      // pages before and after, mapped for the system MMU but never given to the ADSP
#define SHARED_SIZE (SLOT * SLOTS)
#define TOTAL_SIZE (SHARED_SIZE + 2 * GUARD)
#define REC_SIZE   (PERIOD * PERIODS)
C_ASSERT(PERIOD <= SLOT && PERIODS % WINDOW == 0 && SHARED_SIZE % 4096 == 0);
#define WAV_PATH   L"\\??\\C:\\m52mic\\record.wav"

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
#define SWR_COMP_PARAMS  0x100                  // bits 14:10 depth of the write queue
#define SWR_MASTER_ID    0x104
#define SWR_INT_STATUS   0x200                  // bit 7 command error, bit 10 broadcast finished
#define SWR_INT_MASK     0x204
#define SWR_INT_CLEAR    0x208
#define SWR_INT_CPU_EN   0x210
#define SWR_WR_CMD       0x300
#define SWR_RD_CMD       0x304
#define SWR_FIFO_CMD     0x308
#define SWR_FIFO_STATUS  0x30C                  // bits 12:8 queued writes, 20:16 read answers
#define SWR_FIFO_CFG     0x314
#define SWR_RD_FIFO      0x318
#define SWR_ENUM_CFG     0x500
#define SWR_DEV_ID(n)    (0x530 + 8 * (n))
#define SWR_FRAME_BANK(b) (0x101C + 0x40 * (b))
#define SWR_BUS_CTRL     0x1044
#define SWR_MCP_CFG      0x1048
#define SWR_MCP_STATUS   0x104C                 // bit 0 bank in use
#define SWR_SLV_STATUS   0x1090                 // 2 bits per device: 0 absent, 1 attached, 2 alert
#define SWR_PORTN_CTRL(p, b)  (0x1124 + 0x100 * ((p) - 1) + 0x40 * (b))  // channel mask << 24 | offset2 << 16 | offset1 << 8 | sample interval
#define SWR_PORTN_LANE(p, b)  (0x1128 + 0x100 * ((p) - 1) + 0x40 * (b))
#define SWR_PORTN_BLOCK1(p)   (0x112C + 0x100 * ((p) - 1))                 // bits per sample - 1
#define SWR_PORTN_HCTRL(p, b) (0x1134 + 0x100 * ((p) - 1) + 0x40 * (b))
#define SWR_PORT_CTRL(b)  SWR_PORTN_CTRL(1, b)
#define SWR_PORT_LANE(b)  SWR_PORTN_LANE(1, b)
#define SWR_PORT_BLOCK1   SWR_PORTN_BLOCK1(1)
#define FRAME_SHAPE      (1u << 3 | 7)          // 50 rows, 16 columns
#define MAX_DEVICES      11
#define CODEC_ID1        0x01170223             // Qualcomm 0x0217, part 0x010D, unique ID 3: the TX side of the WCD938x
#define CODEC_ID2        0x0000000D
#define BROADCAST        15

// SoundWire registers of the codec's TX device (include/linux/soundwire/sdw_registers.h), data port 1 = ADC1 and ADC2
#define SCP_FRAMECTRL(b)     (0x60 + 0x10 * (b))
#define SCP_HOST_CLK_DIV2(b) (0xE0 + 0x10 * (b))
#define DP_PORTCTRL(p)       (0x100 * (p) + 0x02)
#define DP_BLOCKCTRL1(p)     (0x100 * (p) + 0x03)
#define DP_CHANNELEN(p, b)   (0x100 * (p) + 0x20 + 0x10 * (b))
#define DP_SAMPLECTRL1(p, b) (0x100 * (p) + 0x22 + 0x10 * (b))
#define DP_OFFSETCTRL1(p, b) (0x100 * (p) + 0x24 + 0x10 * (b))
#define DP_LANECTRL(p, b)    (0x100 * (p) + 0x28 + 0x10 * (b))
#define DP1_PORTCTRL         DP_PORTCTRL(1)
#define DP1_BLOCKCTRL1       DP_BLOCKCTRL1(1)
#define DP1_CHANNELEN(b)     DP_CHANNELEN(1, b)
#define DP1_SAMPLECTRL1(b)   DP_SAMPLECTRL1(1, b)
#define DP1_OFFSETCTRL1(b)   DP_OFFSETCTRL1(1, b)
#define DP1_LANECTRL(b)      DP_LANECTRL(1, b)

// WCD938x registers (sound/soc/codecs/wcd938x.h)
#define WCD_ANA_BIAS         0x3001
#define WCD_ANA_TX_CH1       0x300E
#define WCD_ANA_TX_CH2       0x300F
#define WCD_ANA_TX_CH3       0x3010
#define WCD_ANA_TX_CH4       0x3011
#define WCD_ANA_MICB1        0x3022
#define WCD_ANA_MICB2        0x3023
#define WCD_ANA_MICB3        0x3025
#define WCD_ANA_MICB4        0x3026
#define WCD_VBG_FINE_ADJ     0x3029
#define WCD_MICB1_TEST_CTL_1 0x306B
#define WCD_MICB2_TEST_CTL_1 0x306E
#define WCD_MICB3_TEST_CTL_1 0x3071
#define WCD_MICB4_TEST_CTL_1 0x3074
#define WCD_TX_3_4_TEST_BLK_EN2 0x308F
#define WCD_HPH_REFBUFF_UHQA 0x30DD
#define WCD_HPH_SURGE_EN     0x30E2
#define WCD_SLEEP_CTL        0x3103
#define WCD_TX_NEW_AMIC_MUX_CFG 0x3127              // bit 6: ADC3 input, 0 = INP4 (AMIC4)
#define WCD_LDORXTX_CONFIG   0x312A
#define WCD_RDAC_GAIN_CTL    0x3132
#define WCD_RDAC_HD2_CTL_L   0x3140
#define WCD_RDAC_HD2_CTL_R   0x3141
#define WCD_TXFE_STG2MAIN_ULP 0x31DF
#define WCD_TXFE_STG2CASC_ULP 0x31E1
#define WCD_SWR_TX_CLK_RATE  0x3405
#define WCD_CDC_ANA_CLK_CTL  0x3408
#define WCD_CDC_DIG_CLK_CTL  0x3409
#define WCD_CDC_TX_ANA_MODE_0_1 0x3410
#define WCD_CDC_TX_ANA_MODE_2_3 0x3411
#define WCD_CDC_ANA_TX_CLK_CTL 0x3417
#define WCD_CDC_REQ_CTL      0x3457
#define WCD_CDC_AMIC_CTL     0x345A
#define WCD_CDC_DMIC_CTL     0x345B
#define WCD_INTR_LEVEL_0     0x3474
#define WCD_TX_REQ_FB_CTL_0  0x34D0

// TX macro registers (sound/soc/codecs/lpass-tx-macro.c), decimator 0
#define TXM_SWR_DMIC0_CTL    0x0C0              // clock select of input pair SWR_MIC4/5, bits 3:1
#define TXM_SWR_AMIC0_CTL    0x0D0
#define TXM_SWR_AMIC1_CTL    0x0D4
#define TXM_ADC_MUX0_CFG0    0x100              // bits 3:0 input: 1 = ADC0 of the codec
#define TXM_ADC_MUX0_CFG1    0x104              // bits 1:0 1 = SoundWire microphone
#define TXM_TX0_PATH_CTL     0x400              // bits 3:0 rate (4 = 48 kHz), 4 mute, 5 clock
#define TXM_TX0_PATH_CFG0    0x404              // bits 2:1 mode, 6:5 high pass corner, 7 digital microphone
#define TXM_TX0_VOL_CTL      0x40C
#define TXM_TX0_PATH_SEC2    0x418              // bit 1 change of the high pass, bit 0 zero gate
#define TXM_TX0_PATH_SEC7    0x42C
#define TXM_ADC_MUX1_CFG0    0x108              // decimator 1: 5 = SWR_MIC4 (named SWR_DMIC0 in Linux), where ADC3 of the codec arrives
#define TXM_ADC_MUX1_CFG1    0x10C
#define TXM_DEC1             0x80               // distance of the decimator 1 registers from those of decimator 0
#define HPF_150HZ            2

#define MIN_UPTIME_S 180
#define INTENT_SIZE 1024
#define FIRST_INTENTS 8
#define MAX_INTENTS 32                          // also the size of the receive ring, so it cannot overflow
#define MAX_CMDS 32
#define MAX_UNDO 96
#define MAX_WRITES 192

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
    struct { APR_HDR H; ULONG P[5]; } Rd[SLOTS];        // read requests handed over; a slot is used again only after its answer
    struct { ULONG Size, Offset; } Got[SLOTS];
    ULONG Sent, Done, Copied, ReadError, FirstMs, MaxGapMs; ULONGLONG Start, LastDone;
    HANDLE Key;
    // shared memory and recording
    SMMU_DDI Smmu; SMMU_BANKS Banks; PMDL Mdl; UCHAR *Shared; void *Space, *Assoc, *Range;
    BOOLEAN Powered, Active, Backed, Mapped, StreamOpen, CoppOpen; ULONG Address, MapHandle; USHORT Copp;
    volatile UCHAR *Global, *Bank;
    short *Rec;
    // bus and codec
    volatile UCHAR *Map[BLOCKS];
    UCHAR ReadId, WriteId, Hpf, Hpf1; ULONG TopFails; ULONG Dev, Depth, Bank0, CmdErrors, Mismatches, Writes, WriteLog[MAX_WRITES];
    // what has to be undone
    ULONG Vote[2]; BOOLEAN Voted[2], ClockOn[2], BusOn, PortSet, PortOn, CodecOn, PathOn, Path1On;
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
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "m52mic: stage %lu\n", s);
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
                ULONG w[6] = { 0 };
                RtlCopyMemory(w, (UCHAR *)p + hl, min(n - hl, sizeof w));
                if (hd.Opcode == ASM_READ_DONE) {       // status, address, map handle, bytes, offset; in the order they were sent
                    ULONG k = g.Done % SLOTS;
                    if (g.Done != g.Sent && hd.Token == g.Rd[k].H.Token && !w[0] && w[1] == g.Rd[k].P[0] && w[2] == ADSP_SID && w[4] <= SLOT && w[5] <= SLOT - w[4]) {
                        ULONGLONG now = KeQueryInterruptTime(); ULONG ms = (ULONG)((now - g.LastDone) / 10000);
                        if (!g.Done) g.FirstMs = (ULONG)((now - g.Start) / 10000); else if (ms > g.MaxGapMs) g.MaxGapMs = ms;
                        g.LastDone = now; g.Got[k].Size = w[4]; g.Got[k].Offset = w[5]; g.Done++;
                    } else if (!g.ReadError) g.ReadError = w[0] ? w[0] : 0xFFFF;
                } else if (hd.Opcode == APR_BASIC_RSP && w[0] == ASM_READ && w[1] && !g.ReadError) g.ReadError = w[1];
            }
        }
        g.Api.RxDone(g.Handle, p, !g.RemoteGone);
    }
}

enum { W_CONNECT, W_ANSWER, W_TIME, W_READ };
static BOOLEAN WaitFor(ULONG what, ULONG ms)
{
    ULONGLONG end = KeQueryInterruptTime() + ms * 10000ULL;
    for (;;) {
        ULONGLONG now; LARGE_INTEGER t;
        Drain();
        if (what == W_CONNECT && g.Connected) return TRUE;
        if (what == W_ANSWER && !g.WaitToken) return TRUE;
        if (what == W_READ && (g.Done != g.Copied || g.ReadError)) return !g.ReadError;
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
    h->SrcPort = src; h->DstPort = dst; h->Token = 0x4d370101 + i; h->Opcode = opcode;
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
static BOOLEAN Clock(ULONG i, ULONG hz)
{
    struct { ULONG Size, Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor, Id, Hz; USHORT Attr, Root; ULONG Enable; } p =
        { 12 + 20, 0, 0, 0, 0x1028F, 0x10290, 20, 0, 1, CLK_TX_MCLK + i, hz, 1, 0, hz != 0 };
    _Static_assert(sizeof p == 16 + 12 + 20, "size");
    return Cmd(APR_SVC_AFE, AFE_SVC_PARAM, &p, sizeof p, 0);
}
static BOOLEAN PortConfig(void)                 // codec DMA: 48 kHz, 16 bit, 2 channels, mask 3 (both active, decimator 0 feeds channel 0); padded to 36 bytes like Linux
{
    struct { USHORT Port, Size; ULONG Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor, Rate; USHORT Bits, Format, Channels, Mask; ULONG Pad[5]; } p =
        { PORT_MIC, 12 + 36, 0, 0, 0, 0x1020C, 0x102B8, 36, 0, 1, RATE, 16, 0, CHANNELS, (1 << CHANNELS) - 1, { 0 } };   // mask 3 like q6afe_cdc_dma_port_prepare (sm8250 card sets no channel map); mask 1 got ADSP error 0x2
    _Static_assert(sizeof p == 16 + 12 + 36, "size");
    return Cmd(APR_SVC_AFE, AFE_PORT_PARAM, &p, sizeof p, 0);
}
static BOOLEAN Port(ULONG opcode) { ULONG p = PORT_MIC; return Cmd(APR_SVC_AFE, opcode, &p, sizeof p, 0); }

// Recording stream in the ADSP: memory, stream (ASM), device (ADM), connection of both.
static BOOLEAN MemMap(void)
{
    struct { USHORT Pool, Regions; ULONG Flags, Lsw, Msw, Size; } p = { 3, 1, 0, g.Address + GUARD, ADSP_SID, SHARED_SIZE };
    _Static_assert(sizeof p == 20 && ADSP_SID == 1, "size");
    g.Mapped = TRUE;
    if (Cmd(APR_SVC_ASM, ASM_MEM_MAP, &p, sizeof p, ASM_MEM_MAP_RSP) && g.Answer[0]) { g.MapHandle = g.Answer[0]; return TRUE; }
    if (Refused(ASM_MEM_MAP)) g.Mapped = FALSE;
    return FALSE;
}
static BOOLEAN StreamOpen(void)                 // from the device matrix, no processing, plain PCM
{
    struct { ULONG Mode, Source, Topology, Format; USHORT Bits, Rsv; } p = { 0, 0, 0x10C68, 0x10DA5, 16, 0 };
    _Static_assert(sizeof p == 20, "size");
    g.StreamOpen = TRUE;
    if (CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_OPEN_READ, &p, sizeof p, 0)) return TRUE;
    if (Refused(ASM_OPEN_READ)) g.StreamOpen = FALSE;
    return FALSE;
}
static BOOLEAN DeviceOpen(void)                 // live recording path, values of the port
{
    struct { USHORT Flags, Path, Port, Port2; ULONG Topology; USHORT Channels, Bits; ULONG Rate; UCHAR Map[8]; } p = { 0, 2, PORT_MIC, 0, 0x10312, CHANNELS, 16, RATE, { 1, 2 } };
    _Static_assert(sizeof p == 28, "size");
    if (!CmdPort(APR_SVC_ADM, PORT_MIC, PORT_MIC, ADM_OPEN, &p, sizeof p, ADM_OPEN_RSP) || g.Answer[0] || (USHORT)g.Answer[1] == 0xFF) return FALSE;
    g.Copp = (USHORT)g.Answer[1];
    return g.CoppOpen = TRUE;
}
static BOOLEAN Route(void)                      // recording matrix
{
    struct { ULONG Matrix, Sessions; USHORT Session, Copps, Copp, Rsv; } p = { 1, 1, SESSION, 1, 0, 0 };
    _Static_assert(sizeof p == 16, "size");
    p.Copp = g.Copp;
    return Cmd(APR_SVC_ADM, ADM_MAP, &p, sizeof p, 0);
}
static BOOLEAN Encoder(void)
{
    struct { ULONG Param, ParamSize, Frames, BlockSize; USHORT Channels, Bits; ULONG Rate; USHORT Signed, Rsv; UCHAR Map[8]; } p =
        { 0x10DA3, 28, 0, 20, CHANNELS, 16, RATE, 1, 0, { 1, 2 } };
    _Static_assert(sizeof p == 36, "size");
    return CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_ENC_PARAM, &p, sizeof p, 0);
}
static BOOLEAN StreamRun(void) { ULONG p[3] = { 0 }; return CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_RUN, p, sizeof p, 0); }
static BOOLEAN Read(void)                       // hands the next free buffer to the ADSP, does not wait
{
    ULONG i = g.Sent % SLOTS, *p = g.Rd[i].P; APR_HDR *h = &g.Rd[i].H;
    h->Field = APR_SEQ_CMD; h->Size = sizeof g.Rd[0]; h->SrcSvc = h->DstSvc = APR_SVC_ASM; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = h->DstPort = STREAM_PORT; h->Token = 0x4d380000 | (g.Sent & 0xFFFF); h->Opcode = ASM_READ;
    p[0] = g.Address + GUARD + i * SLOT; p[1] = ADSP_SID; p[2] = g.MapHandle; p[3] = PERIOD; p[4] = g.Sent;
    g.Sent++;
    if (!g.Api.Tx(g.Handle, h, h, h->Size, GLINK_TX_REQ_INTENT)) return TRUE;
    if (!g.ReadError) g.ReadError = 0xFFFE;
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

static NTSTATUS Memory(void)
{
    PHYSICAL_ADDRESS lo, hi, a; LONG r; ULONGLONG at;
    lo.QuadPart = 0; hi.QuadPart = 0x400000000; a.QuadPart = 0;
    g.Rec = ExAllocatePool2(POOL_FLAG_NON_PAGED, REC_SIZE, 'cim5');
    if (!g.Rec) return STATUS_INSUFFICIENT_RESOURCES;
    if (g.Smmu.IsIommu()) return STATUS_NOT_SUPPORTED;
    r = g.Smmu.GetBanks(g.Smmu.Hdr.Context, SMMU_CLIENT, &g.Banks);
    if (r || !g.Banks.Count || g.Banks.Count > 12 || g.Banks.E[0].Bank != SMMU_BANK || !g.Banks.E[0].Handle) return STATUS_NOT_FOUND;
    // same allocation as qcadcm7280.sys: whole size required, contiguous if possible, write combined
    g.Mdl = MmAllocatePagesForMdlEx(lo, hi, a, TOTAL_SIZE, MmWriteCombined, MM_ALLOCATE_FULLY_REQUIRED | MM_ALLOCATE_PREFER_CONTIGUOUS);
    if (!g.Mdl) return STATUS_INSUFFICIENT_RESOURCES;
    g.Shared = MmMapLockedPagesSpecifyCache(g.Mdl, KernelMode, MmWriteCombined, NULL, FALSE, HighPagePriority | MdlMappingNoExecute);
    if (!g.Shared) return STATUS_INSUFFICIENT_RESOURCES;
    RtlZeroMemory(g.Shared, TOTAL_SIZE);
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
    if (g.Shared) MmUnmapLockedPages(g.Shared, g.Mdl);
    if (g.Mdl) { MmFreePagesFromMdl(g.Mdl); ExFreePool(g.Mdl); }
    return TRUE;
}

// Register access. Once the ADSP is gone the audio block may have no power: then it is not touched any more.
static BOOLEAN Usable(ULONG b) { return g.Map[b] && (b == TLMM || !g.RemoteGone); }
static BOOLEAN MapBlock(ULONG b)
{
    PHYSICAL_ADDRESS a; a.QuadPart = Block[b].Phys;
    if (!g.Map[b]) g.Map[b] = MmMapIoSpaceEx(a, Block[b].Size, PAGE_READWRITE | PAGE_NOCACHE);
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
    return ok;
}

// The registers of decimator 1 (top microphone) are written as in Linux but do not stop the test: a value that does not read back
// sets a bit in TopFails, then only the right channel stays silent.
static void Top(ULONG bit, BOOLEAN ok) { if (!ok) { g.TopFails |= 1u << bit; PutU(L"TopFails", g.TopFails); } }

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
    // component probe of the TX macro
    ok &= Set(TX, TXM_TX0_PATH_SEC7, 0x3F, 0x0A);
    Top(0, Set(TX, TXM_TX0_PATH_SEC7 + TXM_DEC1, 0x3F, 0x0A));      // v4 stopped here: it did not read back as written; Linux never reads it
    PutU(L"Sec7Dec1", Rd(TX, TXM_TX0_PATH_SEC7 + TXM_DEC1));
    ok &= Set(TX, TXM_SWR_AMIC0_CTL, 0xFFFFFFFF, 0);
    ok &= Set(TX, TXM_SWR_AMIC1_CTL, 0xFFFFFFFF, 0);
    return ok;
}

static BOOLEAN BusFound(void)                   // only reads the bus master; nothing is written to a block that is not the expected one
{
    ULONG v[3];
    if (!MapBlock(SWR)) return FALSE;
    v[0] = Rd(SWR, SWR_VERSION); PutU(L"BusVersion", v[0]);
    if (v[0] >> 16 != 0x0106) return FALSE;
    v[1] = Rd(SWR, SWR_MASTER_ID); v[2] = Rd(SWR, SWR_COMP_PARAMS); Put(L"BusInfo", REG_BINARY, v, sizeof v);
    g.Depth = v[2] >> 10 & 0x1F;
    return g.Depth != 0;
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
    Wr(SWR, SWR_FRAME_BANK(0), FRAME_SHAPE);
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
    ULONG v[6]; v[0] = Rd(SWR, SWR_COMP_STATUS); v[1] = Rd(SWR, SWR_INT_STATUS); v[2] = Rd(SWR, SWR_FIFO_STATUS); v[3] = Rd(SWR, SWR_SLV_STATUS);
    v[4] = Rd(SWR, SWR_MCP_STATUS); v[5] = g.CmdErrors;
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

static BOOLEAN CodecRead(USHORT reg, UCHAR *val)
{
    ULONG i, k, v, cmd;
    g.ReadId = g.ReadId < 14 ? g.ReadId + 1 : 0;
    cmd = reg | (ULONG)g.ReadId << 16 | g.Dev << 20 | 1u << 24;
    for (k = 0; k < 3 && !g.RemoteGone; k++) {
        if (k) { Sleep(1); Wr(SWR, SWR_FIFO_CMD, 1); }      // flush before another try
        Wr(SWR, SWR_RD_CMD, cmd);
        for (i = 0; i < 3000 && !g.RemoteGone; i++) { KeStallExecutionProcessor(10); if (Rd(SWR, SWR_FIFO_STATUS) >> 16 & 0x1F) break; }   // up to 30 ms
        if (i == 3000 || g.RemoteGone) return FALSE;
        v = Rd(SWR, SWR_RD_FIFO);
        if ((v >> 8 & 15) == g.ReadId) { *val = (UCHAR)v; return TRUE; }
    }
    return FALSE;
}

// One write over the bus (qcom_swrm_cmd_fifo_wr_cmd). The codec does not answer writes: an error shows up as bit 7 of the interrupt status.
static BOOLEAN BusWrite(ULONG dev, USHORT reg, UCHAR val)
{
    ULONG i, id, st;
    for (i = 0; i < 20 && !g.RemoteGone; i++) { if ((Rd(SWR, SWR_FIFO_STATUS) >> 8 & 0x1F) < g.Depth) break; Sleep(1); }
    if (i == 20 || g.RemoteGone) return FALSE;
    if (dev == BROADCAST) { id = BROADCAST; Wr(SWR, SWR_INT_CLEAR, 1u << 10); }
    else { g.WriteId = g.WriteId < 14 ? g.WriteId + 1 : 0; id = g.WriteId; }
    Wr(SWR, SWR_WR_CMD, reg | id << 16 | dev << 20 | (ULONG)val << 24);
    if (dev == BROADCAST)                       // Linux waits for "special command finished"
        for (i = 0; ; i++) { if (Rd(SWR, SWR_INT_STATUS) & 1u << 10) break; if (i == 20 || g.RemoteGone) return FALSE; Sleep(1); }
    st = Rd(SWR, SWR_INT_STATUS);
    if (st & 1u << 7) { g.CmdErrors++; Wr(SWR, SWR_INT_CLEAR, 1u << 7); }
    return TRUE;
}

// Codec register: changes some bits like regmap_update_bits, then reads back. A difference is counted, not treated as an error:
// some bits read back differently by design. The log keeps register, value written and value read.
static BOOLEAN CodecSet(USHORT reg, UCHAR mask, UCHAR v)
{
    UCHAR old, now;
    if (!CodecRead(reg, &old) || !BusWrite(g.Dev, reg, (UCHAR)((old & ~mask) | v)) || !CodecRead(reg, &now)) return FALSE;
    if ((now & mask) != v) g.Mismatches++;
    if (g.Writes < MAX_WRITES) g.WriteLog[g.Writes++] = (ULONG)reg << 16 | (ULONG)((old & ~mask) | v) << 8 | now;
    return TRUE;
}
#define CS(r, m, v) do { if (!CodecSet(r, m, v)) return FALSE; } while (0)

static BOOLEAN CodecInit(void)                  // wcd938x_set_micbias_data (bind), wcd938x_io_init and interrupt levels (component probe)
{
    ULONG i;
    CS(WCD_ANA_MICB1, 0x3F, MICB_VOUT); CS(WCD_ANA_MICB2, 0x3F, MICB_VOUT); CS(WCD_ANA_MICB3, 0x3F, MICB_VOUT); CS(WCD_ANA_MICB4, 0x3F, MICB_VOUT);
    CS(WCD_SLEEP_CTL, 0x0E, 0x0E);
    CS(WCD_SLEEP_CTL, 0x80, 0x80);
    Sleep(1);
    CS(WCD_SLEEP_CTL, 0x40, 0x40);
    Sleep(1);
    CS(WCD_LDORXTX_CONFIG, 0x10, 0x00);
    CS(WCD_VBG_FINE_ADJ, 0xF0, 0x80);
    CS(WCD_ANA_BIAS, 0x80, 0x80);
    CS(WCD_ANA_BIAS, 0x40, 0x40);
    Sleep(10);
    CS(WCD_ANA_BIAS, 0x40, 0x00);
    CS(WCD_RDAC_GAIN_CTL, 0xF0, 0x00);
    CS(WCD_RDAC_HD2_CTL_L, 0x1F, 0x15);
    CS(WCD_RDAC_HD2_CTL_R, 0x1F, 0x15);
    CS(WCD_HPH_REFBUFF_UHQA, 0xC0, 0x80);
    CS(WCD_CDC_DMIC_CTL, 0x02, 0x02);
    CS(WCD_TXFE_STG2CASC_ULP, 0xFF, 0x14);
    CS(WCD_TXFE_STG2MAIN_ULP, 0x1F, 0x08);
    CS(WCD_TX_REQ_FB_CTL_0, 0xFF, 0x55);
    CS(WCD_TX_REQ_FB_CTL_0 + 1, 0xFF, 0x44);
    CS(WCD_TX_REQ_FB_CTL_0 + 2, 0xFF, 0x11);
    CS(WCD_TX_REQ_FB_CTL_0 + 3, 0xFF, 0x00);
    CS(WCD_TX_REQ_FB_CTL_0 + 4, 0xFF, 0x00);
    CS(WCD_MICB1_TEST_CTL_1, 0xE0, 0xE0); CS(WCD_MICB2_TEST_CTL_1, 0xE0, 0xE0); CS(WCD_MICB3_TEST_CTL_1, 0xE0, 0xE0); CS(WCD_MICB4_TEST_CTL_1, 0xE0, 0xE0);
    CS(WCD_TX_3_4_TEST_BLK_EN2, 0x01, 0x00);
    CS(WCD_HPH_SURGE_EN, 0xC0, 0xC0);
    for (i = 0; i < 3; i++) CS((USHORT)(WCD_INTR_LEVEL_0 + i), 0xFF, 0);
    // mixer values of the UCM profile
    CS(WCD_ANA_TX_CH1, 0x1F, ADC_GAIN);
    CS(WCD_ANA_TX_CH3, 0x1F, ADC_GAIN);
    CS(WCD_TX_NEW_AMIC_MUX_CFG, 0x40, 0x00);   // "ADC3 MUX" = INP4
    return TRUE;
}

// SoundWire stream of ports 1 and 2 (drivers/soundwire/stream.c: sdw_program_port_params, sdw_notify_config, sdw_enable_disable_ports)
static BOOLEAN PortParams(ULONG bank, BOOLEAN enable)
{
    ULONG k, v[5];
    g.PortSet = TRUE;
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) {
        ULONG p = Ports[k].Port;
        CS(DP_PORTCTRL(p), 0x0F, 0);            // normal data, isochronous
        CS(DP_BLOCKCTRL1(p), 0xFF, 0);          // 1 bit per sample
        CS(DP_SAMPLECTRL1(p, bank), 0xFF, Ports[k].Si);
        CS(DP_OFFSETCTRL1(p, bank), 0xFF, Ports[k].Off);
        CS(DP_LANECTRL(p, bank), 0xFF, Ports[k].Lane);
        // Linux never reads these back. A difference is only stored (PortRegs0/1, Port2Regs0/1), it does not stop the test: the first run stopped here.
        Set(SWR, SWR_PORTN_CTRL(p, bank), 0xFFFFFFFF, (ULONG)Ports[k].Off << 8 | Ports[k].Si);
        Set(SWR, SWR_PORTN_LANE(p, bank), 0xFFFFFFFF, Ports[k].Lane);
        Set(SWR, SWR_PORTN_HCTRL(p, bank), 0xFFFFFFFF, 0xF0);
        Set(SWR, SWR_PORTN_BLOCK1(p), 0xFFFFFFFF, 0);
    }
    if (!BusWrite(g.Dev, SCP_HOST_CLK_DIV2(bank), 1)) return FALSE;     // wcd_bus_config
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) {
        ULONG p = Ports[k].Port;
        if (enable) {
            CS(DP_CHANNELEN(p, bank), 0xFF, 1);
            Set(SWR, SWR_PORTN_CTRL(p, bank), 0xFFu << 24, 1u << 24);
        }
        v[0] = Rd(SWR, SWR_PORTN_CTRL(p, bank)); v[1] = Rd(SWR, SWR_PORTN_LANE(p, bank)); v[2] = Rd(SWR, SWR_PORTN_HCTRL(p, bank)); v[3] = Rd(SWR, SWR_PORTN_BLOCK1(p)); v[4] = enable;
        Put(p == 1 ? (bank ? L"PortRegs1" : L"PortRegs0") : (bank ? L"Port2Regs1" : L"Port2Regs0"), REG_BINARY, v, sizeof v);
    }
    return !g.RemoteGone;
}
static BOOLEAN BankSwitch(ULONG to)             // qcom_swrm_pre_bank_switch, then the broadcast of the frame shape into the other bank
{
    ULONG i;
    Wr(SWR, SWR_FRAME_BANK(to), (Rd(SWR, SWR_FRAME_BANK(to)) & ~0xFFu) | FRAME_SHAPE);
    if (!BusWrite(BROADCAST, (USHORT)SCP_FRAMECTRL(to), FRAME_SHAPE)) return FALSE;
    for (i = 0; i < 20 && !g.RemoteGone; i++) { if ((Rd(SWR, SWR_MCP_STATUS) & 1) == to) return TRUE; Sleep(1); }
    return FALSE;
}
static BOOLEAN StreamOn(void)                   // sdw_prepare_stream, then sdw_enable_stream: two bank switches like Linux
{
    ULONG b = g.Bank0 = Rd(SWR, SWR_MCP_STATUS) & 1;
    PutU(L"StreamStep", 1); if (!PortParams(!b, FALSE)) return FALSE;
    PutU(L"StreamStep", 2); if (!BankSwitch(!b)) return FALSE;
    PutU(L"StreamStep", 3); if (!PortParams(b, TRUE)) return FALSE;
    PutU(L"StreamStep", 4); if (!BankSwitch(b)) return FALSE;
    PutU(L"StreamStep", 5); return TRUE;
}
static void StreamOff(void)                     // sdw_disable_stream: the other bank has no channel enabled
{
    ULONG b = Rd(SWR, SWR_MCP_STATUS) & 1, k; UCHAR c, d;
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) { BusWrite(g.Dev, (USHORT)DP_CHANNELEN(Ports[k].Port, !b), 0); Set(SWR, SWR_PORTN_CTRL(Ports[k].Port, !b), 0xFFu << 24, 0); }
    BankSwitch(!b);
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) { BusWrite(g.Dev, (USHORT)DP_CHANNELEN(Ports[k].Port, b), 0); Set(SWR, SWR_PORTN_CTRL(Ports[k].Port, b), 0xFFu << 24, 0); }
    if (CodecRead(DP_CHANNELEN(1, 0), &c) && CodecRead(DP_CHANNELEN(2, 0), &d)) PutU(L"ChannelAfter", c | (ULONG)d << 8);
}

// Decimator 1 with the top microphone: input SWR_MIC4 counts as a digital microphone in the Linux TX macro of this chip (version 9),
// so it gets the zero gate step, 40 ms to unmute and the same 300 ms to the final high pass (tx_macro_enable_dec).
static BOOLEAN Dec1On(void)
{
    ULONG d = TXM_DEC1;
    g.Path1On = TRUE;
    Top(1, Set(TX, TXM_SWR_DMIC0_CTL, 0x0E, 0)); Top(2, Set(TX, TXM_TX0_PATH_CFG0 + d, 0x06, 0)); Top(3, Set(TX, TXM_TX0_PATH_CTL + d, 0x10, 0x10));
    Top(4, Set(TX, TXM_TX0_PATH_CTL + d, 0x20, 0x20));
    Set(TX, TXM_TX0_PATH_SEC2 + d, 0x01, 0x00);
    Sleep(1);
    g.Hpf1 = (UCHAR)(Rd(TX, TXM_TX0_PATH_CFG0 + d) >> 5 & 3); PutU(L"HighPass1", g.Hpf1);
    if (g.Hpf1 != HPF_150HZ) {
        Set(TX, TXM_TX0_PATH_CFG0 + d, 0x60, HPF_150HZ << 5);
        Set(TX, TXM_TX0_PATH_SEC2 + d, 0x03, 0x02);
        Set(TX, TXM_TX0_PATH_SEC2 + d, 0x03, 0x00);
        Set(TX, TXM_TX0_PATH_SEC2 + d, 0x03, 0x01);
        Sleep(6);
    }
    Wr(TX, TXM_TX0_VOL_CTL + d, Rd(TX, TXM_TX0_VOL_CTL + d));
    return TRUE;
}

// Capture path, in the order DAPM powers it: supplies (MIC BIAS1, MIC BIAS3), muxes (TX DEC0/1 MUX), mixers (ADC1/ADC3 REQ and MIXER), ADCs
static BOOLEAN PathOn(void)
{
    g.CodecOn = TRUE;
    // wcd938x_micbias_control MICB_ENABLE
    CS(WCD_CDC_DIG_CLK_CTL, 0xF0, 0xF0);
    CS(WCD_CDC_ANA_CLK_CTL, 0x10, 0x10);
    CS(WCD_CDC_ANA_TX_CLK_CTL, 0x01, 0x01);
    CS(WCD_ANA_MICB1, 0xC0, 0x40);
    CS(WCD_ANA_MICB3, 0xC0, 0x40);
    Sleep(1);
    // tx_macro_enable_dec PRE_PMU and POST_PMU (an analog microphone: no zero gate step, 100 ms to unmute, 300 ms to the final high pass)
    g.PathOn = TRUE;
    if (!Set(TX, TXM_TX0_PATH_CFG0, 0x06, 0) || !Set(TX, TXM_TX0_PATH_CTL, 0x10, 0x10) || !Set(TX, TXM_TX0_PATH_CTL, 0x20, 0x20)) return FALSE;
    g.Hpf = (UCHAR)(Rd(TX, TXM_TX0_PATH_CFG0) >> 5 & 3); PutU(L"HighPass", g.Hpf);
    if (g.Hpf != HPF_150HZ) {
        Set(TX, TXM_TX0_PATH_CFG0, 0x60, HPF_150HZ << 5);
        Set(TX, TXM_TX0_PATH_SEC2, 0x03, 0x02);
        Set(TX, TXM_TX0_PATH_SEC2, 0x03, 0x01);
        Sleep(6);
    }
    Wr(TX, TXM_TX0_VOL_CTL, Rd(TX, TXM_TX0_VOL_CTL));   // gain again after the decimator is on
    if (!Dec1On()) return FALSE;
    // wcd938x_adc_enable_req PRE_PMU, ADC mode normal: ADC1, then ADC3
    CS(WCD_CDC_REQ_CTL, 0x02, 0x02);
    CS(WCD_CDC_REQ_CTL, 0x01, 0x00);
    CS(WCD_ANA_TX_CH2, 0x40, 0x40);
    CS(WCD_CDC_TX_ANA_MODE_0_1, 0x0F, 0x03);
    CS(WCD_CDC_DIG_CLK_CTL, 0x10, 0x10);
    CS(WCD_ANA_TX_CH2, 0x40, 0x00);
    CS(WCD_ANA_TX_CH4, 0x40, 0x40);
    CS(WCD_CDC_TX_ANA_MODE_2_3, 0x0F, 0x03);
    CS(WCD_CDC_DIG_CLK_CTL, 0x40, 0x40);
    CS(WCD_ANA_TX_CH4, 0x40, 0x00);
    // wcd938x_tx_swr_ctrl PRE_PMU: 9.6 MHz for ADC_NORMAL in both banks
    CS(WCD_SWR_TX_CLK_RATE, 0xFF, 0x00);
    // wcd938x_codec_enable_adc PRE_PMU
    CS(WCD_CDC_ANA_CLK_CTL, 0x08, 0x08);
    CS(WCD_CDC_ANA_CLK_CTL, 0x10, 0x10);
    // unmute (mute_stream at the end of prepare)
    return Set(TX, TXM_TX0_PATH_CTL, 0x10, 0x00);     // decimator 1 is unmuted by the recording loop after 40 ms, like Linux
}
static void HighPassFinal(ULONG d, UCHAR hpf)   // tx_macro_tx_hpf_corner_freq_callback; d = 0 or TXM_DEC1
{
    if (hpf == HPF_150HZ) return;
    Set(TX, TXM_TX0_PATH_CFG0 + d, 0x60, (ULONG)hpf << 5);
    Set(TX, TXM_TX0_PATH_SEC2 + d, 0x03, 0x02);
    if (d) Set(TX, TXM_TX0_PATH_SEC2 + d, 0x03, 0x00);
    Set(TX, TXM_TX0_PATH_SEC2 + d, 0x03, 0x01);
}
static void PathOff(void)                       // power down in reverse: ADC, mixers, decimator, micbias
{
    UCHAR c;
    if (g.CodecOn && CodecRead(WCD_ANA_MICB1, &c)) {     // the bus still works
        CodecSet(WCD_CDC_ANA_CLK_CTL, 0x08, 0x00);
        CodecSet(WCD_CDC_TX_ANA_MODE_0_1, 0x0F, 0x00);
        CodecSet(WCD_CDC_DIG_CLK_CTL, 0x10, 0x00);
        CodecSet(WCD_CDC_TX_ANA_MODE_2_3, 0x0F, 0x00);
        CodecSet(WCD_CDC_DIG_CLK_CTL, 0x40, 0x00);
        CodecSet(WCD_CDC_ANA_CLK_CTL, 0x10, 0x00);
        CodecSet(WCD_ANA_MICB3, 0xC0, 0x00);
        CodecSet(WCD_ANA_MICB1, 0xC0, 0x00);
    }
    if (g.Path1On) { Set(TX, TXM_TX0_PATH_CTL + TXM_DEC1, 0x10, 0x10); Set(TX, TXM_TX0_PATH_CTL + TXM_DEC1, 0x20, 0); Set(TX, TXM_TX0_PATH_CFG0 + TXM_DEC1, 0x06, 0); }
    if (g.PathOn) { Set(TX, TXM_TX0_PATH_CTL, 0x10, 0x10); Set(TX, TXM_TX0_PATH_CTL, 0x20, 0); Set(TX, TXM_TX0_PATH_CFG0, 0x06, 0); }
}

// UCM values: TX SMIC MUX0 = ADC0, TX SMIC MUX1 = SWR_DMIC0 (= SWR_MIC4), TX DEC0/1 MUX = SWR_MIC, DEC MODE default, volume 94, 48 kHz
static BOOLEAN MacroMixer(void)
{
    BOOLEAN ok = TRUE;
    ok &= Set(TX, TXM_ADC_MUX0_CFG0, 0x0F, 1);
    ok &= Set(TX, TXM_TX0_PATH_CFG0, 0x80, 0);  // not a digital microphone
    ok &= Set(TX, TXM_ADC_MUX0_CFG1, 0x03, 1);
    ok &= Set(TX, TXM_TX0_VOL_CTL, 0xFF, DEC_GAIN);
    ok &= Set(TX, TXM_TX0_PATH_CTL, 0x0F, 4);   // tx_macro_hw_params
    Top(5, Set(TX, TXM_ADC_MUX1_CFG0, 0x0F, 5));
    Top(6, Set(TX, TXM_TX0_PATH_CFG0 + TXM_DEC1, 0x80, 0x80));    // tx_macro_update_smic_sel_v9: inputs from SWR_MIC4 up count as digital
    Top(7, Set(TX, TXM_ADC_MUX1_CFG1, 0x03, 1));
    Top(8, Set(TX, TXM_TX0_VOL_CTL + TXM_DEC1, 0xFF, DEC_GAIN));
    Top(9, Set(TX, TXM_TX0_PATH_CTL + TXM_DEC1, 0x0F, 4));
    return ok;
}

static void Snapshot(PCWSTR codecName, PCWSTR busName)
{
    static const USHORT reg[] = { WCD_ANA_MICB1, WCD_ANA_TX_CH1, WCD_ANA_TX_CH2, WCD_CDC_ANA_CLK_CTL, WCD_CDC_DIG_CLK_CTL, WCD_CDC_ANA_TX_CLK_CTL,
        WCD_CDC_TX_ANA_MODE_0_1, WCD_CDC_REQ_CTL, WCD_SWR_TX_CLK_RATE, WCD_CDC_AMIC_CTL, WCD_SLEEP_CTL, WCD_ANA_BIAS,
        DP1_PORTCTRL, DP1_BLOCKCTRL1, DP1_CHANNELEN(0), DP1_SAMPLECTRL1(0), DP1_OFFSETCTRL1(0), DP1_LANECTRL(0),
        DP1_CHANNELEN(1), DP1_SAMPLECTRL1(1), DP1_OFFSETCTRL1(1), DP1_LANECTRL(1), SCP_FRAMECTRL(0), SCP_FRAMECTRL(1) };
    ULONG i, v[RTL_NUMBER_OF(reg)], m[16]; UCHAR c;
    for (i = 0; i < RTL_NUMBER_OF(reg); i++) v[i] = (ULONG)reg[i] << 16 | (CodecRead(reg[i], &c) ? c : 0x100u);
    Put(codecName, REG_BINARY, v, sizeof v);
    m[0] = Rd(SWR, SWR_MCP_STATUS); m[1] = Rd(SWR, SWR_PORT_CTRL(0)); m[2] = Rd(SWR, SWR_PORT_LANE(0)); m[3] = Rd(SWR, SWR_PORT_CTRL(1)); m[4] = Rd(SWR, SWR_PORT_LANE(1));
    m[5] = Rd(SWR, SWR_PORT_BLOCK1); m[6] = Rd(SWR, SWR_INT_STATUS); m[7] = Rd(SWR, SWR_SLV_STATUS);
    m[8] = Rd(TX, TXM_ADC_MUX0_CFG0); m[9] = Rd(TX, TXM_ADC_MUX0_CFG1); m[10] = Rd(TX, TXM_TX0_PATH_CTL); m[11] = Rd(TX, TXM_TX0_PATH_CFG0);
    m[12] = Rd(TX, TXM_TX0_VOL_CTL); m[13] = Rd(TX, TXM_TX0_PATH_SEC2); m[14] = Rd(TX, TXM_TX0_PATH_SEC7); m[15] = g.CmdErrors;
    Put(busName, REG_BINARY, m, sizeof m);
    { static const USHORT r2[] = { WCD_ANA_MICB3, WCD_ANA_TX_CH3, WCD_ANA_TX_CH4, WCD_CDC_TX_ANA_MODE_2_3, WCD_TX_NEW_AMIC_MUX_CFG,
          DP_CHANNELEN(2, 0), DP_SAMPLECTRL1(2, 0), DP_OFFSETCTRL1(2, 0), DP_LANECTRL(2, 0), DP_CHANNELEN(2, 1), DP_SAMPLECTRL1(2, 1), DP_OFFSETCTRL1(2, 1), DP_LANECTRL(2, 1) };
      ULONG w[RTL_NUMBER_OF(r2) + 9];
      for (i = 0; i < RTL_NUMBER_OF(r2); i++) w[i] = (ULONG)r2[i] << 16 | (CodecRead(r2[i], &c) ? c : 0x100u);
      w[i++] = Rd(SWR, SWR_PORTN_CTRL(2, 0)); w[i++] = Rd(SWR, SWR_PORTN_LANE(2, 0)); w[i++] = Rd(SWR, SWR_PORTN_CTRL(2, 1)); w[i++] = Rd(SWR, SWR_PORTN_LANE(2, 1));
      w[i++] = Rd(TX, TXM_ADC_MUX1_CFG0); w[i++] = Rd(TX, TXM_ADC_MUX1_CFG1); w[i++] = Rd(TX, TXM_TX0_PATH_CTL + TXM_DEC1); w[i++] = Rd(TX, TXM_TX0_PATH_CFG0 + TXM_DEC1);
      w[i++] = Rd(TX, TXM_TX0_VOL_CTL + TXM_DEC1);
      Put(codecName[5] == 'A' ? L"TopActive" : L"TopRecording", REG_BINARY, w, sizeof w); }
}

// Loudness of each channel per half second: root mean square, peak, mean (as signed), and how many samples differ from the one before.
static ULONG Root(ULONGLONG x) { ULONGLONG r = 0, b = 1ULL << 62; while (b > x) b >>= 2; while (b) { if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return (ULONG)r; }
static void Measure(void)
{
    ULONG w, c, i, n = PERIOD / 4 * WINDOW, stat[PERIODS / WINDOW][CHANNELS][4];
    for (w = 0; w < PERIODS / WINDOW; w++) for (c = 0; c < CHANNELS; c++) {
        const short *s = g.Rec + (SIZE_T)w * n * CHANNELS + c; ULONGLONG sq = 0; LONGLONG sum = 0; ULONG peak = 0, moves = 0;
        for (i = 0; i < n; i++) {
            LONG x = s[i * CHANNELS]; ULONG a = (ULONG)(x < 0 ? -x : x);
            sq += (ULONGLONG)((LONGLONG)x * x); sum += x; if (a > peak) peak = a; if (i && x != s[(i - 1) * CHANNELS]) moves++;
        }
        stat[w][c][0] = Root(sq / n); stat[w][c][1] = peak; stat[w][c][2] = (ULONG)(LONG)(sum / (LONG)n); stat[w][c][3] = moves;
    }
    Put(L"Loudness", REG_BINARY, stat, sizeof stat);
}

static NTSTATUS SaveWav(void)
{
    struct { char Riff[4]; ULONG Size; char Wave[4], Fmt[4]; ULONG FmtSize; USHORT Tag, Channels; ULONG Rate, Bytes; USHORT Align, Bits; char Data[4]; ULONG DataSize; } h =
        { { 'R', 'I', 'F', 'F' }, 36 + REC_SIZE, { 'W', 'A', 'V', 'E' }, { 'f', 'm', 't', ' ' }, 16, 1, CHANNELS, RATE, RATE * CHANNELS * 2, CHANNELS * 2, 16, { 'd', 'a', 't', 'a' }, REC_SIZE };
    UNICODE_STRING n; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE f; NTSTATUS s;
    _Static_assert(sizeof h == 44, "size");
    RtlInitUnicodeString(&n, WAV_PATH);
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    s = ZwCreateFile(&f, GENERIC_WRITE | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, 0, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0);
    if (!NT_SUCCESS(s)) return s;
    s = ZwWriteFile(f, NULL, NULL, NULL, &io, &h, sizeof h, NULL, NULL);
    if (NT_SUCCESS(s)) s = ZwWriteFile(f, NULL, NULL, NULL, &io, g.Rec, REC_SIZE, NULL, NULL);
    ZwClose(f);
    return s;
}

// Returns 100 when 5 seconds were recorded, otherwise 200 + the step that failed.
static ULONG Record(void)
{
    static const USHORT reg[] = { 0x3403, 0x3404, 0x34B0 };     // chip ID, fuse
    ULONG i, v[2]; LONG r; NTSTATUS s; UCHAR c; BOOLEAN unmuted = FALSE, unmuted1 = FALSE, final = FALSE, snap = FALSE;
    Stage(1);
    if (KeQueryInterruptTime() < MIN_UPTIME_S * 10000000ULL) return 201;
    if (!MapBlock(TLMM)) return 201;
    v[0] = Rd(TLMM, 0); v[1] = Rd(TLMM, 4); Put(L"ResetPinBefore", REG_BINARY, v, 8);
    if (v[0] & 0x3C) return 201;                // not a plain GPIO: somebody uses the pin for something else
    Stage(2); s = Memory(); PutU(L"MemoryStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) return 202;
    Stage(3); r = g.Api.Open(&g.Cfg, &g.Handle); PutU(L"OpenResult", (ULONG)r);
    if (r || !g.Handle) { g.Handle = NULL; return 203; }
    if (!WaitFor(W_CONNECT, 5000)) return 203;
    for (i = 0; i < FIRST_INTENTS; i++) AddIntent(g.Handle, INTENT_SIZE);
    Stage(4); if (!Cmd(APR_SVC_CORE, CORE_GET_STATE, NULL, 0, CORE_STATE_RSP) || !g.Answer[0]) return 204;
    Stage(5); if (!Vote(0) || !Vote(1)) return 205;
    Stage(6); for (i = 0; i < 2; i++) { g.ClockOn[i] = TRUE; if (!Clock(i, 19200000)) return 206; }
    Stage(7); if (!PinsOn()) return 207;
    Stage(8); if (!MacrosOn()) return 208;
    Stage(9); if (!BusFound()) return 209;
    Stage(10); if (!CodecReset()) return 210;
    Stage(11); if (!MapBlock(CGCR)) return 211;
    if (!BusOn()) { BusState(L"BusFailed"); return 211; }
    Stage(12); g.Dev = FindCodec(); BusState(L"BusRunning");
    if (!g.Dev) return 212;
    Stage(13);
    for (i = 0; i < RTL_NUMBER_OF(reg); i++) {
        if (!CodecRead(reg[i], &c)) return 213;
        v[0] = c; if (i == 0 && c != 0x0D) return 213; if (i == 1 && c != 0x01) return 213;
    }
    Stage(14); i = CodecInit(); PutU(L"Mismatches", g.Mismatches); Put(L"CodecWrites", REG_BINARY, g.WriteLog, g.Writes * 4);
    if (!i || !MacroMixer()) return 214;
    Stage(15); i = StreamOn(); BusState(L"BusStream"); Put(L"CodecWrites", REG_BINARY, g.WriteLog, g.Writes * 4);
    if (!i) return 215;
    Stage(16); if (!PortConfig()) return 216;
    g.PortOn = TRUE; if (!Port(AFE_PORT_START)) return 216;
    Stage(17); i = PathOn(); PutU(L"Mismatches", g.Mismatches); Put(L"CodecWrites", REG_BINARY, g.WriteLog, g.Writes * 4);
    if (!i) return 217;
    Snapshot(L"CodecActive", L"BusActive");
    Stage(18); if (!MemMap()) return 218;
    Stage(19); if (!StreamOpen()) return 219;
    Stage(20); if (!DeviceOpen()) return 220;
    Stage(21); if (!Route()) return 221;
    Stage(22); if (!Encoder()) return 222;
    Stage(23);                                  // from here on the ADSP writes into our memory
    g.Start = g.LastDone = KeQueryInterruptTime();
    while (g.Sent < SLOTS) if (!Read()) return 223;
    if (!StreamRun()) return 223;
    Stage(24);
    while (g.Copied < PERIODS) {
        ULONG k = g.Copied % SLOTS, ms = (ULONG)((KeQueryInterruptTime() - g.Start) / 10000);
        if (!unmuted1 && ms >= 40) { unmuted1 = TRUE; Top(10, Set(TX, TXM_TX0_PATH_CTL + TXM_DEC1, 0x10, 0x00)); }     // tx_macro_mute_update_callback
        if (!unmuted && ms >= 100) { unmuted = TRUE; Set(TX, TXM_TX0_PATH_CTL, 0x10, 0x00); }
        if (!final && ms >= 300) { final = TRUE; HighPassFinal(0, g.Hpf); HighPassFinal(TXM_DEC1, g.Hpf1); }
        if (g.Copied == g.Done) { if (!WaitFor(W_READ, 1000)) return 224; continue; }
        RtlCopyMemory((UCHAR *)g.Rec + (SIZE_T)g.Copied * PERIOD, g.Shared + GUARD + k * SLOT + g.Got[k].Offset, min(g.Got[k].Size, PERIOD));
        g.Copied++;
        if (g.Sent < PERIODS && !Read()) return 224;
        if (!snap && g.Copied == PERIODS / 2) { snap = TRUE; Snapshot(L"CodecRecording", L"BusRecording"); }
    }
    return 100;
}

// Everything back in reverse order, as Linux does when recording stops.
static void Undo(void)
{
    ULONG i; BOOLEAN unused = !g.RemoteGone;    // the ADSP no longer uses our memory
    Stage(30); if (g.StreamOpen && !CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_CLOSE, NULL, 0, 0)) unused = FALSE;
    Stage(31); if (g.CoppOpen) CmdPort(APR_SVC_ADM, PORT_MIC, g.Copp, ADM_CLOSE, NULL, 0, 0);
    Stage(32); if (g.Mapped && (!unused || !g.MapHandle || !Cmd(APR_SVC_ASM, ASM_MEM_UNMAP, &g.MapHandle, sizeof g.MapHandle, 0))) unused = FALSE;
    Stage(33); PathOff();
    Stage(34); if (g.PortSet) StreamOff();
    Stage(35); if (g.PortOn) Port(AFE_PORT_STOP);
    Stage(36); if (g.BusOn) { BusState(L"BusEnd"); Wr(SWR, SWR_COMP_CFG, 0); Wr(SWR, SWR_BUS_CTRL, 0); (void)Rd(SWR, SWR_COMP_STATUS); }
    Stage(37);
    for (i = g.Olds; i--;) { Wr(g.Old[i].Block, g.Old[i].Off, g.Old[i].Old); (void)Rd(g.Old[i].Block, g.Old[i].Off); }     // the read makes sure the write has arrived
    if (g.Map[TLMM]) { ULONG v[2]; v[0] = Rd(TLMM, 0); v[1] = Rd(TLMM, 4); Put(L"ResetPinAfter", REG_BINARY, v, sizeof v); }
    for (i = 0; i < BLOCKS; i++) if (g.Map[i]) { MmUnmapIoSpace((PVOID)g.Map[i], Block[i].Size); g.Map[i] = NULL; }
    Stage(38); for (i = 2; i--;) if (g.ClockOn[i]) Clock(i, 0);
    Stage(39);
    for (i = 2; i--;) if (g.Voted[i]) { ULONG v[2] = { 3 + i, 0 }; v[1] = g.Vote[i]; Cmd(APR_SVC_AFE, AFE_DEVOTE, v, sizeof v, 0); }
    Stage(40); if (unused && !MemoryFree()) unused = FALSE;
    PutU(L"MemoryKept", !unused);               // 1: memory, mapping and power stay until the restart, because the ADSP might still write
}

static void Run(void *ctx)
{
    ULONG r; NTSTATUS s;
    UNREFERENCED_PARAMETER(ctx);
    r = Record(); PutU(L"RecordResult", r);
    Undo();
    PutU(L"BuffersSent", g.Sent); PutU(L"BuffersDone", g.Done); PutU(L"BuffersCopied", g.Copied); PutU(L"ReadError", g.ReadError);
    PutU(L"FirstMs", g.FirstMs); PutU(L"MaxGapMs", g.MaxGapMs); PutU(L"CmdErrors", g.CmdErrors); PutU(L"Mismatches", g.Mismatches);
    PutU(L"RxCount", g.RxCount); PutU(L"TxAbort", (ULONG)g.TxAbort); PutU(L"Dropped", (ULONG)g.Dropped); PutU(L"RemoteGone", (ULONG)g.RemoteGone);
    if (r == 100) { Measure(); s = SaveWav(); PutU(L"WavStatus", (ULONG)s); }
    if (g.Rec) { ExFreePool(g.Rec); g.Rec = NULL; }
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
    PutU(L"RecordResult", 0); Stage(0);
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
