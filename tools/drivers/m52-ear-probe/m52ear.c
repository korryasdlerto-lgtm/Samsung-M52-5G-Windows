// SPDX-License-Identifier: BSD-2-Clause
// m52ear: test driver. Plays a 1 kHz tone for 3 seconds on the earpiece (the small speaker at the top, used for calls) and puts
// everything back. Path and all values follow the working Linux port (26.09): memory -> ASM -> ADM -> ADSP port RX_CODEC_DMA_RX_0
// -> RX macro interpolator 0 (ear mode, class H) -> SoundWire RX bus ports 1 (HPH_L) and 2 (class H) -> RX device of the WCD9385
// -> RDAC3 -> EAR PA (gain 4 = 0 dB). The codec registers are reached only through its TX device on the TX bus, like in m52mic.
// See README.md. Loaded by hand (sc start m52ear). Results: HKLM\SYSTEM\CurrentControlSet\Services\m52ear\Result.
// No unload routine: GLINK keeps pointers to the callbacks until a restart.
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
#define CLK_TX_MCLK      0x30C                  // both 19.2 MHz; the phone's device tree gives the RX macro the same two clocks
#define CLK_TX_NPL       0x30D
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
#define PORT_EAR         0xB030                 // RX_CODEC_DMA_RX_0, the port the Linux port plays the earpiece on

// Linux values: the card forces 48 kHz, 16 bit, 2 channels on the port (sm8250_be_hw_params_fixup); interpolator 0 takes channel 0.
#define CHANNELS   2
#define RATE       48000
#define EAR_GAIN   4                            // "EAR_PA Volume" 4 = 0 dB (0 = +6 dB ... 16 = -18 dB); Linux heard the tone first at 4
#define AMPLITUDE  24000                        // tone at -2.7 dB of full scale (3x the first run, which was 8000 = -12 dB)
// SoundWire RX ports as in the Linux device tree (kodiak swr0, also set in the phone's tree):
// port 1 (HPH): word length 1, sample interval 3, offsets 0/0, lane 1, no hstart/hstop, no block packing;
// port 2 (class H): word length 7, sample interval 0x3F, offsets 0/0, lane 0, hstart 3, hstop 6, block packing mode 0.
// Each port carries one channel (bit 0: "HPHL Switch" and "CLSH Switch").
static const struct { UCHAR Port, Si, Off1, Off2, Lane, Word, Hctrl, Pack; } Ports[] = {
    { 1, 0x03, 0, 0, 1, 1, 0xF0, 0xFF }, { 2, 0x3F, 0, 0, 0, 7, 0x63, 0x00 } };

// Playback: 20 ms buffers, 8 of them with the ADSP at a time; 500 with the tone (10 s), then 10 with silence.
#define PERIOD     (RATE / 50 * CHANNELS * 2)   // 3840 bytes
#define FRAMES     (RATE / 50)
#define SLOT       4096
#define SLOTS      8
#define TONE       500
#define PERIODS    510
#define GUARD      0x10000                      // pages before and after, mapped for the system MMU but never given to the ADSP
#define SHARED_SIZE (SLOT * SLOTS)
#define TOTAL_SIZE (SHARED_SIZE + 2 * GUARD)
C_ASSERT(PERIOD <= SLOT && SHARED_SIZE % 4096 == 0 && FRAMES % 48 == 0);
// one period of 1 kHz at 48 kHz, amplitude AMPLITUDE (24000)
static const short Sine[48] = { 0, 3133, 6212, 9184, 12000, 14610, 16971, 19040, 20785, 22173, 23182, 23795, 24000, 23795, 23182, 22173,
    20785, 19040, 16971, 14610, 12000, 9184, 6212, 3133, 0, -3133, -6212, -9184, -12000, -14610, -16971, -19040,
    -20785, -22173, -23182, -23795, -24000, -23795, -23182, -22173, -20785, -19040, -16971, -14610, -12000, -9184, -6212, -3133 };

// Register blocks. All but TLMM belong to the audio block (LPASS) and answer only while the ADSP keeps it powered and clocked.
enum { TLMM, PIN0, PIN1, PIN2, PIN14, PIN3, PIN4, PIN5, SLEW, VA, TX, CGCR, SWR, RXM, SWRX, BLOCKS };
static const struct { ULONG Phys, Size; } Block[BLOCKS] = {
    { 0x0F153000, 0x1000 },                     // GPIO 83, codec reset, active low
    { 0x033C0000, 0x1000 }, { 0x033C1000, 0x1000 }, { 0x033C2000, 0x1000 }, { 0x033CE000, 0x1000 },    // SoundWire TX clock, data 0-2
    { 0x033C3000, 0x1000 }, { 0x033C4000, 0x1000 }, { 0x033C5000, 0x1000 },                            // SoundWire RX clock, data 0-1
    { 0x0355A000, 0x1000 }, { 0x03370000, 0x1000 }, { 0x03220000, 0x1000 }, { 0x032A9000, 0x1000 }, { 0x03230000, 0x2000 },
    { 0x03200000, 0x1000 }, { 0x03210000, 0x2000 } };                                                    // RX macro, SoundWire RX master
#define GATE_TX 0xA8                            // software clock gating of the two SoundWire masters (LPASS_AUDIO_SWR_TX/RX_CGCR)
#define GATE_RX 0xA0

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
#define SWR_PORTN_CTRL(p, b)   (0x1124 + 0x100 * ((p) - 1) + 0x40 * (b))  // channel mask << 24 | offset2 << 16 | offset1 << 8 | sample interval
#define SWR_PORTN_LANE(p, b)   (0x1128 + 0x100 * ((p) - 1) + 0x40 * (b))
#define SWR_PORTN_BLOCK1(p)    (0x112C + 0x100 * ((p) - 1))                // bits per sample - 1
#define SWR_PORTN_HCTRL(p, b)  (0x1134 + 0x100 * ((p) - 1) + 0x40 * (b))
#define SWR_PORTN_BLOCK3(p, b) (0x1138 + 0x100 * ((p) - 1) + 0x40 * (b))  // block packing mode
#define FRAME_SHAPE      (1u << 3 | 7)          // 50 rows, 16 columns
#define MAX_DEVICES      11
#define TX_ID1           0x01170223             // Qualcomm 0x0217, part 0x010D, unique ID 3: the TX side of the WCD938x
#define RX_ID1           0x01170224             // unique ID 4: its RX side (codec@0,4 in the device tree)
#define CODEC_ID2        0x0000000D
#define BROADCAST        15

// SoundWire registers of the codec's devices (include/linux/soundwire/sdw_registers.h)
#define SCP_FRAMECTRL(b)     (0x60 + 0x10 * (b))
#define SCP_HOST_CLK_DIV2(b) (0xE0 + 0x10 * (b))
#define DP_PORTCTRL(p)       (0x100 * (p) + 0x02)
#define DP_BLOCKCTRL1(p)     (0x100 * (p) + 0x03)
#define DP_CHANNELEN(p, b)   (0x100 * (p) + 0x20 + 0x10 * (b))
#define DP_SAMPLECTRL1(p, b) (0x100 * (p) + 0x22 + 0x10 * (b))
#define DP_OFFSETCTRL1(p, b) (0x100 * (p) + 0x24 + 0x10 * (b))
#define DP_LANECTRL(p, b)    (0x100 * (p) + 0x28 + 0x10 * (b))

// WCD938x registers (sound/soc/codecs/wcd938x.h, wcd-clsh-v2.c)
#define WCD_ANA_BIAS         0x3001
#define WCD_ANA_RX_SUPPLIES  0x3008             // bit 0 RX bias, 1 regulator mode, 2 flyback level, 3 buck level, 6 flyback, 7 buck
#define WCD_ANA_HPH          0x3009
#define WCD_ANA_EAR          0x300A             // bit 7 EAR PA
#define WCD_ANA_EAR_COMP     0x300B             // bit 7 gain override, bits 6:2 gain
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
#define WCD_CLASSH_MODE_2    0x3098
#define WCD_CLASSH_MODE_3    0x3099
#define WCD_FLYBACK_EN       0x30A4             // bit 2 current detection
#define WCD_FLYBACK_VNEG_CTRL_1 0x30A5
#define WCD_FLYBACK_VNEG_CTRL_4 0x30A8
#define WCD_FLYBACK_VNEGDAC_CTRL_2 0x30AF
#define WCD_RX_BIAS_HPH_LOWPOWER 0x30BF
#define WCD_RX_BIAS_FLYB_BUFF 0x30C7
#define WCD_HPH_PA_CTL1      0x30D1
#define WCD_HPH_REFBUFF_UHQA 0x30DD
#define WCD_HPH_SURGE_EN     0x30E2
#define WCD_EAR_DAC_CON      0x30EC             // bit 7 sample edge
#define WCD_SLEEP_CTL        0x3103
#define WCD_AUX_AUXPA        0x3128             // bit 4 clock
#define WCD_LDORXTX_CONFIG   0x312A
#define WCD_RDAC_GAIN_CTL    0x3132
#define WCD_HPH_NEW_INT_PA_MISC2 0x3138
#define WCD_RDAC_HD2_CTL_L   0x3140
#define WCD_RDAC_HD2_CTL_R   0x3141
#define WCD_TXFE_STG2MAIN_ULP 0x31DF
#define WCD_TXFE_STG2CASC_ULP 0x31E1
#define WCD_CDC_ANA_CLK_CTL  0x3408             // bit 0 RX clock, bit 1 RX divide by 2
#define WCD_CDC_DIG_CLK_CTL  0x3409             // bit 0 RXD0
#define WCD_CDC_RX0_CTL      0x340D             // bit 6 DEM dither, also RX1 0x340E and RX2 0x340F
#define WCD_CDC_DMIC_CTL     0x345B
#define WCD_CDC_HPH_GAIN_CTL 0x344E             // bit 2 HPHL RX
#define WCD_CDC_EAR_PATH_CTL 0x3450             // bit 0: 0 = RDAC3 from RX1, 1 = from AUX
#define WCD_PDM_WD_CTL0      0x3465
#define WCD_INTR_LEVEL_0     0x3474
#define WCD_TX_REQ_FB_CTL_0  0x34D0

// RX macro registers (sound/soc/codecs/lpass-rx-macro.c), interpolator 0 = HPHL, used for the earpiece in ear mode
#define RXM_HPHL_COMP_LUT    0x028              // bit 7 LUT bypass
#define RXM_MCLK_CONTROL     0x100              // bits 1:0 MCLK and MCLK2
#define RXM_FS_CNT_CONTROL   0x104              // bit 0 enable, bit 1 clear
#define RXM_SWR_CONTROL      0x108              // bit 0 clock, bit 1 reset
#define RXM_INT0_CFG0        0x180              // bits 3:0 input 0 of interpolator 0: 5 = RX0
#define RXM_CLSH_CRC         0x200              // bit 0 class H clock
#define RXM_CLSH_DECAY_CTRL  0x208
#define RXM_CLSH_HPH_V_PA    0x20C
#define RXM_CLSH_K1_MSB      0x21C
#define RXM_CLSH_K1_LSB      0x220
#define RXM_RX0_PATH_CTL     0x400              // bits 3:0 rate (4 = 48 kHz), 4 mute, 5 clock, 6 reset
#define RXM_RX0_PATH_CFG0    0x404              // bit 3 look ahead delay, bit 6 class H
#define RXM_RX0_PATH_CFG1    0x408              // bit 0 DEM input (1 = CLSH_DSM_OUT), bit 1 ear select
#define RXM_RX0_PATH_CFG2    0x40C              // bits 1:0 high pass
#define RXM_RX0_PATH_CFG3    0x410              // bits 1:0 DC coefficient
#define RXM_RX0_VOL_CTL      0x414
#define RXM_RX0_PATH_SEC7    0x434              // bits 2:0 DSM output delay
#define RXM_RX0_DSM_CTL      0x440              // bit 0 DSM clock
#define RXM_COMPANDER0_CTL7  0x81C              // bit 5 low power mode
#define HPH_LOHIFI           4                  // "RX HPH Mode" CLS_H_LOHIFI

#define MIN_UPTIME_S 180
#define INTENT_SIZE 1024
#define FIRST_INTENTS 8
#define MAX_INTENTS 32                          // also the size of the receive ring, so it cannot overflow
#define MAX_CMDS 32
#define MAX_UNDO 128
#define MAX_WRITES 256

typedef struct {                                // one SoundWire master and the codec device on it
    ULONG Blk, Gate, Id1, Dev, Depth, CmdErrors, Bank0;
    UCHAR ReadId, WriteId;
    BOOLEAN On;
} BUS;
enum { TXB, RXB };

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
    struct { APR_HDR H; ULONG P[8]; } Wr[SLOTS];        // write requests handed over; a slot is used again only after its answer
    ULONG Sent, Done, Mark, WriteError, FirstMs, MaxGapMs; ULONGLONG Start, LastDone;
    HANDLE Key;
    // shared memory
    SMMU_DDI Smmu; SMMU_BANKS Banks; PMDL Mdl; UCHAR *Shared; void *Space, *Assoc, *Range;
    BOOLEAN Powered, Active, Backed, Mapped, StreamOpen, CoppOpen; ULONG Address, MapHandle; USHORT Copp;
    volatile UCHAR *Global, *Bank;
    // buses and codec
    volatile UCHAR *Map[BLOCKS];
    BUS Bus[2];
    ULONG Mismatches, Writes, WriteLog[MAX_WRITES];
    // what has to be undone
    ULONG Vote[2]; BOOLEAN Voted[2], ClockOn[2], PortSet, PortOn, RxClkOn, InterpOn, DacOn, PaOn;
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
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "m52ear: stage %lu\n", s);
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
                if (hd.Opcode == ASM_WRITE_DONE) {      // address, upper address bits, map handle, status; in the order they were sent
                    ULONG k = g.Done % SLOTS;
                    if (g.Done != g.Sent && hd.Token == g.Wr[k].H.Token && w[0] == g.Wr[k].P[0] && w[1] == ADSP_SID && !w[3]) {
                        ULONGLONG now = KeQueryInterruptTime(); ULONG ms = (ULONG)((now - g.LastDone) / 10000);
                        if (!g.Done) g.FirstMs = (ULONG)((now - g.Start) / 10000); else if (ms > g.MaxGapMs) g.MaxGapMs = ms;
                        g.LastDone = now; g.Done++;
                    } else if (!g.WriteError) g.WriteError = w[3] ? w[3] : 0xFFFF;
                } else if (hd.Opcode == APR_BASIC_RSP && w[0] == ASM_WRITE && w[1] && !g.WriteError) g.WriteError = w[1];
            }
        }
        g.Api.RxDone(g.Handle, p, !g.RemoteGone);
    }
}

enum { W_CONNECT, W_ANSWER, W_DONE };
static BOOLEAN WaitFor(ULONG what, ULONG ms)
{
    ULONGLONG end = KeQueryInterruptTime() + ms * 10000ULL;
    for (;;) {
        ULONGLONG now; LARGE_INTEGER t;
        Drain();
        if (what == W_CONNECT && g.Connected) return TRUE;
        if (what == W_ANSWER && !g.WaitToken) return TRUE;
        if (what == W_DONE && (g.Done != g.Mark || g.WriteError)) return !g.WriteError;
        now = KeQueryInterruptTime();
        if (now >= end || g.RemoteGone) return FALSE;
        t.QuadPart = -(LONGLONG)(end - now);
        KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, &t);
    }
}
static void Sleep(ULONG ms) { LARGE_INTEGER t; t.QuadPart = -(LONGLONG)ms * 10000; KeDelayExecutionThread(KernelMode, FALSE, &t); }
static void Wait(ULONG us) { KeStallExecutionProcessor(us > 50 ? 50 : us); if (us > 50) Sleep(1); }    // the short pauses of the codec (100 and 500 us)

// Sends one command and waits for its answer. TRUE: the ADSP answered with "rsp", or with a plain result without error if rsp is 0.
static BOOLEAN CmdPort(UCHAR svc, USHORT src, USHORT dst, ULONG opcode, const void *data, ULONG size, ULONG rsp)
{
    ULONG i = g.Cmds; APR_HDR *h; BOOLEAN ok = FALSE;
    if (g.RemoteGone || i >= MAX_CMDS || size > sizeof g.Tx[0].P) return FALSE;
    g.Cmds++; h = &g.Tx[i].H;
    if (size) RtlCopyMemory(g.Tx[i].P, data, size);
    h->Field = APR_SEQ_CMD; h->Size = (USHORT)(sizeof *h + size);
    h->SrcSvc = h->DstSvc = svc; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = src; h->DstPort = dst; h->Token = 0x4d390101 + i; h->Opcode = opcode;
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
static BOOLEAN PortConfig(void)                 // codec DMA: 48 kHz, 16 bit, 2 channels, mask 3 like q6afe_cdc_dma_port_prepare; padded to 36 bytes like Linux
{
    struct { USHORT Port, Size; ULONG Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor, Rate; USHORT Bits, Format, Channels, Mask; ULONG Pad[5]; } p =
        { PORT_EAR, 12 + 36, 0, 0, 0, 0x1020C, 0x102B8, 36, 0, 1, RATE, 16, 0, CHANNELS, (1 << CHANNELS) - 1, { 0 } };
    _Static_assert(sizeof p == 16 + 12 + 36, "size");
    return Cmd(APR_SVC_AFE, AFE_PORT_PARAM, &p, sizeof p, 0);
}
static BOOLEAN Port(ULONG opcode) { ULONG p = PORT_EAR; return Cmd(APR_SVC_AFE, opcode, &p, sizeof p, 0); }

// Playback stream in the ADSP: memory, stream (ASM), device (ADM), connection of both.
static BOOLEAN MemMap(void)
{
    struct { USHORT Pool, Regions; ULONG Flags, Lsw, Msw, Size; } p = { 3, 1, 0, g.Address + GUARD, ADSP_SID, SHARED_SIZE };
    _Static_assert(sizeof p == 20 && ADSP_SID == 1, "size");
    g.Mapped = TRUE;
    if (Cmd(APR_SVC_ASM, ASM_MEM_MAP, &p, sizeof p, ASM_MEM_MAP_RSP) && g.Answer[0]) { g.MapHandle = g.Answer[0]; return TRUE; }
    if (Refused(ASM_MEM_MAP)) g.Mapped = FALSE;
    return FALSE;
}
static BOOLEAN StreamOpen(void)                 // plain PCM into the device matrix, no processing (as m52audio)
{
    struct { ULONG Mode; USHORT Sink, Bits; ULONG Topology, Format; } p = { 0, 0, 16, 0x10C68, 0x10DA5 };
    _Static_assert(sizeof p == 16, "size");
    g.StreamOpen = TRUE;
    if (CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_OPEN_WRITE, &p, sizeof p, 0)) return TRUE;
    if (Refused(ASM_OPEN_WRITE)) g.StreamOpen = FALSE;
    return FALSE;
}
static BOOLEAN DeviceOpen(void)                 // live playback path, values of the port
{
    struct { USHORT Flags, Path, Port, Port2; ULONG Topology; USHORT Channels, Bits; ULONG Rate; UCHAR Map[8]; } p = { 0, 1, PORT_EAR, 0, 0x10312, CHANNELS, 16, RATE, { 1, 2 } };
    _Static_assert(sizeof p == 28, "size");
    if (!CmdPort(APR_SVC_ADM, PORT_EAR, PORT_EAR, ADM_OPEN, &p, sizeof p, ADM_OPEN_RSP) || g.Answer[0] || (USHORT)g.Answer[1] == 0xFF) return FALSE;
    g.Copp = (USHORT)g.Answer[1];
    return g.CoppOpen = TRUE;
}
static BOOLEAN Route(void)                      // playback matrix
{
    struct { ULONG Matrix, Sessions; USHORT Session, Copps, Copp, Rsv; } p = { 0, 1, SESSION, 1, 0, 0 };
    _Static_assert(sizeof p == 16, "size");
    p.Copp = g.Copp;
    return Cmd(APR_SVC_ADM, ADM_MAP, &p, sizeof p, 0);
}
static BOOLEAN Format(void)
{
    struct { ULONG Size; USHORT Channels, Bits; ULONG Rate; USHORT Signed, Rsv; UCHAR Map[8]; } p = { 20, CHANNELS, 16, RATE, 1, 0, { 1, 2 } };
    _Static_assert(sizeof p == 24, "size");
    return CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_FORMAT, &p, sizeof p, 0);
}
static BOOLEAN StreamRun(void) { ULONG p[3] = { 0 }; return CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_RUN, p, sizeof p, 0); }

// Fills the slot with step n (the tone with 20 ms fade in and out, then silence) and hands it to the ADSP; does not wait.
static void Fill(short *s, ULONG n)
{
    ULONG f;
    for (f = 0; f < FRAMES; f++) {
        LONG v = n < TONE ? Sine[f % 48] : 0;
        if (n == 0) v = v * (LONG)f / FRAMES; else if (n == TONE - 1) v = v * (LONG)(FRAMES - 1 - f) / FRAMES;
        s[2 * f] = s[2 * f + 1] = (short)v;
    }
}
static BOOLEAN Write(void)
{
    ULONG i = g.Sent % SLOTS, *p = g.Wr[i].P; APR_HDR *h = &g.Wr[i].H;
    Fill((short *)(g.Shared + GUARD + i * SLOT), g.Sent);
    __dsb(_ARM64_BARRIER_SY);
    h->Field = APR_SEQ_CMD; h->Size = sizeof g.Wr[0]; h->SrcSvc = h->DstSvc = APR_SVC_ASM; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = h->DstPort = STREAM_PORT; h->Token = 0x4d3a0000 | (g.Sent & 0xFFFF); h->Opcode = ASM_WRITE;
    p[0] = g.Address + GUARD + i * SLOT; p[1] = ADSP_SID; p[2] = g.MapHandle; p[3] = PERIOD; p[4] = g.Sent; p[5] = p[6] = p[7] = 0;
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

// Function 1 (SoundWire), 2 mA; clock without pull, data with bus keeper; slew rate 1. TX: GPIO 0 (clock), 1, 2, 14; RX: GPIO 3 (clock), 4, 5.
static BOOLEAN PinsOn(void)
{
    static const UCHAR pin[7] = { PIN0, PIN1, PIN2, PIN14, PIN3, PIN4, PIN5 };
    ULONG i, v[8]; BOOLEAN ok = TRUE;
    for (i = 0; i < 7; i++) if (!MapBlock(pin[i])) return FALSE;
    if (!MapBlock(SLEW)) return FALSE;
    for (i = 0; i < 7; i++) v[i] = Rd(pin[i], 0);
    v[7] = Rd(SLEW, 0);
    Put(L"PinsBefore", REG_BINARY, v, sizeof v);
    if (!Sane(v, RTL_NUMBER_OF(v))) return FALSE;
    ok &= Set(SLEW, 0, 0x3FFF, 0x1555);         // slew offsets of GPIO 0, 1, 2, 14 (0, 2, 4, 6) and 3, 4, 5 (8, 10, 12)
    for (i = 0; i < 7; i++) ok &= Set(pin[i], 0, 0x3FF, i == 0 || i == 4 ? 0x004 : 0x006);
    return ok;
}

static BOOLEAN MacrosOn(void)                   // lpass-va-macro.c (frame sync generator), lpass-tx-macro.c, lpass-rx-macro.c
{
    BOOLEAN ok = TRUE; ULONG v[10];
    if (!MapBlock(VA) || !MapBlock(TX) || !MapBlock(RXM)) return FALSE;
    v[0] = Rd(VA, 0x00); v[1] = Rd(VA, 0x04); v[2] = Rd(VA, 0x80); v[3] = Rd(TX, 0x00); v[4] = Rd(TX, 0x04); v[5] = Rd(TX, 0x08); v[6] = Rd(TX, 0x90);
    v[7] = Rd(RXM, RXM_MCLK_CONTROL); v[8] = Rd(RXM, RXM_FS_CNT_CONTROL); v[9] = Rd(RXM, RXM_SWR_CONTROL);
    Put(L"MacrosBefore", REG_BINARY, v, sizeof v);
    if (!Sane(v, RTL_NUMBER_OF(v))) return FALSE;
    ok &= Set(VA, 0x00, 1, 1);
    Set(VA, 0x04, 3, 3);                        // bit 1 clears the counter
    ok &= Set(VA, 0x04, 3, 1);
    ok &= Set(VA, 0x80, 2, 2);
    // TX macro: only the clock of its SoundWire master, the codec registers are reached over it (as in m52mic)
    Set(TX, 0x08, 2, 2);                        // reset of the SoundWire block around its clock enable
    ok &= Set(TX, 0x08, 1, 1);
    ok &= Set(TX, 0x08, 2, 0);
    ok &= Set(TX, 0x00, 1, 1);
    Set(TX, 0x90, 1, 1);                        // 9.6 MHz mode. Not checked: on the phone the bit reads back as 0, Linux only looks at its cached copy
    ok &= Set(TX, 0x04, 1, 1);
    // RX macro: rx_macro_probe (reset of the SoundWire block around its clock enable), rx_macro_mclk_enable, component probe
    Set(RXM, RXM_SWR_CONTROL, 2, 2);
    ok &= Set(RXM, RXM_SWR_CONTROL, 1, 1);
    ok &= Set(RXM, RXM_SWR_CONTROL, 2, 0);
    ok &= Set(RXM, RXM_MCLK_CONTROL, 3, 3);
    ok &= Set(RXM, RXM_FS_CNT_CONTROL, 2, 0);
    ok &= Set(RXM, RXM_FS_CNT_CONTROL, 1, 1);
    ok &= Set(RXM, RXM_RX0_PATH_SEC7, 7, 2);    // DSM output delay two samples
    ok &= Set(RXM, RXM_RX0_PATH_CFG3, 3, 2);    // DC coefficient two
    return ok;
}

static BOOLEAN BusFound(BUS *b)                 // only reads the bus master; nothing is written to a block that is not the expected one
{
    ULONG v[3];
    if (!MapBlock(b->Blk)) return FALSE;
    v[0] = Rd(b->Blk, SWR_VERSION);
    if (v[0] >> 16 != 0x0106) { PutU(b->Blk == SWR ? L"BusVersion" : L"RxBusVersion", v[0]); return FALSE; }
    v[1] = Rd(b->Blk, SWR_MASTER_ID); v[2] = Rd(b->Blk, SWR_COMP_PARAMS); Put(b->Blk == SWR ? L"BusInfo" : L"RxBusInfo", REG_BINARY, v, sizeof v);
    b->Depth = v[2] >> 10 & 0x1F;
    return b->Depth != 0;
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

static BOOLEAN BusOn(BUS *b)                    // qcom_swrm_init; the interrupt to the CPU stays off, this driver polls
{
    ULONG i, v, m = b->Blk;
    v = Rd(CGCR, b->Gate); PutU(m == SWR ? L"GateBefore" : L"RxGateBefore", v);
    if (!Sane(&v, 1)) return FALSE;
    Set(CGCR, b->Gate, 2, 2); Sleep(1);
    if (!Set(CGCR, b->Gate, 2, 0)) return FALSE;    // clock gating by software: without it Linux could not talk to the codec
    b->On = TRUE;
    Wr(m, SWR_INT_CPU_EN, 0);
    Wr(m, SWR_FRAME_BANK(0), FRAME_SHAPE);
    Wr(m, SWR_ENUM_CFG, 1);
    Wr(m, SWR_INT_MASK, 0x1FFFF);
    v = Rd(m, SWR_MCP_CFG);
    Wr(m, SWR_MCP_CFG, (v & ~(0x1Fu << 17)) | 0x1Fu << 17);
    Wr(m, SWR_BUS_CTRL, 2);
    Wr(m, SWR_FIFO_CFG, 0x80000007);
    Wr(m, SWR_COMP_CFG, 1);
    Wr(m, SWR_COMP_CFG, 2);
    Wr(m, SWR_INT_CLEAR, 0xFFFFFFFF);
    Wr(m, SWR_COMP_CFG, 3);
    for (i = 0; i < 100 && !g.RemoteGone; i++) { if (Rd(m, SWR_COMP_STATUS) & 1) { PutU(m == SWR ? L"BusStartPolls" : L"RxBusStartPolls", i); return TRUE; } Sleep(1); }
    return FALSE;
}
static void BusState(BUS *b, PCWSTR name)
{
    ULONG v[6], m = b->Blk; v[0] = Rd(m, SWR_COMP_STATUS); v[1] = Rd(m, SWR_INT_STATUS); v[2] = Rd(m, SWR_FIFO_STATUS); v[3] = Rd(m, SWR_SLV_STATUS);
    v[4] = Rd(m, SWR_MCP_STATUS); v[5] = b->CmdErrors;
    Put(name, REG_BINARY, v, sizeof v);
}

// Waits until the codec device has reported on the bus. Returns its device number or 0. All devices found are stored.
static ULONG FindCodec(BUS *b)
{
    ULONG i, n, st = 0, found = 0, id[2 * MAX_DEVICES], m = b->Blk; BOOLEAN tx = m == SWR;
    for (i = 0; i < 100 && !found && !g.RemoteGone; i++) {
        st = Rd(m, SWR_SLV_STATUS);
        RtlZeroMemory(id, sizeof id);
        for (n = 1; n <= MAX_DEVICES; n++) {
            if (!(st >> 2 * n & 3)) continue;
            id[2 * n - 2] = Rd(m, SWR_DEV_ID(n)); id[2 * n - 1] = Rd(m, SWR_DEV_ID(n) + 4);
            if (id[2 * n - 2] == b->Id1 && (id[2 * n - 1] & 0xFFFF) == CODEC_ID2) found = n;
        }
        if (!found) Sleep(10);
    }
    PutU(tx ? L"DeviceStatus" : L"RxDeviceStatus", st); PutU(tx ? L"DevicePolls" : L"RxDevicePolls", i);
    Put(tx ? L"DeviceIds" : L"RxDeviceIds", REG_BINARY, id, sizeof id); PutU(tx ? L"CodecDevice" : L"RxCodecDevice", found);
    return found;
}

static BOOLEAN BusRead(BUS *b, USHORT reg, UCHAR *val)
{
    ULONG i, k, v, cmd, m = b->Blk;
    if (!b->On || !b->Dev || (m != SWR && m != SWRX)) return FALSE;     // only a running bus with the codec found on it
    b->ReadId = b->ReadId < 14 ? b->ReadId + 1 : 0;
    cmd = reg | (ULONG)b->ReadId << 16 | b->Dev << 20 | 1u << 24;
    for (k = 0; k < 3 && !g.RemoteGone; k++) {
        if (k) { Sleep(1); Wr(m, SWR_FIFO_CMD, 1); }        // flush before another try
        Wr(m, SWR_RD_CMD, cmd);
        for (i = 0; i < 3000 && !g.RemoteGone; i++) { KeStallExecutionProcessor(10); if (Rd(m, SWR_FIFO_STATUS) >> 16 & 0x1F) break; }   // up to 30 ms
        if (i == 3000 || g.RemoteGone) return FALSE;
        v = Rd(m, SWR_RD_FIFO);
        if ((v >> 8 & 15) == b->ReadId) { *val = (UCHAR)v; return TRUE; }
    }
    return FALSE;
}

// One write over the bus (qcom_swrm_cmd_fifo_wr_cmd). The device does not answer writes: an error shows up as bit 7 of the interrupt status.
static BOOLEAN BusWrite(BUS *b, ULONG dev, USHORT reg, UCHAR val)
{
    ULONG i, id, st, m = b->Blk;
    if (!b->On || (dev != BROADCAST && !b->Dev) || (m != SWR && m != SWRX)) return FALSE;
    for (i = 0; i < 20 && !g.RemoteGone; i++) { if ((Rd(m, SWR_FIFO_STATUS) >> 8 & 0x1F) < b->Depth) break; Sleep(1); }
    if (i == 20 || g.RemoteGone) return FALSE;
    if (dev == BROADCAST) { id = BROADCAST; Wr(m, SWR_INT_CLEAR, 1u << 10); }
    else { b->WriteId = b->WriteId < 14 ? b->WriteId + 1 : 0; id = b->WriteId; }
    Wr(m, SWR_WR_CMD, reg | id << 16 | dev << 20 | (ULONG)val << 24);
    if (dev == BROADCAST)                       // Linux waits for "special command finished"
        for (i = 0; ; i++) { if (Rd(m, SWR_INT_STATUS) & 1u << 10) break; if (i == 20 || g.RemoteGone) return FALSE; Sleep(1); }
    st = Rd(m, SWR_INT_STATUS);
    if (st & 1u << 7) { b->CmdErrors++; Wr(m, SWR_INT_CLEAR, 1u << 7); }
    return TRUE;
}

// Register of a codec device: changes some bits like regmap_update_bits, then reads back. A difference is counted, not treated as an error:
// some bits read back differently by design. The log keeps bus, register, value written and value read.
static BOOLEAN DevSet(BUS *b, USHORT reg, UCHAR mask, UCHAR v)
{
    UCHAR old, now;
    if (!BusRead(b, reg, &old) || !BusWrite(b, b->Dev, reg, (UCHAR)((old & ~mask) | v)) || !BusRead(b, reg, &now)) return FALSE;
    if ((now & mask) != v) g.Mismatches++;
    if (g.Writes < MAX_WRITES) g.WriteLog[g.Writes++] = (ULONG)(b->Blk == SWRX) << 31 | (ULONG)reg << 16 | (ULONG)((old & ~mask) | v) << 8 | now;
    return TRUE;
}
static BOOLEAN CodecSet(USHORT reg, UCHAR mask, UCHAR v) { return DevSet(&g.Bus[TXB], reg, mask, v); }
static BOOLEAN CodecRead(USHORT reg, UCHAR *v) { return BusRead(&g.Bus[TXB], reg, v); }
#define CS(r, m, v) do { if (!CodecSet(r, m, v)) return FALSE; } while (0)
#define RS(r, m, v) do { if (!DevSet(&g.Bus[RXB], r, m, v)) return FALSE; } while (0)

static BOOLEAN CodecInit(void)                  // wcd938x_set_micbias_data (bind), wcd938x_io_init and interrupt levels (component probe), as m52mic
{
    ULONG i;
    CS(WCD_ANA_MICB1, 0x3F, 16); CS(WCD_ANA_MICB2, 0x3F, 16); CS(WCD_ANA_MICB3, 0x3F, 16); CS(WCD_ANA_MICB4, 0x3F, 16);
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
    // mixer values of the working Linux sequence: "RDAC3_MUX" = RX1, "EAR_PA Volume" = 4 (allowed: "HPHL_COMP Switch" = 0)
    CS(WCD_CDC_EAR_PATH_CTL, 0x01, 0x00);
    CS(WCD_ANA_EAR_COMP, 0x7C, EAR_GAIN << 2);
    return TRUE;
}

// Mixer values of the RX macro: "RX INT0_1 MIX1 INP0" = RX0, "RX INT0 DEM MUX" = CLSH_DSM_OUT (with look ahead delay), "RX_COMP1" = 0;
// rx_macro_hw_params: 48 kHz on the interpolator fed by RX0.
static BOOLEAN MacroMixer(void)
{
    BOOLEAN ok = TRUE;
    ok &= Set(RXM, RXM_INT0_CFG0, 0x0F, 5);
    ok &= Set(RXM, RXM_RX0_PATH_CFG0, 0x08, 0x08);
    ok &= Set(RXM, RXM_RX0_PATH_CFG1, 0x01, 0x01);
    ok &= Set(RXM, RXM_RX0_PATH_CTL, 0x0F, 4);
    return ok;
}

// SoundWire stream of RX ports 1 and 2 (drivers/soundwire/stream.c: sdw_program_port_params, sdw_notify_config, sdw_enable_disable_ports;
// qcom.c: qcom_swrm_transport_params, qcom_swrm_port_params). The codec RX device first, then the master, like Linux.
static BOOLEAN PortParams(ULONG bank, BOOLEAN enable)
{
    BUS *b = &g.Bus[RXB]; ULONG k, v[7];
    g.PortSet = TRUE;
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) {
        ULONG p = Ports[k].Port;
        RS(DP_PORTCTRL(p), 0x0F, 0);            // normal data, isochronous
        RS(DP_BLOCKCTRL1(p), 0xFF, Ports[k].Word);
        RS(DP_SAMPLECTRL1(p, bank), 0xFF, Ports[k].Si);
        RS(DP_OFFSETCTRL1(p, bank), 0xFF, Ports[k].Off1);
        RS(DP_LANECTRL(p, bank), 0xFF, Ports[k].Lane);
    }
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) {    // Linux never reads these back. A difference is only stored (RxPortN), it does not stop the test.
        ULONG p = Ports[k].Port;
        Set(SWRX, SWR_PORTN_CTRL(p, bank), 0xFFFFFFFF, (ULONG)Ports[k].Off2 << 16 | (ULONG)Ports[k].Off1 << 8 | Ports[k].Si);
        Set(SWRX, SWR_PORTN_LANE(p, bank), 0xFFFFFFFF, Ports[k].Lane);
        Set(SWRX, SWR_PORTN_HCTRL(p, bank), 0xFFFFFFFF, Ports[k].Hctrl);
        if (Ports[k].Pack != 0xFF) Set(SWRX, SWR_PORTN_BLOCK3(p, bank), 0xFFFFFFFF, Ports[k].Pack);
        Set(SWRX, SWR_PORTN_BLOCK1(p), 0xFFFFFFFF, Ports[k].Word);
    }
    if (!BusWrite(b, b->Dev, SCP_HOST_CLK_DIV2(bank), 1)) return FALSE;    // wcd_bus_config
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) {
        ULONG p = Ports[k].Port;
        if (enable) {
            RS(DP_CHANNELEN(p, bank), 0xFF, 1);
            Set(SWRX, SWR_PORTN_CTRL(p, bank), 0xFFu << 24, 1u << 24);
        }
        v[0] = Rd(SWRX, SWR_PORTN_CTRL(p, bank)); v[1] = Rd(SWRX, SWR_PORTN_LANE(p, bank)); v[2] = Rd(SWRX, SWR_PORTN_HCTRL(p, bank));
        v[3] = Rd(SWRX, SWR_PORTN_BLOCK1(p)); v[4] = Rd(SWRX, SWR_PORTN_BLOCK3(p, bank)); v[5] = enable; v[6] = bank;
        Put(p == 1 ? (bank ? L"RxPort1Bank1" : L"RxPort1Bank0") : (bank ? L"RxPort2Bank1" : L"RxPort2Bank0"), REG_BINARY, v, sizeof v);
    }
    return !g.RemoteGone;
}
static BOOLEAN BankSwitch(ULONG to)             // qcom_swrm_pre_bank_switch, then the broadcast of the frame shape into the other bank
{
    BUS *b = &g.Bus[RXB]; ULONG i;
    Wr(SWRX, SWR_FRAME_BANK(to), (Rd(SWRX, SWR_FRAME_BANK(to)) & ~0xFFu) | FRAME_SHAPE);
    if (!BusWrite(b, BROADCAST, (USHORT)SCP_FRAMECTRL(to), FRAME_SHAPE)) return FALSE;
    for (i = 0; i < 20 && !g.RemoteGone; i++) { if ((Rd(SWRX, SWR_MCP_STATUS) & 1) == to) return TRUE; Sleep(1); }
    return FALSE;
}
static BOOLEAN StreamOn(void)                   // sdw_prepare_stream, then sdw_enable_stream: two bank switches like Linux
{
    ULONG b = g.Bus[RXB].Bank0 = Rd(SWRX, SWR_MCP_STATUS) & 1;
    PutU(L"StreamStep", 1); if (!PortParams(!b, FALSE)) return FALSE;
    PutU(L"StreamStep", 2); if (!BankSwitch(!b)) return FALSE;
    PutU(L"StreamStep", 3); if (!PortParams(b, TRUE)) return FALSE;
    PutU(L"StreamStep", 4); if (!BankSwitch(b)) return FALSE;
    PutU(L"StreamStep", 5); return TRUE;
}
static void StreamOff(void)                     // sdw_disable_stream: the other bank has no channel enabled
{
    BUS *x = &g.Bus[RXB]; ULONG b = Rd(SWRX, SWR_MCP_STATUS) & 1, k; UCHAR c, d;
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) { BusWrite(x, x->Dev, (USHORT)DP_CHANNELEN(Ports[k].Port, !b), 0); Set(SWRX, SWR_PORTN_CTRL(Ports[k].Port, !b), 0xFFu << 24, 0); }
    BankSwitch(!b);
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) { BusWrite(x, x->Dev, (USHORT)DP_CHANNELEN(Ports[k].Port, b), 0); Set(SWRX, SWR_PORTN_CTRL(Ports[k].Port, b), 0xFFu << 24, 0); }
    if (BusRead(x, DP_CHANNELEN(1, 0), &c) && BusRead(x, DP_CHANNELEN(2, 0), &d)) PutU(L"ChannelAfter", c | (ULONG)d << 8);
}

// Class H of the codec for the earpiece in mode LOHIFI (wcd-clsh-v2.c, wcd_clsh_v3_state_ear), on and off.
static BOOLEAN ClassH(BOOLEAN on)
{
    if (on) {
        CS(WCD_ANA_RX_SUPPLIES, 0x02, 0x00);                // buck regulator mode
        CS(WCD_ANA_RX_SUPPLIES, 0x04, 0x04);                // flyback mode HIFI/LOHIFI
        CS(WCD_FLYBACK_VNEG_CTRL_4, 0xF0, 0x80);
        CS(WCD_FLYBACK_VNEGDAC_CTRL_2, 0xE0, 0xA0);         // force IQ on
        Wait(100);
        CS(WCD_CLASSH_MODE_3, 0x02, 0x02);
        CS(WCD_CLASSH_MODE_2, 0xFF, 0x1C);
        CS(WCD_HPH_NEW_INT_PA_MISC2, 0x20, 0x20);
        CS(WCD_RX_BIAS_HPH_LOWPOWER, 0xF0, 0xC0);
        CS(WCD_HPH_PA_CTL1, 0x0E, 0x02);
        CS(WCD_FLYBACK_VNEG_CTRL_1, 0xE0, 0xE0);            // flyback on
        CS(WCD_ANA_RX_SUPPLIES, 0x40, 0x40);
        Wait(100);
        CS(WCD_FLYBACK_VNEGDAC_CTRL_2, 0xE0, 0xE0);
        Wait(500);
        CS(WCD_RX_BIAS_FLYB_BUFF, 0x0F, 0x0A);              // flyback current
        CS(WCD_RX_BIAS_FLYB_BUFF, 0xF0, 0xA0);
        Wait(100);
        CS(WCD_ANA_RX_SUPPLIES, 0x08, 0x08);                // buck mode HIFI/LOHIFI
        CS(WCD_ANA_RX_SUPPLIES, 0x80, 0x80);                // buck on
        Wait(500);
        CS(WCD_CLASSH_MODE_3, 0x02, 0x00);
        CS(WCD_CLASSH_MODE_2, 0xFF, 0x3A);
        Wait(500);
        CS(WCD_ANA_HPH, 0x0C, 0x04);                        // HPH mode LOHIFI
    } else {
        CS(WCD_ANA_HPH, 0x0C, 0x00);
        CS(WCD_FLYBACK_VNEG_CTRL_1, 0xE0, 0xE0);            // flyback off
        CS(WCD_ANA_RX_SUPPLIES, 0x40, 0x00);
        Wait(100);
        CS(WCD_FLYBACK_VNEGDAC_CTRL_2, 0xE0, 0xE0);
        Wait(500);
        CS(WCD_ANA_RX_SUPPLIES, 0x80, 0x00);                // buck off
        Wait(500);
        CS(WCD_CLASSH_MODE_2, 0xFF, 0x3A);
        Wait(500);
        CS(WCD_HPH_NEW_INT_PA_MISC2, 0x20, 0x00);           // force IQ off
        CS(WCD_RX_BIAS_HPH_LOWPOWER, 0xF0, 0x80);
        CS(WCD_HPH_PA_CTL1, 0x0E, 0x06);
        CS(WCD_ANA_RX_SUPPLIES, 0x04, 0x00);                // flyback and buck mode normal
        CS(WCD_FLYBACK_VNEG_CTRL_4, 0xF0, 0x70);
        CS(WCD_ANA_RX_SUPPLIES, 0x08, 0x00);
    }
    return TRUE;
}

// Earpiece path, in the order DAPM powers it: supplies (RXCLK), muxes (RX INT0_1 INTERP: rx_macro_enable_interp_clk in ear mode),
// DAC (RDAC3), PGA (EAR PGA); then the unmute at the end of prepare (rx_macro_digital_mute).
static BOOLEAN PathOn(void)
{
    BOOLEAN ok = TRUE;
    // wcd938x_codec_enable_rxclk PRE_PMU
    g.RxClkOn = TRUE;
    CS(WCD_CDC_ANA_CLK_CTL, 0x01, 0x01);
    CS(WCD_ANA_RX_SUPPLIES, 0x01, 0x01);
    CS(WCD_CDC_RX0_CTL, 0x40, 0x00); CS(WCD_CDC_RX0_CTL + 1, 0x40, 0x00); CS(WCD_CDC_RX0_CTL + 2, 0x40, 0x00);
    CS(WCD_CDC_ANA_CLK_CTL, 0x02, 0x02);
    CS(WCD_AUX_AUXPA, 0x10, 0x10);
    // rx_macro_enable_interp_clk ON for interpolator 0 (HPHL), ear mode, compander off, class H
    g.InterpOn = TRUE;
    ok &= Set(RXM, RXM_RX0_PATH_CTL, 0x10, 0x10);
    ok &= Set(RXM, RXM_RX0_DSM_CTL, 0x01, 0x01);
    ok &= Set(RXM, RXM_RX0_PATH_CFG2, 0x03, 0x03);
    ok &= Set(RXM, RXM_RX0_PATH_CFG1, 0x02, 0x02);         // rx_macro_hphdelay_lutbypass: HPH_L_EAR_SEL
    ok &= Set(RXM, RXM_RX0_PATH_CFG3, 0x03, 0x03);         // rx_macro_config_compander: 48 kHz
    ok &= Set(RXM, RXM_CLSH_CRC, 0x01, 0x01);              // rx_macro_config_classh
    ok &= Set(RXM, RXM_CLSH_K1_LSB, 0xFF, 0xC0);
    ok &= Set(RXM, RXM_CLSH_K1_MSB, 0x0F, 0x00);
    ok &= Set(RXM, RXM_CLSH_HPH_V_PA, 0x3F, 0x39);
    ok &= Set(RXM, RXM_CLSH_DECAY_CTRL, 0x07, 0x00);
    ok &= Set(RXM, RXM_RX0_PATH_CFG0, 0x40, 0x40);
    Wr(RXM, RXM_RX0_VOL_CTL, Rd(RXM, RXM_RX0_VOL_CTL));    // rx_macro_enable_main_path POST_PMU: gain again
    if (!ok) return FALSE;
    // wcd938x_codec_ear_dac_event PRE_PMU (RDAC3 from RX1, compander off)
    g.DacOn = TRUE;
    CS(WCD_CDC_HPH_GAIN_CTL, 0x04, 0x04);
    CS(WCD_CDC_DIG_CLK_CTL, 0x01, 0x01);
    Sleep(5);
    CS(WCD_FLYBACK_EN, 0x04, 0x00);
    if (!ClassH(TRUE)) return FALSE;
    // wcd938x_codec_enable_ear_pa PRE_PMU, power bit, POST_PMU (LOHIFI is not class AB: the regulator mode stays)
    g.PaOn = TRUE;
    CS(WCD_PDM_WD_CTL0, 0x07, 0x03);
    CS(WCD_ANA_EAR_COMP, 0x80, 0x80);
    CS(WCD_ANA_EAR, 0x80, 0x80);
    Sleep(6);
    // unmute: mute off and the interpolator clock on
    return Set(RXM, RXM_RX0_PATH_CTL, 0x30, 0x20);
}
static void PathOff(void)                       // DAPM down: PGA, DAC, mux, supply
{
    UCHAR c;
    BOOLEAN bus = CodecRead(WCD_ANA_BIAS, &c);
    if (g.InterpOn) Set(RXM, RXM_RX0_PATH_CTL, 0x10, 0x10);            // mute first (soc_pcm_hw_free)
    if (g.PaOn && bus) {
        CodecSet(WCD_ANA_EAR, 0x80, 0x00);
        CodecSet(WCD_ANA_EAR_COMP, 0x80, 0x00);
        Sleep(7);
        CodecSet(WCD_PDM_WD_CTL0, 0x07, 0x00);
        ClassH(FALSE);
        CodecSet(WCD_FLYBACK_EN, 0x04, 0x04);
    }
    if (g.DacOn && bus) {
        CodecSet(WCD_CDC_HPH_GAIN_CTL, 0x04, 0x00);
        CodecSet(WCD_CDC_DIG_CLK_CTL, 0x01, 0x00);
        CodecSet(WCD_ANA_EAR_COMP, 0x80, 0x00);
        CodecSet(WCD_EAR_DAC_CON, 0x80, 0x80);
    }
    if (g.InterpOn) {                           // rx_macro_enable_interp_clk OFF
        Set(RXM, RXM_RX0_PATH_CTL, 0x10, 0x10);
        Set(RXM, RXM_RX0_DSM_CTL, 0x01, 0x00);
        Set(RXM, RXM_RX0_PATH_CTL, 0x20, 0x00);
        Set(RXM, RXM_RX0_PATH_CTL, 0x40, 0x40);
        Set(RXM, RXM_RX0_PATH_CTL, 0x40, 0x00);
        Set(RXM, RXM_RX0_PATH_CTL, 0x0F, 0x04);
        Set(RXM, RXM_RX0_PATH_CFG2, 0x03, 0x00);
        Set(RXM, RXM_CLSH_CRC, 0x01, 0x00);
        Set(RXM, RXM_RX0_PATH_CFG3, 0x03, 0x03);
        Set(RXM, RXM_RX0_PATH_CFG1, 0x02, 0x00);
        Set(RXM, RXM_HPHL_COMP_LUT, 0x80, 0x00);
        Set(RXM, RXM_COMPANDER0_CTL7, 0x20, 0x20);
    }
    if (g.RxClkOn && bus) {                     // wcd938x_codec_enable_rxclk POST_PMD
        CodecSet(WCD_ANA_RX_SUPPLIES, 0x40, 0x00);
        CodecSet(WCD_ANA_RX_SUPPLIES, 0x80, 0x00);
        CodecSet(WCD_ANA_RX_SUPPLIES, 0x01, 0x00);
        CodecSet(WCD_CDC_ANA_CLK_CTL, 0x02, 0x00);
        CodecSet(WCD_CDC_ANA_CLK_CTL, 0x01, 0x00);
    }
}

// Register picture: codec (over the TX bus), codec RX device and RX master ports, RX macro.
static void Snapshot(PCWSTR codecName, PCWSTR slaveName, PCWSTR masterName, PCWSTR macroName)
{
    static const USHORT reg[] = { WCD_ANA_BIAS, WCD_ANA_RX_SUPPLIES, WCD_ANA_HPH, WCD_ANA_EAR, WCD_ANA_EAR_COMP, WCD_CLASSH_MODE_2, WCD_CLASSH_MODE_3,
        WCD_FLYBACK_EN, WCD_FLYBACK_VNEG_CTRL_1, WCD_FLYBACK_VNEG_CTRL_4, WCD_FLYBACK_VNEGDAC_CTRL_2, WCD_RX_BIAS_HPH_LOWPOWER, WCD_RX_BIAS_FLYB_BUFF,
        WCD_HPH_PA_CTL1, WCD_EAR_DAC_CON, WCD_AUX_AUXPA, WCD_HPH_NEW_INT_PA_MISC2, WCD_SLEEP_CTL, WCD_CDC_ANA_CLK_CTL, WCD_CDC_DIG_CLK_CTL,
        WCD_CDC_RX0_CTL, WCD_CDC_HPH_GAIN_CTL, WCD_CDC_EAR_PATH_CTL, WCD_PDM_WD_CTL0 };
    static const USHORT sreg[] = { DP_PORTCTRL(1), DP_BLOCKCTRL1(1), DP_CHANNELEN(1, 0), DP_SAMPLECTRL1(1, 0), DP_OFFSETCTRL1(1, 0), DP_LANECTRL(1, 0),
        DP_CHANNELEN(1, 1), DP_SAMPLECTRL1(1, 1), DP_OFFSETCTRL1(1, 1), DP_LANECTRL(1, 1), DP_PORTCTRL(2), DP_BLOCKCTRL1(2), DP_CHANNELEN(2, 0),
        DP_SAMPLECTRL1(2, 0), DP_OFFSETCTRL1(2, 0), DP_LANECTRL(2, 0), DP_CHANNELEN(2, 1), DP_SAMPLECTRL1(2, 1), DP_OFFSETCTRL1(2, 1), DP_LANECTRL(2, 1),
        SCP_FRAMECTRL(0), SCP_FRAMECTRL(1), SCP_HOST_CLK_DIV2(0), SCP_HOST_CLK_DIV2(1) };
    static const USHORT mreg[] = { RXM_MCLK_CONTROL, RXM_FS_CNT_CONTROL, RXM_SWR_CONTROL, RXM_INT0_CFG0, RXM_CLSH_CRC, RXM_CLSH_DECAY_CTRL, RXM_CLSH_HPH_V_PA,
        RXM_CLSH_K1_MSB, RXM_CLSH_K1_LSB, RXM_RX0_PATH_CTL, RXM_RX0_PATH_CFG0, RXM_RX0_PATH_CFG1, RXM_RX0_PATH_CFG2, RXM_RX0_PATH_CFG3, RXM_RX0_VOL_CTL,
        RXM_RX0_PATH_SEC7, RXM_RX0_DSM_CTL, RXM_HPHL_COMP_LUT, RXM_COMPANDER0_CTL7 };
    ULONG i, v[RTL_NUMBER_OF(sreg)], m[16]; UCHAR c;
    for (i = 0; i < RTL_NUMBER_OF(reg); i++) v[i] = (ULONG)reg[i] << 16 | (CodecRead(reg[i], &c) ? c : 0x100u);
    Put(codecName, REG_BINARY, v, RTL_NUMBER_OF(reg) * 4);
    for (i = 0; i < RTL_NUMBER_OF(sreg); i++) v[i] = (ULONG)sreg[i] << 16 | (BusRead(&g.Bus[RXB], sreg[i], &c) ? c : 0x100u);
    Put(slaveName, REG_BINARY, v, sizeof v);
    m[0] = Rd(SWRX, SWR_MCP_STATUS); m[1] = Rd(SWRX, SWR_PORTN_CTRL(1, 0)); m[2] = Rd(SWRX, SWR_PORTN_CTRL(1, 1)); m[3] = Rd(SWRX, SWR_PORTN_LANE(1, 0));
    m[4] = Rd(SWRX, SWR_PORTN_LANE(1, 1)); m[5] = Rd(SWRX, SWR_PORTN_BLOCK1(1)); m[6] = Rd(SWRX, SWR_PORTN_CTRL(2, 0)); m[7] = Rd(SWRX, SWR_PORTN_CTRL(2, 1));
    m[8] = Rd(SWRX, SWR_PORTN_HCTRL(2, 0)); m[9] = Rd(SWRX, SWR_PORTN_HCTRL(2, 1)); m[10] = Rd(SWRX, SWR_PORTN_BLOCK1(2)); m[11] = Rd(SWRX, SWR_PORTN_BLOCK3(2, 0));
    m[12] = Rd(SWRX, SWR_PORTN_BLOCK3(2, 1)); m[13] = Rd(SWRX, SWR_INT_STATUS); m[14] = Rd(SWRX, SWR_SLV_STATUS); m[15] = g.Bus[RXB].CmdErrors;
    Put(masterName, REG_BINARY, m, sizeof m);
    for (i = 0; i < RTL_NUMBER_OF(mreg); i++) v[i] = (ULONG)mreg[i] << 16 | (Rd(RXM, mreg[i]) & 0xFFFF);
    Put(macroName, REG_BINARY, v, RTL_NUMBER_OF(mreg) * 4);
}

// Returns 100 when the tone was played to the end, otherwise 200 + the step that failed.
static ULONG Play(void)
{
    static const USHORT reg[] = { 0x3403, 0x3404, 0x34B0 };     // chip ID, fuse
    BUS *t = &g.Bus[TXB], *r = &g.Bus[RXB];
    ULONG i, v[2]; LONG res; NTSTATUS s; UCHAR c; BOOLEAN snap = FALSE;
    Stage(1);
    if (KeQueryInterruptTime() < MIN_UPTIME_S * 10000000ULL) return 201;
    if (!MapBlock(TLMM)) return 201;
    v[0] = Rd(TLMM, 0); v[1] = Rd(TLMM, 4); Put(L"ResetPinBefore", REG_BINARY, v, 8);
    if (v[0] & 0x3C) return 201;                // not a plain GPIO: somebody uses the pin for something else
    Stage(2); s = Memory(); PutU(L"MemoryStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) return 202;
    Stage(3); res = g.Api.Open(&g.Cfg, &g.Handle); PutU(L"OpenResult", (ULONG)res);
    if (res || !g.Handle) { g.Handle = NULL; return 203; }
    if (!WaitFor(W_CONNECT, 5000)) return 203;
    for (i = 0; i < FIRST_INTENTS; i++) AddIntent(g.Handle, INTENT_SIZE);
    Stage(4); if (!Cmd(APR_SVC_CORE, CORE_GET_STATE, NULL, 0, CORE_STATE_RSP) || !g.Answer[0]) return 204;
    Stage(5); if (!Vote(0) || !Vote(1)) return 205;
    Stage(6); for (i = 0; i < 2; i++) { g.ClockOn[i] = TRUE; if (!Clock(i, 19200000)) return 206; }
    Stage(7); if (!PinsOn()) return 207;
    Stage(8); if (!MacrosOn()) return 208;
    Stage(9); if (!BusFound(t) || !BusFound(r)) return 209;
    Stage(10); if (!CodecReset()) return 210;
    Stage(11); if (!MapBlock(CGCR)) return 211;
    if (!BusOn(t)) { BusState(t, L"BusFailed"); return 211; }
    Stage(12); t->Dev = FindCodec(t); BusState(t, L"BusRunning");
    if (!t->Dev) return 212;
    Stage(13);
    for (i = 0; i < RTL_NUMBER_OF(reg); i++) {
        if (!CodecRead(reg[i], &c)) return 213;
        if (i == 0 && c != 0x0D) return 213; if (i == 1 && c != 0x01) return 213;
    }
    Stage(14); i = CodecInit(); PutU(L"Mismatches", g.Mismatches); Put(L"CodecWrites", REG_BINARY, g.WriteLog, g.Writes * 4);
    if (!i || !MacroMixer()) return 214;
    Stage(15); if (!BusOn(r)) { BusState(r, L"RxBusFailed"); return 215; }
    r->Dev = FindCodec(r); BusState(r, L"RxBusRunning");
    if (!r->Dev) return 215;
    Stage(16); i = StreamOn(); BusState(r, L"RxBusStream"); Put(L"CodecWrites", REG_BINARY, g.WriteLog, g.Writes * 4);
    if (!i) return 216;
    Stage(17); if (!PortConfig()) return 217;
    g.PortOn = TRUE; if (!Port(AFE_PORT_START)) return 217;
    Stage(18); i = PathOn(); PutU(L"Mismatches", g.Mismatches); Put(L"CodecWrites", REG_BINARY, g.WriteLog, g.Writes * 4);
    if (!i) return 218;
    Snapshot(L"CodecActive", L"RxDeviceActive", L"RxMasterActive", L"RxMacroActive");
    Stage(19); if (!MemMap()) return 219;
    Stage(20); if (!StreamOpen()) return 220;
    Stage(21); if (!DeviceOpen()) return 221;
    Stage(22); if (!Route()) return 222;
    Stage(23); if (!Format()) return 223;
    Stage(24);                                  // from here on the ADSP reads our memory
    g.Start = g.LastDone = KeQueryInterruptTime();
    while (g.Sent < SLOTS) if (!Write()) return 224;
    if (!StreamRun()) return 224;
    Stage(25);
    while (g.Done < PERIODS) {
        if (g.Sent < PERIODS && g.Sent - g.Done < SLOTS) { if (!Write()) return 225; continue; }
        g.Mark = g.Done;
        if (!WaitFor(W_DONE, 1000)) return 225;
        if (!snap && g.Done >= PERIODS / 2) { snap = TRUE; Snapshot(L"CodecPlaying", L"RxDevicePlaying", L"RxMasterPlaying", L"RxMacroPlaying"); }
    }
    PutU(L"PlayMs", (ULONG)((KeQueryInterruptTime() - g.Start) / 10000));
    return 100;
}

// Everything back in reverse order, as Linux does when playback stops.
static void Undo(void)
{
    ULONG i; BOOLEAN unused = !g.RemoteGone;    // the ADSP no longer uses our memory
    if (g.InterpOn) Set(RXM, RXM_RX0_PATH_CTL, 0x10, 0x10);            // mute before the stream stops
    Stage(30); if (g.StreamOpen && !CmdPort(APR_SVC_ASM, STREAM_PORT, STREAM_PORT, ASM_CLOSE, NULL, 0, 0)) unused = FALSE;
    Stage(31); if (g.CoppOpen) CmdPort(APR_SVC_ADM, PORT_EAR, g.Copp, ADM_CLOSE, NULL, 0, 0);
    Stage(32); if (g.Mapped && (!unused || !g.MapHandle || !Cmd(APR_SVC_ASM, ASM_MEM_UNMAP, &g.MapHandle, sizeof g.MapHandle, 0))) unused = FALSE;
    Stage(33); PathOff();
    Stage(34); if (g.PortSet) StreamOff();
    Stage(35); if (g.PortOn) Port(AFE_PORT_STOP);
    Stage(36);
    for (i = 2; i--;) if (g.Bus[i].On) {
        BUS *b = &g.Bus[i]; BusState(b, i ? L"RxBusEnd" : L"BusEnd");
        Wr(b->Blk, SWR_COMP_CFG, 0); Wr(b->Blk, SWR_BUS_CTRL, 0); (void)Rd(b->Blk, SWR_COMP_STATUS);
    }
    Stage(37);
    for (i = g.Olds; i--;) { Wr(g.Old[i].Block, g.Old[i].Off, g.Old[i].Old); (void)Rd(g.Old[i].Block, g.Old[i].Off); }     // the read makes sure the write has arrived
    if (g.Map[TLMM]) { ULONG v[2]; v[0] = Rd(TLMM, 0); v[1] = Rd(TLMM, 4); Put(L"ResetPinAfter", REG_BINARY, v, sizeof v); }
    for (i = 0; i < BLOCKS; i++) if (g.Map[i]) { MmUnmapIoSpace((PVOID)g.Map[i], Block[i].Size); g.Map[i] = NULL; }
    Stage(38); for (i = 2; i--;) if (g.ClockOn[i]) Clock(i, 0);
    Stage(39);
    for (i = 2; i--;) if (g.Voted[i]) { ULONG v[2] = { 3 + i, 0 }; v[1] = g.Vote[i]; Cmd(APR_SVC_AFE, AFE_DEVOTE, v, sizeof v, 0); }
    Stage(40); if (unused && !MemoryFree()) unused = FALSE;
    PutU(L"MemoryKept", !unused);               // 1: memory, mapping and power stay until the restart, because the ADSP might still read
}

static void Run(void *ctx)
{
    ULONG r;
    UNREFERENCED_PARAMETER(ctx);
    r = Play(); PutU(L"PlayResult", r);
    Undo();
    PutU(L"BuffersSent", g.Sent); PutU(L"BuffersDone", g.Done); PutU(L"WriteError", g.WriteError); PutU(L"FirstMs", g.FirstMs); PutU(L"MaxGapMs", g.MaxGapMs);
    PutU(L"CmdErrors", g.Bus[TXB].CmdErrors); PutU(L"RxCmdErrors", g.Bus[RXB].CmdErrors); PutU(L"Mismatches", g.Mismatches);
    Put(L"CodecWrites", REG_BINARY, g.WriteLog, g.Writes * 4);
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
    g.Bus[TXB].Blk = SWR; g.Bus[TXB].Gate = GATE_TX; g.Bus[TXB].Id1 = TX_ID1;
    g.Bus[RXB].Blk = SWRX; g.Bus[RXB].Gate = GATE_RX; g.Bus[RXB].Id1 = RX_ID1;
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
