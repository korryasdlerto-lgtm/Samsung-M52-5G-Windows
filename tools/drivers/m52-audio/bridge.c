// SPDX-License-Identifier: BSD-2-Clause
// Headset bridge of a modem call (1.4.0): included by speaker.c after voice.c.
// The voice of a call lives in the ADSP and reaches only the ports of the codec. For a Bluetooth or USB headset the window m52phone
// carries the sound between Windows devices, and the driver lends it two of its own:
//   "Microphone (M52 Speaker)" then records the other side of the call (downlink) instead of the microphones:
//     CVS VSS_IRECORD_CMD_START, Rx tap at the end of the stream -> AFE pseudo port VOICE_RECORD_RX 0x8003 -> ADM copp (recording matrix)
//     -> ASM session 2 (the microphone session, its ADM copp on TX_CODEC_DMA_TX_3 is closed meanwhile).
//   "Earpiece (M52 Speaker)" then plays into the call (uplink) instead of the earpiece (mode 2 only):
//     ASM session 3 (the earpiece session) -> ADM copp (playback matrix) on AFE pseudo port VOICE_PLAYBACK_TX 0x8005
//     -> CVS VSS_IPLAYBACK_CMD_START: mixed into the voice sent to the other side.
//   The earpiece is silent meanwhile (RX0 volume -84 dB); in mode 2 the phone microphones too (TX_DEC0 -84 dB), the headset microphone speaks.
// Values: Linux m52xq port (README-PORTIROVANIE-M52-MAINLINE.md, USB headset in a call, 2026-10-04, both directions heard) and
// q6voice.h / apr_audio-v2.h (LineageOS kernel for sm7325, GPL-2.0; only these numbers are taken from there).
// Switched by Parameters\VoiceBridge: 0 off, 1 listen (downlink only: A2DP headphones, the phone microphone speaks), 2 both directions.
// Every step goes to Result\BridgeStage; a refused step takes back what was done, the call goes on with earpiece and microphones.

#define CVS_RECORD_START   0x000112BE           // VSS_IRECORD_CMD_START
#define CVS_RECORD_STOP    0x00011237
#define CVS_PLAYBACK_START 0x000112BD           // VSS_IPLAYBACK_CMD_START
#define CVS_PLAYBACK_STOP  0x00011239
#define TAP_NONE           0x00010F78           // VSS_IRECORD_TAP_POINT_NONE
#define TAP_STREAM_END     0x00010F79
#define RECORD_STEREO      0x00010F7A           // VSS_IRECORD_MODE_TX_RX_STEREO
#define VOICE_PORT_DEFAULT 0xFFFF               // VSS_IRECORD_PORT_ID_DEFAULT: the record pseudo ports below (works for the record)
#define PORT_VOICE_REC_RX  0x8003               // AFE_PORT_ID_VOICE_RECORD_RX: the other side, as heard
#define PORT_VOICE_PLAY_TX 0x8005               // AFE_PORT_ID_VOICE_PLAYBACK_TX: sound mixed into our side
#define AFE_PSEUDO_CONFIG  0x00010219           // AFE_PARAM_ID_PSEUDO_PORT_CONFIG
#define BRIDGE_SILENT      0xAC                 // -84 dB, for the earpiece (RX0) and the microphones (TX_DEC0)

static struct {
    ULONG Mode;                                 // 1 or 2 while on
    BOOLEAN DlPort, DlCopp, MicCoppClosed, Record, UlPort, UlCopp, EarCoppClosed, Playback, EarSilent, MicSilent;
    USHORT DlCoppId, UlCoppId; ULONG EarVolOld;
} br;

static void BridgeStage(ULONG s) { PutU(L"BridgeStage", s); }
static BOOLEAN BridgeEarSilent(void) { return br.EarSilent; }
static BOOLEAN BridgeMicSilent(void) { return br.MicSilent; }

static BOOLEAN PseudoConfig(USHORT port)        // mono, 16 bit, 48 kHz, timer mode; padded to 36 like the other ports
{
    struct { USHORT Port, Size; ULONG Lsw, Msw, Map, Module, Param; USHORT ParamSize, Rsv; ULONG Minor; USHORT Bits, Channels, Format, Timing; ULONG Rate; ULONG Pad[5]; } p =
        { port, 12 + 36, 0, 0, 0, 0x1020C, AFE_PSEUDO_CONFIG, 36, 0, 1, 16, 1, 0, 1, SPK_RATE, { 0 } };
    _Static_assert(sizeof p == 16 + 12 + 36, "size");
    return Cmd(APR_SVC_AFE, AFE_PORT_PARAM, &p, sizeof p, 0);
}
static BOOLEAN PseudoPort(USHORT port, ULONG opcode) { ULONG p = port; return Cmd(APR_SVC_AFE, opcode, &p, sizeof p, 0); }
static BOOLEAN PseudoCopp(USHORT port, USHORT path, USHORT *copp)      // ADM copp on a pseudo port: mono, no processing
{
    struct { USHORT Flags, Path, Port, Port2; ULONG Topology; USHORT Channels, Bits; ULONG Rate; UCHAR Map[8]; } p = { 0, path, port, 0, 0x10312, 1, 16, SPK_RATE, { 1 } };
    _Static_assert(sizeof p == 28, "size");
    if (!CmdPort(APR_SVC_ADM, port, port, ADM_OPEN, &p, sizeof p, ADM_OPEN_RSP) || g.Answer[0] || (USHORT)g.Answer[1] == 0xFF) return FALSE;
    *copp = (USHORT)g.Answer[1];
    return TRUE;
}
static BOOLEAN MapSession(ULONG matrix, USHORT session, USHORT copp)
{
    struct { ULONG Matrix, Sessions; USHORT Session, Copps, Copp, Rsv; } p = { matrix, 1, session, 1, copp, 0 };
    _Static_assert(sizeof p == 16, "size");
    return Cmd(APR_SVC_ADM, ADM_MAP, &p, sizeof p, 0);
}

// Back to earpiece and microphones, in reverse; also after a refused step. The microphone and earpiece copps are opened again.
static void BridgeOff(void)
{
    BOOLEAN was = br.Mode != 0;
    if (br.Playback) VCmd(APR_SVC_CVS, vc.Cvs, CVS_PLAYBACK_STOP, NULL, 0);
    if (br.UlCopp) CmdPort(APR_SVC_ADM, PORT_VOICE_PLAY_TX, br.UlCoppId, ADM_CLOSE, NULL, 0, 0);
    if (br.UlPort) PseudoPort(PORT_VOICE_PLAY_TX, AFE_PORT_STOP);
    if (br.EarCoppClosed && g.EarOn) { if (!EarDeviceOpen() || !EarRoute()) ep.WriteError = 0x10004; }      // the earpiece part restarts if this fails
    if (br.Record) VCmd(APR_SVC_CVS, vc.Cvs, CVS_RECORD_STOP, NULL, 0);
    if (br.DlCopp) CmdPort(APR_SVC_ADM, PORT_VOICE_REC_RX, br.DlCoppId, ADM_CLOSE, NULL, 0, 0);
    if (br.DlPort) PseudoPort(PORT_VOICE_REC_RX, AFE_PORT_STOP);
    if (br.MicCoppClosed && g.MicOn) { if (!MicDeviceOpen() || !MicRoute()) m.ReadError = 0x10004; }
    if (br.EarSilent && g.EarOn) {              // the level of the call, also one changed meanwhile; without a voice path the value from before
        br.EarSilent = FALSE;
        if (g.VoiceOn) VoiceApplyVolume(); else MWr(B_RXM, RXM_RX0_VOL_CTL, br.EarVolOld);
    }
    if (br.MicSilent) { br.MicSilent = FALSE; VoiceApplyMute(); }      // the gain of the call, or muted if the mute button is on
    RtlZeroMemory(&br, sizeof br);
    if (was) BridgeStage(0);
}

// mode 1: the other side into the Windows microphone device; mode 2: also the Windows earpiece device into the call. 0 = on, else the step that failed.
static ULONG BridgeOn(ULONG mode)
{
    RtlZeroMemory(&br, sizeof br);
    br.Mode = mode;
    BridgeStage(1); if (!PseudoConfig(PORT_VOICE_REC_RX)) return 1;
    BridgeStage(2); br.DlPort = TRUE; if (!PseudoPort(PORT_VOICE_REC_RX, AFE_PORT_START)) { br.DlPort = FALSE; return 2; }
    BridgeStage(3);                             // the microphone session leaves its codec port
    if (m.CoppOpen) { br.MicCoppClosed = TRUE; m.CoppOpen = FALSE; if (!CmdPort(APR_SVC_ADM, PORT_MIC, m.Copp, ADM_CLOSE, NULL, 0, 0)) return 3; }
    BridgeStage(4); if (!PseudoCopp(PORT_VOICE_REC_RX, 2, &br.DlCoppId)) return 4;
    br.DlCopp = TRUE;
    BridgeStage(5); if (!MapSession(1, MIC_SESSION, br.DlCoppId)) return 5;
    BridgeStage(6);
    {
#pragma pack(push, 1)
        struct { ULONG Rx, Tx; USHORT Port; ULONG Mode; } p = { TAP_STREAM_END, TAP_NONE, VOICE_PORT_DEFAULT, RECORD_STEREO };
#pragma pack(pop)
        _Static_assert(sizeof p == 14, "size");    // vss_irecord_cmd_start_t is packed: mode right after the port
        if (!VCmd(APR_SVC_CVS, vc.Cvs, CVS_RECORD_START, &p, sizeof p)) return 6;
        br.Record = TRUE;
    }
    if (mode >= 2) {
        BridgeStage(7); if (!PseudoConfig(PORT_VOICE_PLAY_TX)) return 7;
        BridgeStage(8); br.UlPort = TRUE; if (!PseudoPort(PORT_VOICE_PLAY_TX, AFE_PORT_START)) { br.UlPort = FALSE; return 8; }
        BridgeStage(9);                         // the earpiece session leaves its codec port
        if (ep.CoppOpen) { br.EarCoppClosed = TRUE; ep.CoppOpen = FALSE; if (!CmdPort(APR_SVC_ADM, PORT_EAR, ep.Copp, ADM_CLOSE, NULL, 0, 0)) return 9; }
        BridgeStage(10); if (!PseudoCopp(PORT_VOICE_PLAY_TX, 1, &br.UlCoppId)) return 10;
        br.UlCopp = TRUE;
        BridgeStage(11); if (!MapSession(0, EAR_SESSION, br.UlCoppId)) return 11;
        BridgeStage(12);
        // 1.4.1: the pseudo port by name, as the Linux bridge did (README "VSS_IPLAYBACK_CMD_START 0x112BD (порт 0x8005)"); with the
        // default port 0xFFFF (1.4.0) the other side heard nothing on 2026-12-14; probably the default playback port is not 0x8005.
        { USHORT port = PORT_VOICE_PLAY_TX; if (!VCmd(APR_SVC_CVS, vc.Cvs, CVS_PLAYBACK_START, &port, sizeof port)) return 12; }
        br.Playback = TRUE;
        if (g.MicOn) { br.MicSilent = TRUE; MSet(B_TX, TXM_VOL_CTL, 0xFF, BRIDGE_SILENT); }     // the headset microphone speaks
    }
    br.EarVolOld = MRd(B_RXM, RXM_RX0_VOL_CTL); br.EarSilent = TRUE;
    MWr(B_RXM, RXM_RX0_VOL_CTL, BRIDGE_SILENT);
    BridgeStage(100);
    return 0;
}

// Parameters\VoiceBridge (0, 1, 2; anything else is 0)
static ULONG VoiceBridgeWanted(void)
{
    UNICODE_STRING n; ULONG len; KEY_VALUE_PARTIAL_INFORMATION *v = (void *)g.Info;
    RtlInitUnicodeString(&n, L"VoiceBridge");
    if (!NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof g.Info, &len)) || v->DataLength != 4) return 0;
    return *(ULONG *)v->Data <= 2 ? *(ULONG *)v->Data : 0;
}
