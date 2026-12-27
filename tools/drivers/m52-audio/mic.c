// SPDX-License-Identifier: BSD-2-Clause
// Microphones of the M52 driver: included by speaker.c, it shares the ADSP channel, the memory and the votes with the speaker.
// The codec part (clocks, pins, VA/TX macros, TX bus, codec reset and setup) is shared with the earpiece (ear.c): CoreOn with the first
// of the two, CoreOff after the last.
// Path and values are those of the tested m52mic driver (v5, both microphones recorded), see ../m52-mic-probe/README.md:
//   left:  AMIC1 (bottom) -> WCD9385 ADC1 -> SoundWire TX port 1 -> TX macro decimator 0
//   right: AMIC4 (top)    -> ADC3 input INP4 -> SoundWire TX port 2 -> TX macro input SWR_MIC4 -> decimator 1
//   both  -> ADSP port TX_CODEC_DMA_TX_3 -> ADM (recording matrix) -> ASM session 2 -> 20 ms buffers in our memory -> Windows ring.

#define PORT_MIC     0xB037                     // TX_CODEC_DMA_TX_3
#define CLK_TX_MCLK  0x30C                      // both 19.2 MHz
#define ASM_ENC_PARAM 0x00010C10
#define ASM_READ_DONE 0x00010D9A
#define ASM_READ     0x00010DAC
#define ASM_OPEN_READ 0x00010DB4
#define MIC_CHANNELS 2
#define ADC_GAIN     16                         // "ADC1 Volume", "ADC3 Volume"
#define DEC_GAIN     10                         // "TX_DEC0/1 Volume" 94 = +10 dB
#define MICB_VOUT    16                         // 1.8 V
#define HPF_150HZ    2
#define MIC_FIRST    200                        // 2 s of recording: the start counts as proven

// Register blocks. All but TLMM belong to the audio block and answer only while the ADSP keeps it powered and clocked.
// The last five are used by the earpiece only.
enum { B_TLMM, B_PIN0, B_PIN1, B_PIN2, B_PIN14, B_SLEW, B_VA, B_TX, B_CGCR, B_SWR, B_PIN3, B_PIN4, B_PIN5, B_RXM, B_SWRX, BLOCKS };
static const struct { ULONG Phys, Size; } Block[BLOCKS] = {
    { 0x0F153000, 0x1000 },                     // GPIO 83, codec reset, active low
    { 0x033C0000, 0x1000 }, { 0x033C1000, 0x1000 }, { 0x033C2000, 0x1000 }, { 0x033CE000, 0x1000 },    // SoundWire TX clock, data 0-2
    { 0x0355A000, 0x1000 }, { 0x03370000, 0x1000 }, { 0x03220000, 0x1000 }, { 0x032A9000, 0x1000 }, { 0x03230000, 0x2000 },
    { 0x033C3000, 0x1000 }, { 0x033C4000, 0x1000 }, { 0x033C5000, 0x1000 },                            // SoundWire RX clock, data 0-1
    { 0x03200000, 0x1000 }, { 0x03210000, 0x2000 } };                                                    // RX macro, SoundWire RX master
#define GATE_TX 0xA8                            // software clock gating of the two SoundWire masters (LPASS_AUDIO_SWR_TX/RX_CGCR)
#define GATE_RX 0xA0

// SoundWire master (drivers/soundwire/qcom.c, version 1.6)
#define SWR_VERSION      0x000
#define SWR_COMP_CFG     0x004
#define SWR_COMP_STATUS  0x014
#define SWR_COMP_PARAMS  0x100                  // bits 14:10 depth of the write queue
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
#define SWR_SLV_STATUS   0x1090                 // 2 bits per device
#define SWR_PORT_CTRL(p, b)  (0x1124 + 0x100 * ((p) - 1) + 0x40 * (b))   // channel mask << 24 | offset1 << 8 | sample interval
#define SWR_PORT_LANE(p, b)  (0x1128 + 0x100 * ((p) - 1) + 0x40 * (b))
#define SWR_PORT_BLOCK1(p)   (0x112C + 0x100 * ((p) - 1))                // bits per sample - 1
#define SWR_PORT_HCTRL(p, b) (0x1134 + 0x100 * ((p) - 1) + 0x40 * (b))
#define FRAME_SHAPE      (1u << 3 | 7)          // 50 rows, 16 columns
#define MAX_DEVICES      11
#define CODEC_ID1        0x01170223             // the TX side of the WCD938x
#define RX_ID1           0x01170224             // its RX side (codec@0,4 in the device tree)
#define CODEC_ID2        0x0000000D
#define BROADCAST        15
// SoundWire registers of the codec (data ports, MIPI layout)
#define SCP_FRAMECTRL(b)     (0x60 + 0x10 * (b))
#define SCP_HOST_CLK_DIV2(b) (0xE0 + 0x10 * (b))
#define DP_PORTCTRL(p)       (0x100 * (p) + 0x02)
#define DP_BLOCKCTRL1(p)     (0x100 * (p) + 0x03)
#define DP_CHANNELEN(p, b)   (0x100 * (p) + 0x20 + 0x10 * (b))
#define DP_SAMPLECTRL1(p, b) (0x100 * (p) + 0x22 + 0x10 * (b))
#define DP_OFFSETCTRL1(p, b) (0x100 * (p) + 0x24 + 0x10 * (b))
#define DP_LANECTRL(p, b)    (0x100 * (p) + 0x28 + 0x10 * (b))
// Ports as in the final Linux device tree (Samsung layout), one channel each
static const struct { UCHAR Port, Si, Off, Lane; } Ports[] = { { 1, 1, 0, 1 }, { 2, 1, 1, 0 } };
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
#define WCD_TX_NEW_AMIC_MUX_CFG 0x3127          // bit 6: ADC3 input, 0 = INP4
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
#define WCD_CDC_DMIC_CTL     0x345B
#define WCD_INTR_LEVEL_0     0x3474
#define WCD_TX_REQ_FB_CTL_0  0x34D0
#define WCD_ANA_EAR_COMP     0x300B             // bit 7 gain override, bits 6:2 gain
#define WCD_CDC_EAR_PATH_CTL 0x3450             // bit 0: 0 = RDAC3 from RX1, 1 = from AUX
#define EAR_GAIN             6                  // "EAR_PA Volume" of the Linux UCM: 6 = -3 dB (0 = +6 dB ... 16 = -18 dB); m52ear played at 4 = 0 dB
// TX macro (sound/soc/codecs/lpass-tx-macro.c); decimator 1 registers are 0x80 above those of decimator 0
#define TXM_SWR_DMIC0_CTL    0x0C0
#define TXM_SWR_AMIC0_CTL    0x0D0
#define TXM_SWR_AMIC1_CTL    0x0D4
#define TXM_ADC_MUX0_CFG0    0x100
#define TXM_ADC_MUX0_CFG1    0x104
#define TXM_ADC_MUX1_CFG0    0x108
#define TXM_ADC_MUX1_CFG1    0x10C
#define TXM_PATH_CTL         0x400              // bits 3:0 rate (4 = 48 kHz), 4 mute, 5 clock
#define TXM_PATH_CFG0        0x404              // bits 2:1 mode, 6:5 high pass corner, 7 digital microphone
#define TXM_VOL_CTL          0x40C
#define TXM_PATH_SEC2        0x418
#define TXM_PATH_SEC7        0x42C
#define TXM_DEC1             0x80
#define MAX_UNDO   160
#define MAX_WRITES 384

typedef struct {                                // one SoundWire master and the codec device on it
    ULONG Blk, Gate, Id1, Dev, Depth, CmdErrors;
    UCHAR ReadId, WriteId;
    BOOLEAN On;
} BUS;
enum { TXB, RXB };
static struct {                                 // the codec part: on while the microphones or the earpiece are on
    volatile UCHAR *Map[BLOCKS];
    BUS Bus[2];
    BOOLEAN On, ClockOn[2], RxReady;            // RxReady: RX pins, RX macro and RX bus are set up (by the earpiece); they stay until CoreOff
    ULONG Mismatches, Writes, WriteLog[MAX_WRITES];
    struct { UCHAR Block; USHORT Off; ULONG Old; } Old[MAX_UNDO]; ULONG Olds;
} cx;
static struct {                                 // the microphones
    UCHAR Hpf, Hpf1; ULONG TopFails;
    BOOLEAN PortSet, PortOn, CodecOn, PathOn, Path1On, Mapped, StreamOpen, CoppOpen, Unmuted, Unmuted1, Final;
    ULONG MapHandle; USHORT Copp;
    struct { APR_HDR H; ULONG P[5]; } Rd[MIC_SLOTS];    // read requests handed over; a slot is used again only after its answer
    struct { ULONG Size, Offset; } Got[MIC_SLOTS];
    ULONG Sent, Done, Copied, ReadError; ULONGLONG Start, LastDone;
    struct { ULONG Buffers, Short, MaxGapMs, FirstMs; } Stat;
} m;

static void MicStage(ULONG s) { PutU(L"MicStage", s); if (g.Key && !g.MicProven) ZwFlushKey(g.Key); }

// --- answers of the ADSP to our read requests, called by Drain in the order they arrive
static void MicDone(const APR_HDR *hd, const ULONG *w)  // status, address, map handle, bytes, offset
{
    ULONG k = m.Done % MIC_SLOTS;
    if (hd->Opcode == ASM_READ_DONE) {
        if (m.Done != m.Sent && hd->Token == m.Rd[k].H.Token && !w[0] && w[1] == m.Rd[k].P[0] && w[2] == ADSP_SID && w[4] <= MIC_SLOT && w[5] <= MIC_SLOT - w[4]) {
            ULONGLONG now = KeQueryInterruptTime(); ULONG ms = (ULONG)((now - m.LastDone) / 10000);
            if (!m.Done) m.Stat.FirstMs = (ULONG)((now - m.Start) / 10000); else if (ms > m.Stat.MaxGapMs) m.Stat.MaxGapMs = ms;
            m.LastDone = now; m.Got[k].Size = w[4]; m.Got[k].Offset = w[5]; m.Done++;
        } else if (!m.ReadError) m.ReadError = w[0] ? w[0] : 0xFFFF;
    } else if (hd->Opcode == APR_BASIC_RSP && w[0] == ASM_READ && w[1] && !m.ReadError) m.ReadError = w[1];
}

// --- ADSP side of the recording
static BOOLEAN MicClock(ULONG i, ULONG hz)
{
    struct { ULONG Size, Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor, Id, Hz; USHORT Attr, Root; ULONG Enable; } p =
        { 12 + 20, 0, 0, 0, 0x1028F, 0x10290, 20, 0, 1, CLK_TX_MCLK + i, hz, 1, 0, hz != 0 };
    _Static_assert(sizeof p == 16 + 12 + 20, "size");
    return Cmd(APR_SVC_AFE, AFE_SVC_PARAM, &p, sizeof p, 0);
}
static BOOLEAN MicPortConfig(void)              // codec DMA: 48 kHz, 16 bit, 2 channels, mask 3 like Linux (mask 1 got error 2)
{
    struct { USHORT Port, Size; ULONG Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor, Rate; USHORT Bits, Format, Channels, Mask; ULONG Pad[5]; } p =
        { PORT_MIC, 12 + 36, 0, 0, 0, 0x1020C, 0x102B8, 36, 0, 1, SPK_RATE, 16, 0, MIC_CHANNELS, (1 << MIC_CHANNELS) - 1, { 0 } };
    _Static_assert(sizeof p == 16 + 12 + 36, "size");
    return Cmd(APR_SVC_AFE, AFE_PORT_PARAM, &p, sizeof p, 0);
}
static BOOLEAN MicPort(ULONG opcode) { ULONG p = PORT_MIC; return Cmd(APR_SVC_AFE, opcode, &p, sizeof p, 0); }
static BOOLEAN MicMemMap(void)
{
    struct { USHORT Pool, Regions; ULONG Flags, Lsw, Msw, Size; } p = { 3, 1, 0, g.Address + MIC_AT, ADSP_SID, MIC_SIZE };
    _Static_assert(sizeof p == 20, "size");
    m.Mapped = TRUE;
    if (Cmd(APR_SVC_ASM, ASM_MEM_MAP, &p, sizeof p, ASM_MEM_MAP_RSP) && g.Answer[0]) { m.MapHandle = g.Answer[0]; return TRUE; }
    if (Refused(ASM_MEM_MAP)) m.Mapped = FALSE;
    return FALSE;
}
static BOOLEAN MicStreamOpen(void)              // from the device matrix, no processing, plain PCM
{
    struct { ULONG Mode, Source, Topology, Format; USHORT Bits, Rsv; } p = { 0, 0, 0x10C68, 0x10DA5, 16, 0 };
    _Static_assert(sizeof p == 20, "size");
    m.StreamOpen = TRUE;
    if (CmdPort(APR_SVC_ASM, MIC_PORT, MIC_PORT, ASM_OPEN_READ, &p, sizeof p, 0)) return TRUE;
    if (Refused(ASM_OPEN_READ)) m.StreamOpen = FALSE;
    return FALSE;
}
static BOOLEAN MicDeviceOpen(void)              // live recording path, values of the port
{
    struct { USHORT Flags, Path, Port, Port2; ULONG Topology; USHORT Channels, Bits; ULONG Rate; UCHAR Map[8]; } p = { 0, 2, PORT_MIC, 0, 0x10312, MIC_CHANNELS, 16, SPK_RATE, { 1, 2 } };
    _Static_assert(sizeof p == 28, "size");
    if (!CmdPort(APR_SVC_ADM, PORT_MIC, PORT_MIC, ADM_OPEN, &p, sizeof p, ADM_OPEN_RSP) || g.Answer[0] || (USHORT)g.Answer[1] == 0xFF) return FALSE;
    m.Copp = (USHORT)g.Answer[1];
    return m.CoppOpen = TRUE;
}
static BOOLEAN MicRoute(void)                   // recording matrix
{
    struct { ULONG Matrix, Sessions; USHORT Session, Copps, Copp, Rsv; } p = { 1, 1, MIC_SESSION, 1, 0, 0 };
    _Static_assert(sizeof p == 16, "size");
    p.Copp = m.Copp;
    return Cmd(APR_SVC_ADM, ADM_MAP, &p, sizeof p, 0);
}
static BOOLEAN MicEncoder(void)
{
    struct { ULONG Param, ParamSize, Frames, BlockSize; USHORT Channels, Bits; ULONG Rate; USHORT Signed, Rsv; UCHAR Map[8]; } p =
        { 0x10DA3, 28, 0, 20, MIC_CHANNELS, 16, SPK_RATE, 1, 0, { 1, 2 } };
    _Static_assert(sizeof p == 36, "size");
    return CmdPort(APR_SVC_ASM, MIC_PORT, MIC_PORT, ASM_ENC_PARAM, &p, sizeof p, 0);
}
static BOOLEAN MicStreamRun(void) { ULONG p[3] = { 0 }; return CmdPort(APR_SVC_ASM, MIC_PORT, MIC_PORT, ASM_RUN, p, sizeof p, 0); }
static BOOLEAN MicRead(void)                    // hands the next free buffer to the ADSP, does not wait
{
    ULONG i = m.Sent % MIC_SLOTS, *p = m.Rd[i].P; APR_HDR *h = &m.Rd[i].H;
    h->Field = APR_SEQ_CMD; h->Size = sizeof m.Rd[0]; h->SrcSvc = h->DstSvc = APR_SVC_ASM; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = h->DstPort = MIC_PORT; h->Token = 0x4d380000 | (m.Sent & 0xFFFF); h->Opcode = ASM_READ;
    p[0] = g.Address + MIC_AT + i * MIC_SLOT; p[1] = ADSP_SID; p[2] = m.MapHandle; p[3] = MIC_PERIOD; p[4] = m.Sent;
    m.Sent++;
    if (!g.Api.Tx(g.Handle, h, h, h->Size, GLINK_TX_REQ_INTENT)) return TRUE;
    if (!m.ReadError) m.ReadError = 0xFFFE;
    return FALSE;
}

// --- registers of the audio block
static BOOLEAN Usable(ULONG b) { return cx.Map[b] && (b == B_TLMM || !g.RemoteGone); }
static BOOLEAN MapBlock(ULONG b)
{
    PHYSICAL_ADDRESS a; a.QuadPart = Block[b].Phys;
    if (!cx.Map[b]) cx.Map[b] = MmMapIoSpaceEx(a, Block[b].Size, PAGE_READWRITE | PAGE_NOCACHE);
    return cx.Map[b] != NULL;
}
static ULONG MRd(ULONG b, ULONG off) { return Usable(b) ? READ_REGISTER_ULONG((volatile ULONG *)(cx.Map[b] + off)) : 0; }
static void MWr(ULONG b, ULONG off, ULONG v) { if (Usable(b)) WRITE_REGISTER_ULONG((volatile ULONG *)(cx.Map[b] + off), v); }
// Changes some bits and remembers the first value of the register for CoreOff. TRUE: the bits read back as written.
static BOOLEAN MSet(ULONG b, ULONG off, ULONG mask, ULONG v)
{
    ULONG i, old;
    if (!Usable(b)) return FALSE;
    old = MRd(b, off);
    for (i = 0; i < cx.Olds && (cx.Old[i].Block != b || cx.Old[i].Off != off); i++) ;
    if (i == cx.Olds) {
        if (i == MAX_UNDO) return FALSE;
        cx.Old[i].Block = (UCHAR)b; cx.Old[i].Off = (USHORT)off; cx.Old[i].Old = old; cx.Olds++;
    }
    MWr(b, off, (old & ~mask) | v);
    return (MRd(b, off) & mask) == v;
}
static BOOLEAN Sane(const ULONG *v, ULONG n)     // all ones: the block does not answer, then nothing is written to it
{
    while (n--) if (v[n] == 0xFFFFFFFF) return FALSE;
    return !g.RemoteGone;
}
// The registers of decimator 1 (top microphone) do not stop the start: a value that does not read back sets a bit in MicTopFails.
// SEC7 of decimator 1 (bit 0) never reads back on the phone, as in m52mic v4/v5; the recording works all the same.
static void Top(ULONG bit, BOOLEAN ok) { if (!ok) m.TopFails |= 1u << bit; }

static BOOLEAN MicPinsOn(void)                  // function 1 (SoundWire), 2 mA; clock without pull, data with bus keeper; slew rate 1
{
    ULONG i, v[5]; BOOLEAN ok = TRUE;
    for (i = 0; i < 5; i++) if (!MapBlock(B_PIN0 + i)) return FALSE;
    for (i = 0; i < 5; i++) v[i] = MRd(B_PIN0 + i, 0);
    if (!g.MicProven) Put(L"MicPinsBefore", REG_BINARY, v, sizeof v);
    if (!Sane(v, RTL_NUMBER_OF(v))) return FALSE;
    ok &= MSet(B_SLEW, 0, 0xFF, 0x55);
    for (i = 0; i < 4; i++) ok &= MSet(B_PIN0 + i, 0, 0x3FF, i ? 0x006 : 0x004);
    return ok;
}
static BOOLEAN MacrosOn(void)                   // lpass-va-macro.c (frame sync generator), lpass-tx-macro.c
{
    BOOLEAN ok = TRUE; ULONG v[7];
    if (!MapBlock(B_VA) || !MapBlock(B_TX)) return FALSE;
    v[0] = MRd(B_VA, 0x00); v[1] = MRd(B_VA, 0x04); v[2] = MRd(B_VA, 0x80); v[3] = MRd(B_TX, 0x00); v[4] = MRd(B_TX, 0x04); v[5] = MRd(B_TX, 0x08); v[6] = MRd(B_TX, 0x90);
    if (!g.MicProven) Put(L"MicMacrosBefore", REG_BINARY, v, sizeof v);
    if (!Sane(v, RTL_NUMBER_OF(v))) return FALSE;
    ok &= MSet(B_VA, 0x00, 1, 1);
    MSet(B_VA, 0x04, 3, 3);                     // bit 1 clears the counter
    ok &= MSet(B_VA, 0x04, 3, 1);
    ok &= MSet(B_VA, 0x80, 2, 2);
    MSet(B_TX, 0x08, 2, 2);                     // reset of the SoundWire block around its clock enable
    ok &= MSet(B_TX, 0x08, 1, 1);
    ok &= MSet(B_TX, 0x08, 2, 0);
    ok &= MSet(B_TX, 0x00, 1, 1);
    MSet(B_TX, 0x90, 1, 1);                     // 9.6 MHz mode; reads back as 0 on the phone, Linux only looks at its cached copy
    ok &= MSet(B_TX, 0x04, 1, 1);
    ok &= MSet(B_TX, TXM_PATH_SEC7, 0x3F, 0x0A);            // component probe of the TX macro
    Top(0, MSet(B_TX, TXM_PATH_SEC7 + TXM_DEC1, 0x3F, 0x0A));
    ok &= MSet(B_TX, TXM_SWR_AMIC0_CTL, 0xFFFFFFFF, 0);
    ok &= MSet(B_TX, TXM_SWR_AMIC1_CTL, 0xFFFFFFFF, 0);
    return ok;
}
static BOOLEAN BusFound(BUS *b)                 // only reads the bus master; nothing is written to a block that is not the expected one
{
    ULONG v;
    if (!MapBlock(b->Blk)) return FALSE;
    v = MRd(b->Blk, SWR_VERSION);
    if (v >> 16 != 0x0106) { PutU(b->Blk == B_SWR ? L"MicBusVersion" : L"EarBusVersion", v); return FALSE; }
    b->Depth = MRd(b->Blk, SWR_COMP_PARAMS) >> 10 & 0x1F;
    return b->Depth != 0;
}
static BOOLEAN CodecReset(void)
{
    ULONG v;
    MSet(B_TLMM, 4, 2, 0);                      // low first, then output enable: GPIO function, 2 mA, no pull
    if (!MSet(B_TLMM, 0, 0x3FF, 0x200)) return FALSE;
    Pause(1);
    MSet(B_TLMM, 4, 2, 2);
    Pause(5);
    v = MRd(B_TLMM, 4);
    return (v & 3) == 3;                        // driven high and really high
}
static BOOLEAN BusOn(BUS *b)                    // qcom_swrm_init; the interrupt to the CPU stays off, this driver polls
{
    ULONG i, v, s = b->Blk;
    if (!MapBlock(B_CGCR)) return FALSE;
    v = MRd(B_CGCR, b->Gate);
    if (!Sane(&v, 1)) return FALSE;
    MSet(B_CGCR, b->Gate, 2, 2); Pause(1);
    if (!MSet(B_CGCR, b->Gate, 2, 0)) return FALSE;     // clock gating by software
    b->On = TRUE;
    MWr(s, SWR_INT_CPU_EN, 0);
    MWr(s, SWR_FRAME_BANK(0), FRAME_SHAPE);
    MWr(s, SWR_ENUM_CFG, 1);
    MWr(s, SWR_INT_MASK, 0x1FFFF);
    v = MRd(s, SWR_MCP_CFG);
    MWr(s, SWR_MCP_CFG, (v & ~(0x1Fu << 17)) | 0x1Fu << 17);
    MWr(s, SWR_BUS_CTRL, 2);
    MWr(s, SWR_FIFO_CFG, 0x80000007);
    MWr(s, SWR_COMP_CFG, 1);
    MWr(s, SWR_COMP_CFG, 2);
    MWr(s, SWR_INT_CLEAR, 0xFFFFFFFF);
    MWr(s, SWR_COMP_CFG, 3);
    for (i = 0; i < 100 && !g.RemoteGone; i++) { if (MRd(s, SWR_COMP_STATUS) & 1) return TRUE; Pause(1); }
    return FALSE;
}
static ULONG FindCodec(BUS *b)                  // waits until the codec device has reported on the bus; its device number or 0
{
    ULONG i, n, st, s = b->Blk;
    for (i = 0; i < 100 && !g.RemoteGone; i++) {
        st = MRd(s, SWR_SLV_STATUS);
        for (n = 1; n <= MAX_DEVICES; n++)
            if (st >> 2 * n & 3 && MRd(s, SWR_DEV_ID(n)) == b->Id1 && (MRd(s, SWR_DEV_ID(n) + 4) & 0xFFFF) == CODEC_ID2) return n;
        Pause(10);
    }
    return 0;
}
static BOOLEAN BusRead(BUS *b, USHORT reg, UCHAR *val)
{
    ULONG i, k, v, cmd, s = b->Blk;
    if (!b->On || !b->Dev) return FALSE;        // only a running bus with the codec found on it
    b->ReadId = b->ReadId < 14 ? b->ReadId + 1 : 0;
    cmd = reg | (ULONG)b->ReadId << 16 | b->Dev << 20 | 1u << 24;
    for (k = 0; k < 3 && !g.RemoteGone; k++) {
        if (k) { Pause(1); MWr(s, SWR_FIFO_CMD, 1); }           // flush before another try
        MWr(s, SWR_RD_CMD, cmd);
        for (i = 0; i < 3000 && !g.RemoteGone; i++) { KeStallExecutionProcessor(10); if (MRd(s, SWR_FIFO_STATUS) >> 16 & 0x1F) break; }   // up to 30 ms
        if (i == 3000 || g.RemoteGone) return FALSE;
        v = MRd(s, SWR_RD_FIFO);
        if ((v >> 8 & 15) == b->ReadId) { *val = (UCHAR)v; return TRUE; }
    }
    return FALSE;
}
// One write over the bus (qcom_swrm_cmd_fifo_wr_cmd). The codec does not answer writes: an error shows up as bit 7 of the interrupt status.
static BOOLEAN BusWrite(BUS *b, ULONG dev, USHORT reg, UCHAR val)
{
    ULONG i, id, s = b->Blk;
    if (!b->On || (dev != BROADCAST && !b->Dev)) return FALSE;
    for (i = 0; i < 20 && !g.RemoteGone; i++) { if ((MRd(s, SWR_FIFO_STATUS) >> 8 & 0x1F) < b->Depth) break; Pause(1); }
    if (i == 20 || g.RemoteGone) return FALSE;
    if (dev == BROADCAST) { id = BROADCAST; MWr(s, SWR_INT_CLEAR, 1u << 10); }
    else { b->WriteId = b->WriteId < 14 ? b->WriteId + 1 : 0; id = b->WriteId; }
    MWr(s, SWR_WR_CMD, reg | id << 16 | dev << 20 | (ULONG)val << 24);
    if (dev == BROADCAST)                       // Linux waits for "special command finished"
        for (i = 0; ; i++) { if (MRd(s, SWR_INT_STATUS) & 1u << 10) break; if (i == 20 || g.RemoteGone) return FALSE; Pause(1); }
    if (MRd(s, SWR_INT_STATUS) & 1u << 7) { b->CmdErrors++; MWr(s, SWR_INT_CLEAR, 1u << 7); }
    return TRUE;
}
// Register of a codec device like regmap_update_bits, then read back. A difference is counted, not treated as an error (as in m52mic).
// The log keeps bus (bit 31: RX), register, value written and value read.
static BOOLEAN DevSet(BUS *b, USHORT reg, UCHAR mask, UCHAR v)
{
    UCHAR old, now;
    if (!BusRead(b, reg, &old) || !BusWrite(b, b->Dev, reg, (UCHAR)((old & ~mask) | v)) || !BusRead(b, reg, &now)) return FALSE;
    if ((now & mask) != v) cx.Mismatches++;
    if (cx.Writes < MAX_WRITES) cx.WriteLog[cx.Writes++] = (ULONG)(b->Blk == B_SWRX) << 31 | (ULONG)reg << 16 | (ULONG)((old & ~mask) | v) << 8 | now;
    return TRUE;
}
static BOOLEAN CodecRead(USHORT reg, UCHAR *v) { return BusRead(&cx.Bus[TXB], reg, v); }     // the codec registers are reached over the TX bus
static BOOLEAN CodecSet(USHORT reg, UCHAR mask, UCHAR v) { return DevSet(&cx.Bus[TXB], reg, mask, v); }
#define CS(r, mk, v) do { if (!CodecSet(r, mk, v)) return FALSE; } while (0)

static BOOLEAN CodecInit(void)                  // wcd938x_set_micbias_data, wcd938x_io_init, interrupt levels, then the mixer values
{
    ULONG i;
    CS(WCD_ANA_MICB1, 0x3F, MICB_VOUT); CS(WCD_ANA_MICB2, 0x3F, MICB_VOUT); CS(WCD_ANA_MICB3, 0x3F, MICB_VOUT); CS(WCD_ANA_MICB4, 0x3F, MICB_VOUT);
    CS(WCD_SLEEP_CTL, 0x0E, 0x0E);
    CS(WCD_SLEEP_CTL, 0x80, 0x80);
    Pause(1);
    CS(WCD_SLEEP_CTL, 0x40, 0x40);
    Pause(1);
    CS(WCD_LDORXTX_CONFIG, 0x10, 0x00);
    CS(WCD_VBG_FINE_ADJ, 0xF0, 0x80);
    CS(WCD_ANA_BIAS, 0x80, 0x80);
    CS(WCD_ANA_BIAS, 0x40, 0x40);
    Pause(10);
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
    CS(WCD_ANA_TX_CH1, 0x1F, ADC_GAIN);
    CS(WCD_ANA_TX_CH3, 0x1F, ADC_GAIN);
    CS(WCD_TX_NEW_AMIC_MUX_CFG, 0x40, 0x00);   // "ADC3 MUX" = INP4
    CS(WCD_CDC_EAR_PATH_CTL, 0x01, 0x00);       // earpiece mixer values: "RDAC3_MUX" = RX1, "EAR_PA Volume"
    CS(WCD_ANA_EAR_COMP, 0x7C, EAR_GAIN << 2);
    return TRUE;
}
// UCM values: TX SMIC MUX0 = ADC0, TX SMIC MUX1 = SWR_DMIC0 (= SWR_MIC4), TX DEC0/1 MUX = SWR_MIC, DEC MODE default, volume 94, 48 kHz
static BOOLEAN MacroMixer(void)
{
    BOOLEAN ok = TRUE;
    ok &= MSet(B_TX, TXM_ADC_MUX0_CFG0, 0x0F, 1);
    ok &= MSet(B_TX, TXM_PATH_CFG0, 0x80, 0);   // not a digital microphone
    ok &= MSet(B_TX, TXM_ADC_MUX0_CFG1, 0x03, 1);
    ok &= MSet(B_TX, TXM_VOL_CTL, 0xFF, DEC_GAIN);
    ok &= MSet(B_TX, TXM_PATH_CTL, 0x0F, 4);    // tx_macro_hw_params
    Top(5, MSet(B_TX, TXM_ADC_MUX1_CFG0, 0x0F, 5));
    Top(6, MSet(B_TX, TXM_PATH_CFG0 + TXM_DEC1, 0x80, 0x80));    // tx_macro_update_smic_sel_v9: inputs from SWR_MIC4 up count as digital
    Top(7, MSet(B_TX, TXM_ADC_MUX1_CFG1, 0x03, 1));
    Top(8, MSet(B_TX, TXM_VOL_CTL + TXM_DEC1, 0xFF, DEC_GAIN));
    Top(9, MSet(B_TX, TXM_PATH_CTL + TXM_DEC1, 0x0F, 4));
    return ok;
}

// SoundWire stream of ports 1 and 2 (drivers/soundwire/stream.c: sdw_program_port_params, sdw_notify_config, sdw_enable_disable_ports)
static BOOLEAN PortParams(ULONG bank, BOOLEAN enable)
{
    ULONG k;
    m.PortSet = TRUE;
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) {
        ULONG p = Ports[k].Port;
        CS((USHORT)DP_PORTCTRL(p), 0x0F, 0);    // normal data, isochronous
        CS((USHORT)DP_BLOCKCTRL1(p), 0xFF, 0);  // 1 bit per sample
        CS((USHORT)DP_SAMPLECTRL1(p, bank), 0xFF, Ports[k].Si);
        CS((USHORT)DP_OFFSETCTRL1(p, bank), 0xFF, Ports[k].Off);
        CS((USHORT)DP_LANECTRL(p, bank), 0xFF, Ports[k].Lane);
        // Linux never reads these back; on the phone HCTRL reads 0 (m52mic v1 stopped there), so they are not checked
        MSet(B_SWR, SWR_PORT_CTRL(p, bank), 0xFFFFFFFF, (ULONG)Ports[k].Off << 8 | Ports[k].Si);
        MSet(B_SWR, SWR_PORT_LANE(p, bank), 0xFFFFFFFF, Ports[k].Lane);
        MSet(B_SWR, SWR_PORT_HCTRL(p, bank), 0xFFFFFFFF, 0xF0);
        MSet(B_SWR, SWR_PORT_BLOCK1(p), 0xFFFFFFFF, 0);
    }
    if (!BusWrite(&cx.Bus[TXB], cx.Bus[TXB].Dev, (USHORT)SCP_HOST_CLK_DIV2(bank), 1)) return FALSE;     // wcd_bus_config
    if (enable) for (k = 0; k < RTL_NUMBER_OF(Ports); k++) {
        CS((USHORT)DP_CHANNELEN(Ports[k].Port, bank), 0xFF, 1);
        MSet(B_SWR, SWR_PORT_CTRL(Ports[k].Port, bank), 0xFFu << 24, 1u << 24);
    }
    return !g.RemoteGone;
}
static BOOLEAN BankSwitch(ULONG to)             // qcom_swrm_pre_bank_switch, then the broadcast of the frame shape into the other bank
{
    ULONG i;
    MWr(B_SWR, SWR_FRAME_BANK(to), (MRd(B_SWR, SWR_FRAME_BANK(to)) & ~0xFFu) | FRAME_SHAPE);
    if (!BusWrite(&cx.Bus[TXB], BROADCAST, (USHORT)SCP_FRAMECTRL(to), FRAME_SHAPE)) return FALSE;
    for (i = 0; i < 20 && !g.RemoteGone; i++) { if ((MRd(B_SWR, SWR_MCP_STATUS) & 1) == to) return TRUE; Pause(1); }
    return FALSE;
}
static BOOLEAN SwrStreamOn(void)                // sdw_prepare_stream, then sdw_enable_stream: two bank switches like Linux
{
    ULONG b = MRd(B_SWR, SWR_MCP_STATUS) & 1;
    return PortParams(!b, FALSE) && BankSwitch(!b) && PortParams(b, TRUE) && BankSwitch(b);
}
static void SwrStreamOff(void)                  // sdw_disable_stream: the other bank has no channel enabled
{
    BUS *t = &cx.Bus[TXB]; ULONG b = MRd(B_SWR, SWR_MCP_STATUS) & 1, k;
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) { BusWrite(t, t->Dev, (USHORT)DP_CHANNELEN(Ports[k].Port, !b), 0); MSet(B_SWR, SWR_PORT_CTRL(Ports[k].Port, !b), 0xFFu << 24, 0); }
    BankSwitch(!b);
    for (k = 0; k < RTL_NUMBER_OF(Ports); k++) { BusWrite(t, t->Dev, (USHORT)DP_CHANNELEN(Ports[k].Port, b), 0); MSet(B_SWR, SWR_PORT_CTRL(Ports[k].Port, b), 0xFFu << 24, 0); }
}

// Decimator 1: input SWR_MIC4 counts as a digital microphone in this TX macro version, so it gets the zero gate step and 40 ms to unmute.
static void Dec1On(void)
{
    ULONG d = TXM_DEC1;
    m.Path1On = TRUE;
    Top(1, MSet(B_TX, TXM_SWR_DMIC0_CTL, 0x0E, 0)); Top(2, MSet(B_TX, TXM_PATH_CFG0 + d, 0x06, 0)); Top(3, MSet(B_TX, TXM_PATH_CTL + d, 0x10, 0x10));
    Top(4, MSet(B_TX, TXM_PATH_CTL + d, 0x20, 0x20));
    MSet(B_TX, TXM_PATH_SEC2 + d, 0x01, 0x00);
    Pause(1);
    m.Hpf1 = (UCHAR)(MRd(B_TX, TXM_PATH_CFG0 + d) >> 5 & 3);
    if (m.Hpf1 != HPF_150HZ) {
        MSet(B_TX, TXM_PATH_CFG0 + d, 0x60, HPF_150HZ << 5);
        MSet(B_TX, TXM_PATH_SEC2 + d, 0x03, 0x02);
        MSet(B_TX, TXM_PATH_SEC2 + d, 0x03, 0x00);
        MSet(B_TX, TXM_PATH_SEC2 + d, 0x03, 0x01);
        Pause(6);
    }
    MWr(B_TX, TXM_VOL_CTL + d, MRd(B_TX, TXM_VOL_CTL + d));
}
// Capture path in the order DAPM powers it: supplies (MIC BIAS1/3), decimators, ADC requests and mixers, ADCs
static BOOLEAN MicPathOn(void)
{
    m.CodecOn = TRUE;
    CS(WCD_CDC_DIG_CLK_CTL, 0xF0, 0xF0);        // wcd938x_micbias_control MICB_ENABLE
    CS(WCD_CDC_ANA_CLK_CTL, 0x10, 0x10);
    CS(WCD_CDC_ANA_TX_CLK_CTL, 0x01, 0x01);
    CS(WCD_ANA_MICB1, 0xC0, 0x40);
    CS(WCD_ANA_MICB3, 0xC0, 0x40);
    Pause(1);
    m.PathOn = TRUE;                            // tx_macro_enable_dec PRE_PMU and POST_PMU for the analog microphone on decimator 0
    if (!MSet(B_TX, TXM_PATH_CFG0, 0x06, 0) || !MSet(B_TX, TXM_PATH_CTL, 0x10, 0x10) || !MSet(B_TX, TXM_PATH_CTL, 0x20, 0x20)) return FALSE;
    m.Hpf = (UCHAR)(MRd(B_TX, TXM_PATH_CFG0) >> 5 & 3);
    if (m.Hpf != HPF_150HZ) {
        MSet(B_TX, TXM_PATH_CFG0, 0x60, HPF_150HZ << 5);
        MSet(B_TX, TXM_PATH_SEC2, 0x03, 0x02);
        MSet(B_TX, TXM_PATH_SEC2, 0x03, 0x01);
        Pause(6);
    }
    MWr(B_TX, TXM_VOL_CTL, MRd(B_TX, TXM_VOL_CTL));    // gain again after the decimator is on
    Dec1On();
    CS(WCD_CDC_REQ_CTL, 0x02, 0x02);            // wcd938x_adc_enable_req PRE_PMU, ADC mode normal: ADC1, then ADC3
    CS(WCD_CDC_REQ_CTL, 0x01, 0x00);
    CS(WCD_ANA_TX_CH2, 0x40, 0x40);
    CS(WCD_CDC_TX_ANA_MODE_0_1, 0x0F, 0x03);
    CS(WCD_CDC_DIG_CLK_CTL, 0x10, 0x10);
    CS(WCD_ANA_TX_CH2, 0x40, 0x00);
    CS(WCD_ANA_TX_CH4, 0x40, 0x40);
    CS(WCD_CDC_TX_ANA_MODE_2_3, 0x0F, 0x03);
    CS(WCD_CDC_DIG_CLK_CTL, 0x40, 0x40);
    CS(WCD_ANA_TX_CH4, 0x40, 0x00);
    CS(WCD_SWR_TX_CLK_RATE, 0xFF, 0x00);        // wcd938x_tx_swr_ctrl PRE_PMU: 9.6 MHz for ADC_NORMAL
    CS(WCD_CDC_ANA_CLK_CTL, 0x08, 0x08);        // wcd938x_codec_enable_adc PRE_PMU
    CS(WCD_CDC_ANA_CLK_CTL, 0x10, 0x10);
    return MSet(B_TX, TXM_PATH_CTL, 0x10, 0x00);        // decimator 1 is unmuted after 40 ms by MicService, like Linux
}
static void HighPassFinal(ULONG d, UCHAR hpf)   // tx_macro_tx_hpf_corner_freq_callback; d = 0 or TXM_DEC1
{
    if (hpf == HPF_150HZ) return;
    MSet(B_TX, TXM_PATH_CFG0 + d, 0x60, (ULONG)hpf << 5);
    MSet(B_TX, TXM_PATH_SEC2 + d, 0x03, 0x02);
    if (d) MSet(B_TX, TXM_PATH_SEC2 + d, 0x03, 0x00);
    MSet(B_TX, TXM_PATH_SEC2 + d, 0x03, 0x01);
}
static void MicPathOff(void)                    // power down in reverse: ADCs, mixers, decimators, micbias
{
    UCHAR c;
    if (m.CodecOn && CodecRead(WCD_ANA_MICB1, &c)) {    // the bus still works
        CodecSet(WCD_CDC_ANA_CLK_CTL, 0x08, 0x00);
        CodecSet(WCD_CDC_TX_ANA_MODE_0_1, 0x0F, 0x00);
        CodecSet(WCD_CDC_DIG_CLK_CTL, 0x10, 0x00);
        CodecSet(WCD_CDC_TX_ANA_MODE_2_3, 0x0F, 0x00);
        CodecSet(WCD_CDC_DIG_CLK_CTL, 0x40, 0x00);
        CodecSet(WCD_CDC_ANA_CLK_CTL, 0x10, 0x00);
        CodecSet(WCD_ANA_MICB3, 0xC0, 0x00);
        CodecSet(WCD_ANA_MICB1, 0xC0, 0x00);
    }
    if (m.Path1On) { MSet(B_TX, TXM_PATH_CTL + TXM_DEC1, 0x10, 0x10); MSet(B_TX, TXM_PATH_CTL + TXM_DEC1, 0x20, 0); MSet(B_TX, TXM_PATH_CFG0 + TXM_DEC1, 0x06, 0); }
    if (m.PathOn) { MSet(B_TX, TXM_PATH_CTL, 0x10, 0x10); MSet(B_TX, TXM_PATH_CTL, 0x20, 0); MSet(B_TX, TXM_PATH_CFG0, 0x06, 0); }
}

// The codec part, shared by microphones and earpiece: memory, ADSP and votes (BaseOn), the two 19.2 MHz clocks, TX pins, VA/TX macros,
// TX bus, codec reset, chip ID, codec setup. 0 or the step that failed (1-14), written by "stage".
static ULONG CoreOn(void (*stage)(ULONG))
{
    static const USHORT id[] = { 0x3403, 0x3404 }; static const UCHAR want[] = { 0x0D, 0x01 };     // chip ID of the WCD9385
    ULONG i, r, v; UCHAR c; BUS *t = &cx.Bus[TXB];
    if (cx.On) return 0;
    RtlZeroMemory(&cx, sizeof cx);
    t->Blk = B_SWR; t->Gate = GATE_TX; t->Id1 = CODEC_ID1;
    cx.Bus[RXB].Blk = B_SWRX; cx.Bus[RXB].Gate = GATE_RX; cx.Bus[RXB].Id1 = RX_ID1;
    stage(1); if (!MapBlock(B_TLMM)) return 1;
    v = MRd(B_TLMM, 0);
    if (v & 0x3C) { PutU(L"MicResetPin", v); return 1; }       // not a plain GPIO: somebody uses the pin for something else
    r = BaseOn(stage); if (r) return r;
    stage(6); for (i = 0; i < 2; i++) { cx.ClockOn[i] = TRUE; if (!MicClock(i, 19200000)) return 6; }
    stage(7); if (!MicPinsOn()) return 7;
    stage(8); if (!MacrosOn()) return 8;
    stage(9); if (!BusFound(t)) return 9;
    stage(10); if (!CodecReset()) return 10;
    stage(11); if (!BusOn(t)) return 11;
    stage(12); t->Dev = FindCodec(t); if (!t->Dev) return 12;
    stage(13); for (i = 0; i < RTL_NUMBER_OF(id); i++) if (!CodecRead(id[i], &c) || c != want[i]) return 13;
    stage(14); if (!CodecInit()) return 14;
    cx.On = TRUE;
    return 0;
}
// Only when neither microphones nor earpiece are on, also after a failed start: buses off, every register back, clocks off.
static void CoreOff(void)
{
    ULONG i;
    for (i = 2; i--;) if (cx.Bus[i].On) { ULONG s = cx.Bus[i].Blk; MWr(s, SWR_COMP_CFG, 0); MWr(s, SWR_BUS_CTRL, 0); (void)MRd(s, SWR_COMP_STATUS); }
    for (i = cx.Olds; i--;) { MWr(cx.Old[i].Block, cx.Old[i].Off, cx.Old[i].Old); (void)MRd(cx.Old[i].Block, cx.Old[i].Off); }   // the read makes sure the write has arrived
    for (i = 0; i < BLOCKS; i++) if (cx.Map[i]) { MmUnmapIoSpace((PVOID)cx.Map[i], Block[i].Size); cx.Map[i] = NULL; }
    for (i = 2; i--;) if (cx.ClockOn[i]) MicClock(i, 0);
    PutU(L"MicMismatches", cx.Mismatches); PutU(L"MicCmdErrors", cx.Bus[TXB].CmdErrors); PutU(L"EarCmdErrors", cx.Bus[RXB].CmdErrors);
    if (!g.MicProven || !g.EarProven || cx.Mismatches) Put(L"CodecWrites", REG_BINARY, cx.WriteLog, cx.Writes * sizeof cx.WriteLog[0]);
    RtlZeroMemory(&cx, sizeof cx);
}

// Switches the microphones on. 0 = recording, otherwise the step that failed (2-5: the shared part, 1-14: the codec part).
static ULONG MicTurnOn(void)
{
    ULONG r;
    RtlZeroMemory(&m, sizeof m);
    r = CoreOn(MicStage); if (r) return r;
    MicStage(14); if (!MacroMixer()) return 14;
    MicStage(15); if (!SwrStreamOn()) return 15;
    MicStage(16); if (!MicPortConfig()) return 16;
    m.PortOn = TRUE; if (!MicPort(AFE_PORT_START)) return 16;
    MicStage(17); if (!MicPathOn()) return 17;
    MicStage(18); if (!MicMemMap()) return 18;
    MicStage(19); if (!MicStreamOpen()) return 19;
    MicStage(20); if (!MicDeviceOpen()) return 20;
    MicStage(21); if (!MicRoute()) return 21;
    MicStage(22); if (!MicEncoder()) return 22;
    MicStage(23);                               // from here on the ADSP writes into our memory
    m.Start = m.LastDone = KeQueryInterruptTime();
    while (m.Sent < MIC_SLOTS) if (!MicRead()) return 23;
    if (!MicStreamRun()) return 23;
    g.MicOn = TRUE;
    MicStage(100);
    return 0;
}

// The microphone part back in reverse order, as Linux does when recording stops. Codec part and shared part are switched off by the caller.
static void MicTurnOff(void)
{
    BOOLEAN unused = !g.RemoteGone;             // the ADSP no longer writes into our memory
    g.MicOn = FALSE;
    if (m.StreamOpen && !CmdPort(APR_SVC_ASM, MIC_PORT, MIC_PORT, ASM_CLOSE, NULL, 0, 0)) unused = FALSE;
    if (m.CoppOpen) CmdPort(APR_SVC_ADM, PORT_MIC, m.Copp, ADM_CLOSE, NULL, 0, 0);
    if (m.Mapped && (!unused || !m.MapHandle || !Cmd(APR_SVC_ASM, ASM_MEM_UNMAP, &m.MapHandle, sizeof m.MapHandle, 0))) unused = FALSE;
    MicPathOff();
    if (m.PortSet) SwrStreamOff();
    if (m.PortOn) MicPort(AFE_PORT_STOP);
    m.StreamOpen = m.CoppOpen = m.Mapped = m.PortOn = m.PortSet = m.CodecOn = m.PathOn = m.Path1On = FALSE;
    if (!unused) g.MicKept = TRUE;
    PutU(L"MicTopFails", m.TopFails); PutU(L"MicReadError", m.ReadError);
    Put(L"MicStatistics", REG_BINARY, &m.Stat, sizeof m.Stat);
}

// Hands the next buffer to the Windows ring; without a running capture stream the sound is dropped.
static void MicPush(const UCHAR *data, ULONG n)
{
    KIRQL q; SPK_STREAM *s; ULONG i, at, part;
    KeAcquireSpinLock(&g.StreamLock, &q);
    s = g.MicStream;
    if (s && s->Running && s->Buf && s->Size) {
        ULONGLONG old = s->Pos;
        for (i = 0; i < n; i += part) {
            at = (ULONG)(s->Pos % s->Size); part = min(n - i, s->Size - at);
            RtlCopyMemory(s->Buf + at, data + i, part); s->Pos += part;
        }
        s->Tick = KeQueryInterruptTime(); s->Ticked = TRUE;
        if (s->Packet && old / s->Packet != s->Pos / s->Packet) for (i = 0; i < SPK_EVENTS; i++) if (s->Event[i]) KeSetEvent(s->Event[i], IO_NO_INCREMENT, FALSE);
    }
    KeReleaseSpinLock(&g.StreamLock, q);
}

// Called by the thread while the microphones are on: timed steps of the start, then every finished buffer to Windows and back to the ADSP.
static void MicService(ULONGLONG now)
{
    ULONG ms = (ULONG)((now - m.Start) / 10000);
    if (!m.Unmuted1 && ms >= 40) { m.Unmuted1 = TRUE; Top(10, MSet(B_TX, TXM_PATH_CTL + TXM_DEC1, 0x10, 0x00)); }     // tx_macro_mute_update_callback
    if (!m.Unmuted && ms >= 100) { m.Unmuted = TRUE; MSet(B_TX, TXM_PATH_CTL, 0x10, 0x00); }
    if (!m.Final && ms >= 300) { m.Final = TRUE; HighPassFinal(0, m.Hpf); HighPassFinal(TXM_DEC1, m.Hpf1); }
    while (m.Copied != m.Done && !m.ReadError) {
        ULONG k = m.Copied % MIC_SLOTS, n = min(m.Got[k].Size, MIC_PERIOD) & ~(SPK_FRAME - 1);
        if (m.Got[k].Size != MIC_PERIOD) m.Stat.Short++;
        MicPush((const UCHAR *)g.Sound + MIC_AT + k * MIC_SLOT + m.Got[k].Offset, n);
        m.Copied++; m.Stat.Buffers++;
        if (!MicRead()) break;
    }
}
