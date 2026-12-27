// SPDX-License-Identifier: BSD-2-Clause
// Voice of a modem call (1.3.0): included by speaker.c after ear.c. The voice of a CS call never passes Windows: the modem hands it to the
// voice services of the ADSP (MVM, CVS, CVP), the vocproc takes the microphone from port TX_CODEC_DMA_TX_3 and plays the other side on
// RX_CODEC_DMA_RX_0. Both ports and the codec path are those of the microphones and the earpiece, so the call needs both parts on.
// Commands and values are those of the working Linux port (q6voice, boot v144: both directions heard):
//   MVM passive session "11C05000" (VoiceMMode1, the session the modem uses; "default modem voice" stays silent), dual control,
//   CVS passive session of the same name, CVP full control session V3 (Tx topology NONE, Rx DEFAULT, no calibration),
//   channel info and media format of both ports (Rx 2 channels, Tx 1 channel: with 2 the other side heard nothing), topology commit,
//   channel mixer and MFC for the 2 Rx channels, enable, attach, Tx stream unmute, start voice, vocproc unmute.
// Formats: techpack/audio/include/dsp/q6voice.h (LineageOS kernel for sm7325, GPL-2.0). Only these numbers are taken from there.
// Switched by the value VoiceCall (DWORD, 1 = in a call) under the Parameters key of the driver; m52qmi sets it.
// 1.5.0: second microphone and noise suppression, see ns.c.
// 1.4.2 (dual SIM): VoiceCall 2 = a call of the second SIM (subscription 1): the passive MVM/CVS sessions are "11DC5000"
//   (VoiceMMode2), as the Linux port boot v231 (22.10: with "11C05000" a SIM2 call had no sound). A change 1 <-> 2 makes the sessions again.
// 1.3.3: loud speaker and volume in a call (Linux m52xq-voicecall + boot v145, "громкая связь в норме" 30.10):
//   VoiceSpeaker 1: the vocproc plays on QUINARY_MI2S_RX 0x1016 (TFA9878), device format 1 channel 24 bit, no channel mixer (only for Rx > 1 channel);
//   the session is made again on a switch, 1 s later. VoiceVolumeEar / VoiceVolumeSpeaker 0..10: earpiece "RX_RX0 Digital Volume" in 3 dB steps
//   (8 = 0 dB, 10 = +6 dB like Linux RX_MAX 90), loud speaker TFA9878 AMPGAIN (linear field, 10 = 195 = the default, 3 dB per level below).
//   Both go back to their values when the voice path goes off.

#define MVM_CREATE_PASSIVE 0x000110FF
#define MVM_DUAL_CONTROL   0x00011327
#define MVM_ATTACH         0x0001123E
#define MVM_DETACH         0x0001123F
#define MVM_START          0x00011190
#define MVM_STOP           0x00011192
#define MVM_PAUSE          0x0001137D           // 1.5.0
#define CVS_CREATE_PASSIVE 0x00011140
#define CVP_CREATE_V3      0x00013169
#define CVP_CREATE_V2      0x000112BF
#define CVP_SET_DEVICE_V3  0x0001316A           // 1.5.0: vss_ivocproc_cmd_set_device_v2_t
#define CVP_ENABLE         0x000100C6
#define CVP_DISABLE        0x000110E1
#define CVP_COMMIT         0x00013198
#define SET_PARAM_V2       0x0001133D
#define MUTE_V2            0x0001138B
#define DESTROY_SESSION    0x0001003C
#define CVD_GENERIC        0x0001316E
#define RX_CHANNEL_INFO    0x0001328F
#define TX_CHANNEL_INFO    0x0001328E
#define EC_CHANNEL_INFO    0x00013290
#define RX_MEDIA_INFO      0x00013254
#define TX_MEDIA_INFO      0x00013253
#define MFC_MODULE         0x00010912
#define MFC_MIXER          0x00010342
#define MFC_OUTPUT         0x00010913
#define TOPOLOGY_NONE      0x00010F70
#define TOPOLOGY_RX        0x00010F77
#define NETWORK_NONE       0x0001135E
#define EC_INT_MIXING      0x00010F7C
#define NO_PORT            0xFFFF
#define VOICE_SESSION      "11C05000"
#define VOICE_SESSION2     "11DC5000"       // 1.4.2: VoiceMMode2, the second SIM
#define VOICE_TX_CHANNELS  1
#define VOICE_DEC_GAIN     22                   // "TX_DEC0 Volume" 106 = +22 dB in a call (Linux m52xq-voice-mixers.sh), 94 otherwise
#define VOICE_MUTE_GAIN    0xAC                 // "TX_DEC0 Volume" 0 = -84 dB: the other side hears nothing (Linux m52xq-voicecall, 1.3.2)
#define VOICE_POLL         (3 * SECOND / 10)    // the value VoiceCall is read every 300 ms
#define VOICE_ROUTE_PAUSE  SECOND               // earpiece <-> loud speaker: 1 s between the sessions
#define VOICE_LEVELS       10
#define VOICE_EAR_LEVEL    8                    // 0 dB, as before 1.3.3
#define VOICE_SPK_LEVEL    10                   // AMPGAIN 195, as for Windows sound
#define VOICE_EAR_RX_CHANNELS 2
#define VOICE_SPK_RX_CHANNELS 1                  // QUINARY_MI2S_RX: mono S24_LE (boot v145 q6cvp_set_media)
#define VOICE_SPK_RX_BITS  24
static const UCHAR SpkLevelGain[VOICE_LEVELS + 1] = { 6, 9, 12, 17, 25, 35, 49, 69, 98, 138, 195 };   // 195 * 10^(-3 dB * (10 - level) / 20)

#pragma pack(push, 1)
typedef struct { USHORT Dir, TxPort; ULONG TxTopology; USHORT RxPort; ULONG RxTopology, Profile, Mode; USHORT EcPort; char Name[20]; } CVP_CREATE;
typedef struct { ULONG Index; USHORT Out, In, OutMap[2], InMap[1], Coeff[2][1], Rsv; } MFC_MIX;     // vss_param_channel_mixer_info_t
typedef struct { ULONG Rate; USHORT Bits, Channels, Map[32]; } MFC_FORMAT;                          // vss_param_mfc_config_info_t
typedef struct { USHORT TxPort; ULONG TxTopology; USHORT RxPort; ULONG RxTopology, Mode; USHORT EcPort; } CVP_DEVICE;
#pragma pack(pop)
C_ASSERT(sizeof(CVP_DEVICE) == 18 && sizeof(CVP_CREATE) == 44 && sizeof(MFC_MIX) == 20 && sizeof(MFC_FORMAT) == 72);

static struct {
    USHORT Mvm, Cvs, Cvp;                       // session handles: the port the ADSP answered from
    BOOLEAN Enabled, Attached, Started, Gain, V2, Ns;       // 1.5.0: Ns = two microphones with noise suppression
    BOOLEAN Speaker, EarVolSaved, AmpSet;       // 1.3.3: route of this session; earpiece volume register saved; amplifier gain changed
    ULONG EarVolOld;
    ULONG Step;
} vc;

static void VoiceStage(ULONG s) { PutU(L"VoiceStage", s); }
static void BridgeOff(void);                    // 1.4.0: bridge.c, goes off before the voice path
static BOOLEAN BridgeEarSilent(void), BridgeMicSilent(void);

// One command to a voice session; dst 0 creates a session and its handle comes back as the source port of the answer.
static BOOLEAN VCmd(UCHAR svc, USHORT dst, ULONG opcode, const void *data, ULONG size) { return CmdPort(svc, 0, dst, opcode, data, size, 0); }
static USHORT VCreate(UCHAR svc, ULONG opcode, const void *data, ULONG size) { return VCmd(svc, 0, opcode, data, size) ? g.AnswerPort : 0; }

// VSS_ICOMMON_CMD_SET_PARAM_V2 in band: mem handle 0, address 0 (8 bytes), size, then module, parameter, size (16 bit), reserved, data
static BOOLEAN VParam(ULONG module, ULONG param, const void *data, ULONG size)
{
    UCHAR b[16 + 12 + 72]; ULONG z = 12 + size;
    if (size > 72) return FALSE;
    RtlZeroMemory(b, sizeof b);
    RtlCopyMemory(b + 12, &z, 4);
    RtlCopyMemory(b + 16, &module, 4); RtlCopyMemory(b + 20, &param, 4); *(USHORT *)(b + 24) = (USHORT)size;
    RtlCopyMemory(b + 28, data, size);
    return VCmd(APR_SVC_CVP, vc.Cvp, SET_PARAM_V2, b, 16 + z);
}
static BOOLEAN VChannels(ULONG param, ULONG channels, ULONG bits)  // vss_param_vocproc_dev_channel_info_t: channels, bits, map[32]
{
    UCHAR b[40];
    RtlZeroMemory(b, sizeof b);
    RtlCopyMemory(b, &channels, 4); RtlCopyMemory(b + 4, &bits, 4); b[8] = 1; if (channels > 1) b[9] = 2;   // PCM_CHANNEL_L, _R
    return VParam(CVD_GENERIC, param, b, sizeof b);
}
static BOOLEAN VMedia(ULONG param, ULONG port, USHORT channels, USHORT bits)  // vss_param_endpoint_media_format_info: port, channels, bits, rate, map[32]
{
    UCHAR b[44]; ULONG rate = 48000;
    RtlZeroMemory(b, sizeof b);
    RtlCopyMemory(b, &port, 4); *(USHORT *)(b + 4) = channels; *(USHORT *)(b + 6) = bits; RtlCopyMemory(b + 8, &rate, 4);
    b[12] = 1; if (channels > 1) b[13] = 2;
    return VParam(CVD_GENERIC, param, b, sizeof b);
}
static BOOLEAN VMute(UCHAR svc, USHORT h, USHORT dir)       // vss_ivolume_cmd_mute_v2_t: direction (0 Tx, 1 Rx), mute 0, ramp 20 ms
{
    USHORT p[3] = { dir, 0, 20 };
    return VCmd(svc, h, MUTE_V2, p, sizeof p);
}

// 1.3.3: the route wanted now: the loud speaker unless its part cannot start
static BOOLEAN VoiceRoute(void) { return g.VoiceSpeaker && !g.Broken && !g.Blocked && g.Fails < MAX_FAILS; }
// Volume of the running voice path: earpiece register or amplifier gain, by the route of the session
static void VoiceApplyVolume(void)
{
    if (!g.VoiceOn) return;
    if (vc.Speaker) {
        if (!g.On || !g.AmpTouched || g.Stuck) return;
        g.AmpStatus = STATUS_SUCCESS; Field(F_AMPGAIN, SpkLevelGain[g.VoiceVolSpk]); vc.AmpSet = TRUE;
        PutU(L"VoiceRxGain", SpkLevelGain[g.VoiceVolSpk]);
    } else {
        LONG db = ((LONG)g.VoiceVolEar - VOICE_EAR_LEVEL) * 3;
        if (!g.EarOn || BridgeEarSilent()) return;     // 1.4.0: a headset carries the call, the earpiece stays silent
        if (!vc.EarVolSaved) { vc.EarVolOld = MRd(B_RXM, RXM_RX0_VOL_CTL); vc.EarVolSaved = TRUE; }
        MWr(B_RXM, RXM_RX0_VOL_CTL, (ULONG)db & 0xFF);                     // signed 8 bit, 1 dB per step, 0 = 0 dB
        PutU(L"VoiceRxGain", (ULONG)db & 0xFF);
    }
}

// 1.5.0: gain of the microphones in a call; with noise suppression both decimators carry the voice
static void VoiceGain(ULONG v)
{
    MSet(B_TX, TXM_VOL_CTL, 0xFF, v);
    if (vc.Ns) Top(20, MSet(B_TX, TXM_VOL_CTL + TXM_DEC1, 0xFF, v));
}
static void VoiceVolumeBack(void)               // 1.3.3: volumes back
{
    if (vc.EarVolSaved && g.EarOn) MWr(B_RXM, RXM_RX0_VOL_CTL, vc.EarVolOld);
    if (vc.AmpSet && g.On && g.AmpTouched) { g.AmpStatus = STATUS_SUCCESS; Field(F_AMPGAIN, AMP_GAIN); }
    vc.EarVolSaved = vc.AmpSet = FALSE;
}
// The time without service while commands were sent must not look like a dead stream: the ADSP has just answered (1.5.0)
static void VoiceAlive(void) { g.LastDone = m.LastDone = ep.LastDone = KeQueryInterruptTime(); }

// Formats of both ports, topology commit, calibration, mixer of the 2 Rx channels. 0 or the step that failed (5-8).
static ULONG VoiceFormats(void)
{
    BOOLEAN spk = vc.Speaker; USHORT rxPort = spk ? PORT_SPEAKER : PORT_EAR; USHORT txCh = vc.Ns ? 2 : VOICE_TX_CHANNELS;
    ULONG rxCh = spk ? VOICE_SPK_RX_CHANNELS : VOICE_EAR_RX_CHANNELS, rxBits = spk ? VOICE_SPK_RX_BITS : 16;
    VoiceStage(5);
    if (!VChannels(RX_CHANNEL_INFO, rxCh, rxBits) || !VChannels(TX_CHANNEL_INFO, txCh, 16) || !VChannels(EC_CHANNEL_INFO, rxCh, rxBits)) return 5;
    VoiceStage(6);
    if (!vc.V2) {
        if (!VMedia(RX_MEDIA_INFO, rxPort, (USHORT)rxCh, (USHORT)rxBits) || !VMedia(TX_MEDIA_INFO, PORT_MIC, txCh, 16)) return 6;
        VoiceStage(7); if (!VCmd(APR_SVC_CVP, vc.Cvp, CVP_COMMIT, NULL, 0)) return 7;
    }
    if (vc.Ns && !NsCalibrate(vc.Cvp, spk)) return 7;
    VoiceStage(8);                              // vocproc output is mono: one input channel to both outputs (Q14 1.0), then the output format
    if (rxCh > 1) {                             // 1.3.3: only for 2 Rx channels, like Linux
        MFC_MIX mx = { 0, 2, 1, { 1, 2 }, { 1 }, { { 0x4000 }, { 0x4000 } }, 0 };
        MFC_FORMAT mf = { 48000, 16, 2, { 1, 2 } };
        if (!VParam(MFC_MODULE, MFC_MIXER, &mx, sizeof mx)) PutU(L"VoiceMixerError", g.Answer[1]);     // only a warning in Linux too
        if (!VParam(MFC_MODULE, MFC_OUTPUT, &mf, sizeof mf)) PutU(L"VoiceMfcError", g.Answer[1]);
    }
    return 0;
}
// After START on either way: device unmuted, microphone gain, volume
static void VoiceOpen(void)
{
    VoiceStage(13); if (!VMute(APR_SVC_CVP, vc.Cvp, 0) || !VMute(APR_SVC_CVP, vc.Cvp, 1)) PutU(L"VoiceDeviceMuteError", g.Answer[1]);
    if (g.MicOn) { vc.Gain = TRUE; VoiceGain(g.VoiceMute ? VOICE_MUTE_GAIN : VOICE_DEC_GAIN); }
    g.VoiceOn = TRUE;
    VoiceApplyVolume();
    PutU(L"VoiceNsActive", vc.Ns);
    if (ns.Guarded && !g.NsKept) ns.ClearAt = KeQueryInterruptTime() + NS_PROVEN;
    VoiceAlive();
    VoiceStage(100);
}

// Starts the voice path once microphones and earpiece run. 0 = voice runs, otherwise the step that failed.
static ULONG VoiceTurnOn(void)
{
    char name[20] = VOICE_SESSION; UCHAR one = 1; ULONG r;
    BOOLEAN spk = VoiceRoute(); USHORT rxPort = spk ? PORT_SPEAKER : PORT_EAR;
    if (g.VoiceSim == 2) { char s2[20] = VOICE_SESSION2; RtlCopyMemory(name, s2, sizeof name); }     // 1.4.2
    PutU(L"VoiceSession", g.VoiceSim == 2 ? 2 : 1);
    RtlZeroMemory(&vc, sizeof vc);
    vc.Speaker = spk; PutU(L"VoiceRoute", spk);
    if (NsReady(spk)) { SetNsGuard(1); vc.Ns = NsRegister(); if (!vc.Ns && !g.NsKept) SetNsGuard(0); }      // 1.5.0
    VoiceStage(1); vc.Mvm = VCreate(APR_SVC_MVM, MVM_CREATE_PASSIVE, name, sizeof name); if (!vc.Mvm) return 1;
    VoiceStage(2); if (!VCmd(APR_SVC_MVM, vc.Mvm, MVM_DUAL_CONTROL, &one, 1)) return 2;
    VoiceStage(3); vc.Cvs = VCreate(APR_SVC_CVS, CVS_CREATE_PASSIVE, name, sizeof name); if (!vc.Cvs) return 3;
    VoiceStage(4);
    {
        CVP_CREATE p = { 2, PORT_MIC, vc.Ns ? TOPOLOGY_NS_TX : TOPOLOGY_NONE, rxPort, vc.Ns ? TOPOLOGY_NS_RX : TOPOLOGY_RX, NETWORK_NONE, EC_INT_MIXING, NO_PORT, { 0 } };
        vc.Cvp = VCreate(APR_SVC_CVP, CVP_CREATE_V3, &p, sizeof p);
        if (!vc.Cvp && !vc.Ns && Refused(CVP_CREATE_V3)) { vc.V2 = TRUE; vc.Cvp = VCreate(APR_SVC_CVP, CVP_CREATE_V2, &p, sizeof p); }  // CVD before 2.2
        if (!vc.Cvp) return 4;
    }
    if (vc.Ns) { NsMics(spk); NsEar(!spk); }
    r = VoiceFormats(); if (r) return r;
    VoiceStage(9); if (!VCmd(APR_SVC_CVP, vc.Cvp, CVP_ENABLE, NULL, 0)) return 9;
    vc.Enabled = TRUE;
    VoiceStage(10); if (!VCmd(APR_SVC_MVM, vc.Mvm, MVM_ATTACH, &vc.Cvp, sizeof vc.Cvp)) return 10;
    vc.Attached = TRUE;
    VoiceStage(11); if (!VMute(APR_SVC_CVS, vc.Cvs, 0)) PutU(L"VoiceStreamMuteError", g.Answer[1]);
    VoiceStage(12); if (!VCmd(APR_SVC_MVM, vc.Mvm, MVM_START, NULL, 0)) return 12;
    vc.Started = TRUE;
    VoiceOpen();
    return 0;
}

// 1.5.0: route or processing changed within the running session, as voc_disable_device / voc_enable_device of the Samsung kernel (q6voice.c).
// Only if one of both sides uses the noise suppression; plain routes make a new session as before.
static BOOLEAN VoiceSwitchWanted(void)
{
    BOOLEAN spk = VoiceRoute(), n = NsReady(spk);
    return !vc.V2 && (n || vc.Ns) && (n != vc.Ns || spk != vc.Speaker);
}
static ULONG VoiceSwitch(void)                  // 0 or the step that failed (20-23 and those of VoiceFormats); then the caller ends the session
{
    BOOLEAN spk = VoiceRoute(), n = NsReady(spk); ULONG r;
    BridgeOff();
    if (n) { SetNsGuard(1); if (!NsRegister()) { if (!g.NsKept) SetNsGuard(0); n = FALSE; if (!vc.Ns && spk == vc.Speaker) { VoiceAlive(); return 0; } } }
    VoiceStage(20); if (!VCmd(APR_SVC_MVM, vc.Mvm, MVM_PAUSE, NULL, 0)) return 20;
    if (vc.Gain && g.MicOn) VoiceGain(DEC_GAIN);
    VoiceVolumeBack();
    vc.Speaker = spk; vc.Ns = n; PutU(L"VoiceRoute", spk);
    NsMics(n && spk); NsEar(n && !spk);
    VoiceStage(21);
    {
        CVP_DEVICE p = { PORT_MIC, n ? TOPOLOGY_NS_TX : TOPOLOGY_NONE, spk ? PORT_SPEAKER : PORT_EAR, n ? TOPOLOGY_NS_RX : TOPOLOGY_RX, EC_INT_MIXING, NO_PORT };
        if (!VCmd(APR_SVC_CVP, vc.Cvp, CVP_SET_DEVICE_V3, &p, sizeof p)) return 21;
    }
    r = VoiceFormats(); if (r) return r;
    VoiceStage(22); if (!VCmd(APR_SVC_MVM, vc.Mvm, MVM_START, NULL, 0)) return 22;
    VoiceOpen();
    return 0;
}

// In reverse, also after a failed start: stop, detach, disable, then the three sessions. Microphones and earpiece stay as they are.
static void VoiceTurnOff(void)
{
    BOOLEAN answered = TRUE;
    BridgeOff();
    g.VoiceOn = FALSE;
    if (vc.Gain && g.MicOn) VoiceGain(DEC_GAIN);
    VoiceVolumeBack();
    if (vc.Started) VCmd(APR_SVC_MVM, vc.Mvm, MVM_STOP, NULL, 0);
    if (vc.Attached) VCmd(APR_SVC_MVM, vc.Mvm, MVM_DETACH, &vc.Cvp, sizeof vc.Cvp);
    if (vc.Enabled) VCmd(APR_SVC_CVP, vc.Cvp, CVP_DISABLE, NULL, 0);
    if (vc.Cvp) VCmd(APR_SVC_CVP, vc.Cvp, DESTROY_SESSION, NULL, 0);
    if (vc.Cvs) VCmd(APR_SVC_CVS, vc.Cvs, DESTROY_SESSION, NULL, 0);
    if (vc.Mvm) { VCmd(APR_SVC_MVM, vc.Mvm, DESTROY_SESSION, NULL, 0); answered = g.AnswerOpcode != 0; }
    NsMics(FALSE); NsEar(FALSE);                // 1.5.0
    if (vc.Ns) PutU(L"VoiceNsActive", 0);
    if (ns.Guarded) {                           // the voice services still answer: nothing fell. Otherwise it stays off, also after a restart.
        if (answered && !g.RemoteGone && !g.NsKept) SetNsGuard(0); else { ns.Blocked = TRUE; PutU(L"NsBlocked", 2); }
    }
    if (answered) VoiceAlive();
    RtlZeroMemory(&vc, sizeof vc);
}

// The value VoiceCall, read by the thread (no other thread touches the key)
static BOOLEAN ParamIsOne(PCWSTR name)
{
    UNICODE_STRING n; ULONG len; KEY_VALUE_PARTIAL_INFORMATION *v = (void *)g.Info;
    RtlInitUnicodeString(&n, name);
    return NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof g.Info, &len)) && v->DataLength == 4 && *(ULONG *)v->Data == 1;
}
// 1.4.2: the value of a DWORD parameter, 0 if missing
static ULONG ParamValue(PCWSTR name)
{
    UNICODE_STRING n; ULONG len; KEY_VALUE_PARTIAL_INFORMATION *v = (void *)g.Info;
    RtlInitUnicodeString(&n, name);
    return NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof g.Info, &len)) && v->DataLength == 4 ? *(ULONG *)v->Data : 0;
}
static BOOLEAN VoiceWanted(ULONG *sim) { ULONG c = ParamValue(L"VoiceCall"); *sim = c == 2 ? 2 : 1; return c == 1 || c == 2; }   // 1.4.2: 2 = second SIM
static BOOLEAN VoiceMuteWanted(void) { return ParamIsOne(L"VoiceMute"); }     // 1.3.2: the "mute" button of the window m52phone
static void VoiceApplyMute(void) { if (g.VoiceOn && vc.Gain && g.MicOn && !BridgeMicSilent()) VoiceGain(g.VoiceMute ? VOICE_MUTE_GAIN : VOICE_DEC_GAIN); }
static BOOLEAN VoiceMayTry(ULONGLONG now) { return !g.Broken && !g.RemoteGone && g.VoiceFails < MAX_FAILS && now >= g.VoiceRetryAt; }

// 1.3.3: VoiceSpeaker, VoiceVolumeEar, VoiceVolumeSpeaker (a missing value: earpiece, levels 8 and 10)
static ULONG ParamLevel(PCWSTR name, ULONG def)
{
    UNICODE_STRING n; ULONG len; KEY_VALUE_PARTIAL_INFORMATION *v = (void *)g.Info;
    RtlInitUnicodeString(&n, name);
    if (!NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof g.Info, &len)) || v->DataLength != 4) return def;
    return *(ULONG *)v->Data > VOICE_LEVELS ? VOICE_LEVELS : *(ULONG *)v->Data;
}
static void VoicePollRoute(void)
{
    BOOLEAN spk = ParamIsOne(L"VoiceSpeaker"); ULONG ear = ParamLevel(L"VoiceVolumeEar", VOICE_EAR_LEVEL), loud = ParamLevel(L"VoiceVolumeSpeaker", VOICE_SPK_LEVEL);
    if (spk != g.VoiceSpeaker) { g.VoiceSpeaker = spk; PutU(L"VoiceSpeakerSeen", spk); }
    if (ear != g.VoiceVolEar || loud != g.VoiceVolSpk) { g.VoiceVolEar = ear; g.VoiceVolSpk = loud; PutU(L"VoiceVolumeSeen", ear << 8 | loud); VoiceApplyVolume(); }
}
