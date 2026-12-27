// SPDX-License-Identifier: BSD-2-Clause
// Earpiece of the M52 driver: included by speaker.c after mic.c. It shares the ADSP channel, the memory and the votes with the speaker and
// the codec part (clocks, TX bus, codec setup: CoreOn) with the microphones. Path and values are those of the tested m52ear driver
// (run 3: tone heard), see ../m52-ear-probe/README.md:
//   Windows ring (stereo) -> mono -> both channels -> ASM session 3 -> ADM (playback matrix) -> ADSP port RX_CODEC_DMA_RX_0
//   -> RX macro interpolator 0 -> SoundWire RX port 1 (port 2: class H) -> WCD9385 RDAC3 -> EAR PA -> earpiece.
// The codec needs its supply L17B (1.7 V) for this path. The stock Windows tables do not switch it on, the UEFI image te4-l17b does:
// without it everything is set up without an error and the earpiece stays silent.

#define PORT_EAR     0xB030                     // RX_CODEC_DMA_RX_0, the port the Linux port plays the earpiece on
#define EAR_CHANNELS 2                          // the card forces 2 channels on the port (sm8250_be_hw_params_fixup); interpolator 0 takes channel 0
#define EAR_FIRST    200                        // 2 s of playback: the start counts as proven

// SoundWire RX ports as in the Linux device tree (kodiak swr0): port 1 (HPH) word length 1, sample interval 3, lane 1, no hstart/hstop,
// no block packing; port 2 (class H) word length 7, sample interval 0x3F, lane 0, hstart 3, hstop 6, block packing mode 0. One channel each.
static const struct { UCHAR Port, Si, Lane, Word, Hctrl, Pack; } EarPorts[] = { { 1, 0x03, 1, 1, 0xF0, 0xFF }, { 2, 0x3F, 0, 7, 0x63, 0x00 } };
#define SWR_PORT_BLOCK3(p, b) (0x1138 + 0x100 * ((p) - 1) + 0x40 * (b))  // block packing mode

// WCD938x registers of the earpiece path (sound/soc/codecs/wcd938x.h)
#define WCD_ANA_RX_SUPPLIES  0x3008             // bit 0 RX bias, 1 regulator mode, 2 flyback level, 3 buck level, 6 flyback, 7 buck
#define WCD_ANA_HPH          0x3009
#define WCD_ANA_EAR          0x300A             // bit 7 EAR PA
#define WCD_CLASSH_MODE_2    0x3098
#define WCD_CLASSH_MODE_3    0x3099
#define WCD_FLYBACK_EN       0x30A4             // bit 2 current detection
#define WCD_FLYBACK_VNEG_CTRL_1 0x30A5
#define WCD_FLYBACK_VNEG_CTRL_4 0x30A8
#define WCD_FLYBACK_VNEGDAC_CTRL_2 0x30AF
#define WCD_RX_BIAS_HPH_LOWPOWER 0x30BF
#define WCD_RX_BIAS_FLYB_BUFF 0x30C7
#define WCD_HPH_PA_CTL1      0x30D1
#define WCD_EAR_DAC_CON      0x30EC             // bit 7 sample edge
#define WCD_AUX_AUXPA        0x3128             // bit 4 clock
#define WCD_HPH_NEW_INT_PA_MISC2 0x3138
#define WCD_CDC_RX0_CTL      0x340D             // bit 6 DEM dither, also RX1 0x340E and RX2 0x340F
#define WCD_CDC_HPH_GAIN_CTL 0x344E             // bit 2 HPHL RX
#define WCD_PDM_WD_CTL0      0x3465
// RX macro (sound/soc/codecs/lpass-rx-macro.c)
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

static struct {
    BOOLEAN PortSet, PortOn, RxClkOn, InterpOn, DacOn, PaOn, Mapped, StreamOpen, CoppOpen;
    ULONG MapHandle; USHORT Copp;
    struct { APR_HDR H; ULONG P[8]; } Wr[EAR_SLOTS];    // buffers handed over
    ULONG Sent, Done, WriteError; ULONGLONG LastDone;
    LONG Level; short Last;                     // filtered queue length * 256; last sample, for fading out
    struct { ULONG Steps, Empty, Skipped, MinQueue, MaxQueue, MaxGapMs; } Stat;
} ep;

static void EarStage(ULONG s) { PutU(L"EarStage", s); if (g.Key && !g.EarProven) ZwFlushKey(g.Key); }
static void Wait(ULONG us) { KeStallExecutionProcessor(us > 50 ? 50 : us); if (us > 50) Pause(1); }     // the short pauses of the codec (100 and 500 us)
#define RS(r, mk, v) do { if (!DevSet(&cx.Bus[RXB], r, mk, v)) return FALSE; } while (0)

// --- answers of the ADSP to our buffers, called by Drain in the order they arrive: address, map handle, status
static void EarDone(const APR_HDR *hd, const ULONG *w)
{
    ULONG k = ep.Done % EAR_SLOTS;
    if (hd->Opcode == ASM_WRITE_DONE) {
        if (ep.Done != ep.Sent && hd->Token == ep.Wr[k].H.Token && w[0] == ep.Wr[k].P[0] && w[1] == ADSP_SID && !w[3]) {
            ULONGLONG now = KeQueryInterruptTime(); ULONG ms = (ULONG)((now - ep.LastDone) / 10000);
            if (ms > ep.Stat.MaxGapMs) ep.Stat.MaxGapMs = ms;
            ep.LastDone = now; ep.Done++;
        } else if (!ep.WriteError) ep.WriteError = w[3] ? w[3] : 0xFFFF;
    } else if (hd->Opcode == APR_BASIC_RSP && w[0] == ASM_WRITE && w[1] && !ep.WriteError) ep.WriteError = w[1];
}

// --- ADSP side of the earpiece
static BOOLEAN EarPortConfig(void)              // codec DMA: 48 kHz, 16 bit, 2 channels, mask 3 like q6afe_cdc_dma_port_prepare
{
    struct { USHORT Port, Size; ULONG Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor, Rate; USHORT Bits, Format, Channels, Mask; ULONG Pad[5]; } p =
        { PORT_EAR, 12 + 36, 0, 0, 0, 0x1020C, 0x102B8, 36, 0, 1, SPK_RATE, 16, 0, EAR_CHANNELS, (1 << EAR_CHANNELS) - 1, { 0 } };
    _Static_assert(sizeof p == 16 + 12 + 36, "size");
    return Cmd(APR_SVC_AFE, AFE_PORT_PARAM, &p, sizeof p, 0);
}
static BOOLEAN EarPort(ULONG opcode) { ULONG p = PORT_EAR; return Cmd(APR_SVC_AFE, opcode, &p, sizeof p, 0); }
static BOOLEAN EarMemMap(void)
{
    struct { USHORT Pool, Regions; ULONG Flags, Lsw, Msw, Size; } p = { 3, 1, 0, g.Address + EAR_AT, ADSP_SID, EAR_SIZE };
    _Static_assert(sizeof p == 20, "size");
    ep.Mapped = TRUE;
    if (Cmd(APR_SVC_ASM, ASM_MEM_MAP, &p, sizeof p, ASM_MEM_MAP_RSP) && g.Answer[0]) { ep.MapHandle = g.Answer[0]; return TRUE; }
    if (Refused(ASM_MEM_MAP)) ep.Mapped = FALSE;
    return FALSE;
}
static BOOLEAN EarStreamOpen(void)              // plain PCM into the device matrix, no processing (as the speaker)
{
    struct { ULONG Mode; USHORT Sink, Bits; ULONG Topology, Format; } p = { 0, 0, 16, 0x10C68, 0x10DA5 };
    _Static_assert(sizeof p == 16, "size");
    ep.StreamOpen = TRUE;
    if (CmdPort(APR_SVC_ASM, EAR_PORT, EAR_PORT, ASM_OPEN_WRITE, &p, sizeof p, 0)) return TRUE;
    if (Refused(ASM_OPEN_WRITE)) ep.StreamOpen = FALSE;
    return FALSE;
}
static BOOLEAN EarDeviceOpen(void)              // live playback path, values of the port
{
    struct { USHORT Flags, Path, Port, Port2; ULONG Topology; USHORT Channels, Bits; ULONG Rate; UCHAR Map[8]; } p = { 0, 1, PORT_EAR, 0, 0x10312, EAR_CHANNELS, 16, SPK_RATE, { 1, 2 } };
    _Static_assert(sizeof p == 28, "size");
    if (!CmdPort(APR_SVC_ADM, PORT_EAR, PORT_EAR, ADM_OPEN, &p, sizeof p, ADM_OPEN_RSP) || g.Answer[0] || (USHORT)g.Answer[1] == 0xFF) return FALSE;
    ep.Copp = (USHORT)g.Answer[1];
    return ep.CoppOpen = TRUE;
}
static BOOLEAN EarRoute(void)                   // playback matrix
{
    struct { ULONG Matrix, Sessions; USHORT Session, Copps, Copp, Rsv; } p = { 0, 1, EAR_SESSION, 1, 0, 0 };
    _Static_assert(sizeof p == 16, "size");
    p.Copp = ep.Copp;
    return Cmd(APR_SVC_ADM, ADM_MAP, &p, sizeof p, 0);
}
static BOOLEAN EarFormat(void)
{
    struct { ULONG Size; USHORT Channels, Bits; ULONG Rate; USHORT Signed, Rsv; UCHAR Map[8]; } p = { 20, EAR_CHANNELS, 16, SPK_RATE, 1, 0, { 1, 2 } };
    _Static_assert(sizeof p == 24, "size");
    return CmdPort(APR_SVC_ASM, EAR_PORT, EAR_PORT, ASM_FORMAT, &p, sizeof p, 0);
}
static BOOLEAN EarStreamRun(void) { ULONG p[3] = { 0 }; return CmdPort(APR_SVC_ASM, EAR_PORT, EAR_PORT, ASM_RUN, p, sizeof p, 0); }
static BOOLEAN EarWrite(const short *stereo)    // hands over one step (NULL = silence), does not wait
{
    ULONG i = ep.Sent % EAR_SLOTS, *p = ep.Wr[i].P; APR_HDR *h = &ep.Wr[i].H; short *to = g.Sound + (EAR_AT + i * EAR_SLOT) / 2;
    if (stereo) RtlCopyMemory(to, stereo, SPK_STEP); else RtlZeroMemory(to, SPK_STEP);
    __dsb(_ARM64_BARRIER_SY);
    h->Field = APR_SEQ_CMD; h->Size = sizeof ep.Wr[0]; h->SrcSvc = h->DstSvc = APR_SVC_ASM; h->SrcDomain = APR_DOMAIN_APPS; h->DstDomain = APR_DOMAIN_ADSP;
    h->SrcPort = h->DstPort = EAR_PORT; h->Token = 0x4d3a0000 | (ep.Sent & 0xFFFF); h->Opcode = ASM_WRITE;
    p[0] = g.Address + EAR_AT + i * EAR_SLOT; p[1] = ADSP_SID; p[2] = ep.MapHandle; p[3] = SPK_STEP; p[4] = ep.Sent; p[5] = p[6] = p[7] = 0;
    ep.Sent++;
    if (!g.Api.Tx(g.Handle, h, h, h->Size, GLINK_TX_REQ_INTENT)) return TRUE;
    if (!ep.WriteError) ep.WriteError = 0xFFFE;
    return FALSE;
}

// --- RX side of the audio block: set up once per codec session (cx.RxReady), back with CoreOff
static BOOLEAN RxPinsOn(void)                   // GPIO 3 (clock), 4, 5 like the TX pins: function 1, 2 mA, clock without pull, data with bus keeper
{
    ULONG i, v[3]; BOOLEAN ok = TRUE;
    for (i = 0; i < 3; i++) if (!MapBlock(B_PIN3 + i)) return FALSE;
    for (i = 0; i < 3; i++) v[i] = MRd(B_PIN3 + i, 0);
    if (!g.EarProven) Put(L"EarPinsBefore", REG_BINARY, v, sizeof v);
    if (!Sane(v, RTL_NUMBER_OF(v))) return FALSE;
    ok &= MSet(B_SLEW, 0, 0x3F00, 0x1500);      // slew rate 1 for GPIO 3, 4, 5 (offsets 8, 10, 12)
    for (i = 0; i < 3; i++) ok &= MSet(B_PIN3 + i, 0, 0x3FF, i ? 0x006 : 0x004);
    return ok;
}
// rx_macro_probe (reset of the SoundWire block around its clock enable), rx_macro_mclk_enable, component probe; then the mixer values:
// "RX INT0_1 MIX1 INP0" = RX0, "RX INT0 DEM MUX" = CLSH_DSM_OUT (with look ahead delay), "RX_COMP1" = 0, rx_macro_hw_params 48 kHz.
static BOOLEAN RxMacroOn(void)
{
    BOOLEAN ok = TRUE; ULONG v[3];
    if (!MapBlock(B_RXM)) return FALSE;
    v[0] = MRd(B_RXM, RXM_MCLK_CONTROL); v[1] = MRd(B_RXM, RXM_FS_CNT_CONTROL); v[2] = MRd(B_RXM, RXM_SWR_CONTROL);
    if (!g.EarProven) Put(L"EarMacroBefore", REG_BINARY, v, sizeof v);
    if (!Sane(v, RTL_NUMBER_OF(v))) return FALSE;
    MSet(B_RXM, RXM_SWR_CONTROL, 2, 2);
    ok &= MSet(B_RXM, RXM_SWR_CONTROL, 1, 1);
    ok &= MSet(B_RXM, RXM_SWR_CONTROL, 2, 0);
    ok &= MSet(B_RXM, RXM_MCLK_CONTROL, 3, 3);
    ok &= MSet(B_RXM, RXM_FS_CNT_CONTROL, 2, 0);
    ok &= MSet(B_RXM, RXM_FS_CNT_CONTROL, 1, 1);
    ok &= MSet(B_RXM, RXM_RX0_PATH_SEC7, 7, 2);     // DSM output delay two samples
    ok &= MSet(B_RXM, RXM_RX0_PATH_CFG3, 3, 2);     // DC coefficient two
    ok &= MSet(B_RXM, RXM_INT0_CFG0, 0x0F, 5);
    ok &= MSet(B_RXM, RXM_RX0_PATH_CFG0, 0x08, 0x08);
    ok &= MSet(B_RXM, RXM_RX0_PATH_CFG1, 0x01, 0x01);
    ok &= MSet(B_RXM, RXM_RX0_PATH_CTL, 0x0F, 4);
    return ok;
}

// SoundWire stream of RX ports 1 and 2 (stream.c: sdw_program_port_params, sdw_notify_config, sdw_enable_disable_ports;
// qcom.c: qcom_swrm_transport_params, qcom_swrm_port_params). The codec RX device first, then the master, like Linux.
static BOOLEAN RxPortParams(ULONG bank, BOOLEAN enable)
{
    BUS *b = &cx.Bus[RXB]; ULONG k;
    ep.PortSet = TRUE;
    for (k = 0; k < RTL_NUMBER_OF(EarPorts); k++) {
        USHORT p = EarPorts[k].Port;
        RS((USHORT)DP_PORTCTRL(p), 0x0F, 0);    // normal data, isochronous
        RS((USHORT)DP_BLOCKCTRL1(p), 0xFF, EarPorts[k].Word);
        RS((USHORT)DP_SAMPLECTRL1(p, bank), 0xFF, EarPorts[k].Si);
        RS((USHORT)DP_OFFSETCTRL1(p, bank), 0xFF, 0);
        RS((USHORT)DP_LANECTRL(p, bank), 0xFF, EarPorts[k].Lane);
    }
    for (k = 0; k < RTL_NUMBER_OF(EarPorts); k++) {     // Linux never reads these back, so they are not checked
        ULONG p = EarPorts[k].Port;
        MSet(B_SWRX, SWR_PORT_CTRL(p, bank), 0xFFFFFFFF, EarPorts[k].Si);
        MSet(B_SWRX, SWR_PORT_LANE(p, bank), 0xFFFFFFFF, EarPorts[k].Lane);
        MSet(B_SWRX, SWR_PORT_HCTRL(p, bank), 0xFFFFFFFF, EarPorts[k].Hctrl);
        if (EarPorts[k].Pack != 0xFF) MSet(B_SWRX, SWR_PORT_BLOCK3(p, bank), 0xFFFFFFFF, EarPorts[k].Pack);
        MSet(B_SWRX, SWR_PORT_BLOCK1(p), 0xFFFFFFFF, EarPorts[k].Word);
    }
    if (!BusWrite(b, b->Dev, (USHORT)SCP_HOST_CLK_DIV2(bank), 1)) return FALSE;     // wcd_bus_config
    if (enable) for (k = 0; k < RTL_NUMBER_OF(EarPorts); k++) {
        RS((USHORT)DP_CHANNELEN(EarPorts[k].Port, bank), 0xFF, 1);
        MSet(B_SWRX, SWR_PORT_CTRL(EarPorts[k].Port, bank), 0xFFu << 24, 1u << 24);
    }
    return !g.RemoteGone;
}
static BOOLEAN RxBankSwitch(ULONG to)           // qcom_swrm_pre_bank_switch, then the broadcast of the frame shape into the other bank
{
    ULONG i;
    MWr(B_SWRX, SWR_FRAME_BANK(to), (MRd(B_SWRX, SWR_FRAME_BANK(to)) & ~0xFFu) | FRAME_SHAPE);
    if (!BusWrite(&cx.Bus[RXB], BROADCAST, (USHORT)SCP_FRAMECTRL(to), FRAME_SHAPE)) return FALSE;
    for (i = 0; i < 20 && !g.RemoteGone; i++) { if ((MRd(B_SWRX, SWR_MCP_STATUS) & 1) == to) return TRUE; Pause(1); }
    return FALSE;
}
static BOOLEAN RxStreamOn(void)                 // sdw_prepare_stream, then sdw_enable_stream: two bank switches like Linux
{
    ULONG b = MRd(B_SWRX, SWR_MCP_STATUS) & 1;
    return RxPortParams(!b, FALSE) && RxBankSwitch(!b) && RxPortParams(b, TRUE) && RxBankSwitch(b);
}
static void RxStreamOff(void)                   // sdw_disable_stream: the other bank has no channel enabled
{
    BUS *x = &cx.Bus[RXB]; ULONG b = MRd(B_SWRX, SWR_MCP_STATUS) & 1, k;
    for (k = 0; k < RTL_NUMBER_OF(EarPorts); k++) { BusWrite(x, x->Dev, (USHORT)DP_CHANNELEN(EarPorts[k].Port, !b), 0); MSet(B_SWRX, SWR_PORT_CTRL(EarPorts[k].Port, !b), 0xFFu << 24, 0); }
    RxBankSwitch(!b);
    for (k = 0; k < RTL_NUMBER_OF(EarPorts); k++) { BusWrite(x, x->Dev, (USHORT)DP_CHANNELEN(EarPorts[k].Port, b), 0); MSet(B_SWRX, SWR_PORT_CTRL(EarPorts[k].Port, b), 0xFFu << 24, 0); }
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
static BOOLEAN EarPathOn(void)
{
    BOOLEAN ok = TRUE;
    ep.RxClkOn = TRUE;                          // wcd938x_codec_enable_rxclk PRE_PMU
    CS(WCD_CDC_ANA_CLK_CTL, 0x01, 0x01);
    CS(WCD_ANA_RX_SUPPLIES, 0x01, 0x01);
    CS(WCD_CDC_RX0_CTL, 0x40, 0x00); CS(WCD_CDC_RX0_CTL + 1, 0x40, 0x00); CS(WCD_CDC_RX0_CTL + 2, 0x40, 0x00);
    CS(WCD_CDC_ANA_CLK_CTL, 0x02, 0x02);
    CS(WCD_AUX_AUXPA, 0x10, 0x10);
    ep.InterpOn = TRUE;                         // rx_macro_enable_interp_clk ON for interpolator 0 (HPHL), ear mode, compander off, class H
    ok &= MSet(B_RXM, RXM_RX0_PATH_CTL, 0x10, 0x10);
    ok &= MSet(B_RXM, RXM_RX0_DSM_CTL, 0x01, 0x01);
    ok &= MSet(B_RXM, RXM_RX0_PATH_CFG2, 0x03, 0x03);
    ok &= MSet(B_RXM, RXM_RX0_PATH_CFG1, 0x02, 0x02);      // rx_macro_hphdelay_lutbypass: HPH_L_EAR_SEL
    ok &= MSet(B_RXM, RXM_RX0_PATH_CFG3, 0x03, 0x03);      // rx_macro_config_compander: 48 kHz
    ok &= MSet(B_RXM, RXM_CLSH_CRC, 0x01, 0x01);           // rx_macro_config_classh
    ok &= MSet(B_RXM, RXM_CLSH_K1_LSB, 0xFF, 0xC0);
    ok &= MSet(B_RXM, RXM_CLSH_K1_MSB, 0x0F, 0x00);
    ok &= MSet(B_RXM, RXM_CLSH_HPH_V_PA, 0x3F, 0x39);
    ok &= MSet(B_RXM, RXM_CLSH_DECAY_CTRL, 0x07, 0x00);
    ok &= MSet(B_RXM, RXM_RX0_PATH_CFG0, 0x40, 0x40);
    MWr(B_RXM, RXM_RX0_VOL_CTL, MRd(B_RXM, RXM_RX0_VOL_CTL));  // rx_macro_enable_main_path POST_PMU: gain again
    if (!ok) return FALSE;
    ep.DacOn = TRUE;                            // wcd938x_codec_ear_dac_event PRE_PMU (RDAC3 from RX1, compander off)
    CS(WCD_CDC_HPH_GAIN_CTL, 0x04, 0x04);
    CS(WCD_CDC_DIG_CLK_CTL, 0x01, 0x01);
    Pause(5);
    CS(WCD_FLYBACK_EN, 0x04, 0x00);
    if (!ClassH(TRUE)) return FALSE;
    ep.PaOn = TRUE;                             // wcd938x_codec_enable_ear_pa PRE_PMU, power bit, POST_PMU (LOHIFI: the regulator mode stays)
    CS(WCD_PDM_WD_CTL0, 0x07, 0x03);
    CS(WCD_ANA_EAR_COMP, 0x80, 0x80);
    CS(WCD_ANA_EAR, 0x80, 0x80);
    Pause(6);
    return MSet(B_RXM, RXM_RX0_PATH_CTL, 0x30, 0x20);      // unmute: mute off and the interpolator clock on
}
static void EarPathOff(void)                    // DAPM down: PGA, DAC, mux, supply
{
    UCHAR c; BOOLEAN bus = CodecRead(WCD_ANA_BIAS, &c);
    if (ep.InterpOn) MSet(B_RXM, RXM_RX0_PATH_CTL, 0x10, 0x10);            // mute first (soc_pcm_hw_free)
    if (ep.PaOn && bus) {
        CodecSet(WCD_ANA_EAR, 0x80, 0x00);
        CodecSet(WCD_ANA_EAR_COMP, 0x80, 0x00);
        Pause(7);
        CodecSet(WCD_PDM_WD_CTL0, 0x07, 0x00);
        ClassH(FALSE);
        CodecSet(WCD_FLYBACK_EN, 0x04, 0x04);
    }
    if (ep.DacOn && bus) {
        CodecSet(WCD_CDC_HPH_GAIN_CTL, 0x04, 0x00);
        CodecSet(WCD_CDC_DIG_CLK_CTL, 0x01, 0x00);
        CodecSet(WCD_ANA_EAR_COMP, 0x80, 0x00);
        CodecSet(WCD_EAR_DAC_CON, 0x80, 0x80);
    }
    if (ep.InterpOn) {                          // rx_macro_enable_interp_clk OFF
        MSet(B_RXM, RXM_RX0_PATH_CTL, 0x10, 0x10);
        MSet(B_RXM, RXM_RX0_DSM_CTL, 0x01, 0x00);
        MSet(B_RXM, RXM_RX0_PATH_CTL, 0x20, 0x00);
        MSet(B_RXM, RXM_RX0_PATH_CTL, 0x40, 0x40);
        MSet(B_RXM, RXM_RX0_PATH_CTL, 0x40, 0x00);
        MSet(B_RXM, RXM_RX0_PATH_CTL, 0x0F, 0x04);
        MSet(B_RXM, RXM_RX0_PATH_CFG2, 0x03, 0x00);
        MSet(B_RXM, RXM_CLSH_CRC, 0x01, 0x00);
        MSet(B_RXM, RXM_RX0_PATH_CFG3, 0x03, 0x03);
        MSet(B_RXM, RXM_RX0_PATH_CFG1, 0x02, 0x00);
        MSet(B_RXM, RXM_HPHL_COMP_LUT, 0x80, 0x00);
        MSet(B_RXM, RXM_COMPANDER0_CTL7, 0x20, 0x20);
    }
    if (ep.RxClkOn && bus) {                    // wcd938x_codec_enable_rxclk POST_PMD
        CodecSet(WCD_ANA_RX_SUPPLIES, 0x40, 0x00);
        CodecSet(WCD_ANA_RX_SUPPLIES, 0x80, 0x00);
        CodecSet(WCD_ANA_RX_SUPPLIES, 0x01, 0x00);
        CodecSet(WCD_CDC_ANA_CLK_CTL, 0x02, 0x00);
        CodecSet(WCD_CDC_ANA_CLK_CTL, 0x01, 0x00);
    }
    ep.PaOn = ep.DacOn = ep.InterpOn = ep.RxClkOn = FALSE;
}

// Switches the earpiece on. 0 = playing silence, otherwise the step that failed (2-5: the shared part, 1-14: the codec part).
static ULONG EarTurnOn(void)
{
    ULONG r; BUS *x = &cx.Bus[RXB];
    RtlZeroMemory(&ep, sizeof ep); ep.Stat.MinQueue = ~0u;
    r = CoreOn(EarStage); if (r) return r;
    if (!cx.RxReady) {                          // RX pins, macro and bus: once, they stay until CoreOff
        EarStage(15); if (!RxPinsOn() || !RxMacroOn()) return 15;
        EarStage(16); if (!BusFound(x) || !BusOn(x)) return 16;
        x->Dev = FindCodec(x); if (!x->Dev) return 16;
        cx.RxReady = TRUE;
    }
    EarStage(17); if (!RxStreamOn()) return 17;
    EarStage(18); if (!EarPortConfig()) return 18;
    ep.PortOn = TRUE; if (!EarPort(AFE_PORT_START)) return 18;
    EarStage(19); if (!EarPathOn()) return 19;
    EarStage(20); if (!EarMemMap()) return 20;
    EarStage(21); if (!EarStreamOpen()) return 21;
    EarStage(22); if (!EarDeviceOpen()) return 22;
    EarStage(23); if (!EarRoute()) return 23;
    EarStage(24); if (!EarFormat()) return 24;
    EarStage(25);                               // from here on the ADSP reads our memory
    ep.LastDone = KeQueryInterruptTime();
    while (ep.Sent < TARGET) if (!EarWrite(NULL)) return 25;
    if (!EarStreamRun()) return 25;
    ep.Level = TARGET * 256; g.EarOn = TRUE;
    EarStage(100);
    return 0;
}

// The earpiece part back in reverse order, as Linux does when playback stops. Codec part and shared part are switched off by the caller.
static void EarTurnOff(void)
{
    BOOLEAN unused = !g.RemoteGone;             // the ADSP no longer reads our memory
    if (g.EarOn && !ep.WriteError) {            // let the queue run empty, at most 300 ms
        ULONGLONG end = KeQueryInterruptTime() + 300 * 10000ULL;
        for (;;) {
            LARGE_INTEGER t; ULONGLONG now;
            Drain();
            now = KeQueryInterruptTime();
            if (ep.Done == ep.Sent || ep.WriteError || g.RemoteGone || now >= end) break;
            t.QuadPart = -(LONGLONG)(end - now);
            KeWaitForSingleObject(&g.Work, Executive, KernelMode, FALSE, &t);
        }
        PutU(L"EarPlayed", ep.Done == ep.Sent);
    }
    g.EarOn = FALSE;
    if (ep.InterpOn) MSet(B_RXM, RXM_RX0_PATH_CTL, 0x10, 0x10);            // mute before the stream stops
    if (ep.StreamOpen && !CmdPort(APR_SVC_ASM, EAR_PORT, EAR_PORT, ASM_CLOSE, NULL, 0, 0)) unused = FALSE;
    if (ep.CoppOpen) CmdPort(APR_SVC_ADM, PORT_EAR, ep.Copp, ADM_CLOSE, NULL, 0, 0);
    if (ep.Mapped && (!unused || !ep.MapHandle || !Cmd(APR_SVC_ASM, ASM_MEM_UNMAP, &ep.MapHandle, sizeof ep.MapHandle, 0))) unused = FALSE;
    EarPathOff();
    if (ep.PortSet) RxStreamOff();
    if (ep.PortOn) EarPort(AFE_PORT_STOP);
    ep.StreamOpen = ep.CoppOpen = ep.Mapped = ep.PortOn = ep.PortSet = FALSE;
    if (!unused) g.EarKept = TRUE;
    PutU(L"EarWriteError", ep.WriteError); Put(L"EarStatistics", REG_BINARY, &ep.Stat, sizeof ep.Stat);
}

// Takes one step from the Windows ring of the earpiece, mixes it to mono and passes it on in both channels. Without a running stream
// the ADSP gets silence. Called by Step together with the speaker step, on the clock of the speaker queue (or of this one alone).
static void EarStep(ULONGLONG at)
{
    short out[SPK_FRAMES * 2]; KIRQL q; SPK_STREAM *s; ULONG i, queue; BOOLEAN sound = FALSE; short v;
    KeAcquireSpinLock(&g.StreamLock, &q);
    s = g.EarStream;
    if (s && s->Running) {
        const short *in = (const short *)s->Buf; ULONG at2 = (ULONG)(s->Pos % s->Size) / 2, end = s->Size / 2;
        if (s->Packet && s->Pos && !(s->Pos % s->Packet)) for (i = 0; i < SPK_EVENTS; i++) if (s->Event[i]) KeSetEvent(s->Event[i], IO_NO_INCREMENT, FALSE);
        for (i = 0; i < SPK_FRAMES; i++) {
            v = (short)((in[at2] + in[at2 + 1]) / 2); at2 += 2; if (at2 == end) at2 = 0;    // a ring of whole pages ends inside a step
            if (s->FadeIn) v = (short)(v * (LONG)i / SPK_FRAMES);
            out[2 * i] = out[2 * i + 1] = v;
        }
        s->FadeIn = FALSE; s->Pos += SPK_STEP; s->Tick = at; s->Ticked = TRUE; sound = TRUE;
    }
    KeReleaseSpinLock(&g.StreamLock, q);
    if (!sound) for (i = 0; i < SPK_FRAMES; i++) out[2 * i] = out[2 * i + 1] = (short)(ep.Last * (LONG)(SPK_FRAMES - 1 - i) / SPK_FRAMES);   // no click when a stream stops
    ep.Last = out[2 * SPK_FRAMES - 1];
    if (!g.EarOn) return;
    queue = ep.Sent - ep.Done; ep.Stat.Steps++;
    if (queue < ep.Stat.MinQueue) ep.Stat.MinQueue = queue;
    if (queue > ep.Stat.MaxQueue) ep.Stat.MaxQueue = queue;
    if (!queue) { ep.Stat.Empty++; for (i = 1; i < TARGET; i++) if (!EarWrite(NULL)) return; ep.Level = TARGET * 256; }
    if (queue >= MAX_QUEUE) { ep.Stat.Skipped++; return; }
    EarWrite(out);
    ep.Level += ((LONG)(ep.Sent - ep.Done) * 256 - ep.Level) / 16;
}
