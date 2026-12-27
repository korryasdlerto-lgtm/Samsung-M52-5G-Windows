// SPDX-License-Identifier: BSD-2-Clause
// Second microphone and noise suppression of a modem call (1.5.0): included by speaker.c before voice.c.
// The ADSP firmware of the phone holds the two microphone voice processing of Samsung, but knows its topologies (lists of modules) only after
// they have been registered. Steps of the working Linux port (README-PORTIROVANIE-M52-MAINLINE.md, boot v201-v256, "все ок"):
//   1. once per start of the ADSP: AVCS map of a shared buffer, AVCS_CMD_REGISTER_TOPOLOGIES, unmap (as techpack/audio/dsp/q6core.c).
//      The address carries the stream ID (ADSP_SID) in its upper half; without it the ADSP reads physical memory and the phone hangs.
//   2. vocproc with Tx topology 0x1000110A (2 channels: main and second microphone) and Rx topology 0x10001000.
//   3. calibration of the device after the topology commit, one VSS_ICOMMON_CMD_SET_PARAM_V3 per record; two records are always refused.
//   4. loud speaker: the top microphone is the main one (decimator 0), as the Samsung mixer_paths.xml has it.
//   5. earpiece <-> loud speaker without a new session (PAUSE_VOICE, SET_DEVICE_V3, START): new sessions with calibration made the ADSP
//      fall at the third switch in one call; changed in place it did not (Linux 2026-11-08, 6 switches).
// The topologies and the calibration belong to Samsung and are NOT part of this driver. They are read from its Parameters key:
//   VoiceNs (DWORD) 1 = on; VoiceNsTopology, VoiceNsEar, VoiceNsSpeaker (REG_BINARY). Anything missing or odd: calls work as in 1.4.2.
// NsGuard (DWORD) is 1 on disk while such a voice path starts. Still 1 at the next start of Windows: the phone fell, then it stays off.

#define AVCS_REGISTER      0x00012923
#define AVCS_MEM_MAP       0x00012924
#define AVCS_MEM_MAP_RSP   0x00012925
#define AVCS_MEM_UNMAP     0x00012926
#define SET_PARAM_V3       0x00013245
#define TOPOLOGY_NS_TX     0x1000110A
#define TOPOLOGY_NS_RX     0x10001000
#define NS_BAD_MODULE      0x10001001           // its parameters made the ADSP fall in Linux (2026-11-05)
#define NS_RECORD          1536                 // largest parameter taken; the largest of the M52 has 1484 bytes
#define NS_REJECTS         10                   // more refused parameters than this: something is wrong, not used
#define NS_PROVEN          (5 * SECOND)         // the guard goes off after this time of a running voice path
C_ASSERT(16 + 16 + NS_RECORD <= sizeof g.Big.P);

static struct {
    BOOLEAN Wanted, Valid, Failed, Refused, Registered, Guarded, Blocked, Swapped, EarSet;
    ULONG TopoSize, CalSize[2], Sent, Rejected; ULONGLONG ClearAt;
    ULONG Topo[NS_SIZE / 4], Cal[2][NS_SIZE / 4];           // [0] earpiece, [1] loud speaker
    __declspec(align(8)) UCHAR Buf[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + NS_SIZE];
} ns;

static void SetNsGuard(ULONG v)
{
    UNICODE_STRING n;
    RtlInitUnicodeString(&n, L"NsGuard");
    ZwSetValueKey(g.Param, &n, 0, REG_DWORD, &v, sizeof v);
    ZwFlushKey(g.Param);
    ns.Guarded = v != 0; ns.ClearAt = 0;
}
static ULONG NsRead(PCWSTR name, ULONG *to)     // size of the value in bytes, 0 if missing or not usable
{
    UNICODE_STRING n; ULONG len; KEY_VALUE_PARTIAL_INFORMATION *v = (void *)ns.Buf;
    RtlInitUnicodeString(&n, name);
    if (!NT_SUCCESS(ZwQueryValueKey(g.Param, &n, KeyValuePartialInformation, v, sizeof ns.Buf, &len))) return 0;
    if (v->DataLength < 16 || v->DataLength > NS_SIZE || v->DataLength % 4) return 0;
    RtlCopyMemory(to, v->Data, v->DataLength);
    return v->DataLength;
}
// Records: module, instance (low half of the word), parameter, size, data, padded to 4 bytes. They must fill the value exactly.
static BOOLEAN NsCalValid(const ULONG *c, ULONG size)
{
    ULONG at = 0;
    if (!size) return FALSE;
    while (at < size) {
        ULONG z;
        if (size - at < 16) return FALSE;
        z = c[at / 4 + 3];
        if (!z || z > NS_RECORD || c[at / 4] == NS_BAD_MODULE || c[at / 4 + 1] >> 16) return FALSE;
        z = (z + 3) & ~3u;
        if (z > size - at - 16) return FALSE;
        at += 16 + z;
    }
    return TRUE;
}
static void NsLoad(void)                        // when VoiceNs becomes 1
{
    ULONG r = 0;
    ns.Failed = FALSE;
    ns.TopoSize = NsRead(L"VoiceNsTopology", ns.Topo);
    ns.CalSize[0] = NsRead(L"VoiceNsEar", ns.Cal[0]); ns.CalSize[1] = NsRead(L"VoiceNsSpeaker", ns.Cal[1]);
    if (!ns.TopoSize || !ns.Topo[0] || ns.Topo[0] > 256 || ns.Topo[1] != 2) r |= 1;        // count, then version 2: the format with instance IDs
    if (!NsCalValid(ns.Cal[0], ns.CalSize[0])) r |= 2;
    if (!NsCalValid(ns.Cal[1], ns.CalSize[1])) r |= 4;
    ns.Valid = !r;
    PutU(L"NsData", r);                         // 0 = all three usable
}

// Topologies into the ADSP. If it did not answer clearly, the buffer may still be in use: then the memory stays (NsKept, see BaseOff).
static BOOLEAN NsRegister(void)
{
    struct { USHORT Pool, Regions; ULONG Flags, Lsw, Msw, Size; } p = { 3, 1, 0, g.Address + NS_AT, ADSP_SID, NS_SIZE };
    ULONG r[4], handle; BOOLEAN ok;
    _Static_assert(sizeof p == 20 && ADSP_SID == 1, "size");
    if (ns.Registered) return TRUE;
    if (ns.Refused || !CheckStream(L"SmmuNs")) { ns.Refused = TRUE; return FALSE; }
    ns.Refused = TRUE;                          // one try per start of Windows
    RtlCopyMemory((UCHAR *)g.Sound + NS_AT, ns.Topo, ns.TopoSize);
    __dsb(_ARM64_BARRIER_SY);
    g.NsKept = TRUE;
    if (!Cmd(APR_SVC_CORE, AVCS_MEM_MAP, &p, sizeof p, AVCS_MEM_MAP_RSP) || !g.Answer[0]) {
        if (Refused(AVCS_MEM_MAP)) g.NsKept = FALSE;
        PutU(L"NsRegister", 1); return FALSE;
    }
    handle = g.Answer[0];
    r[0] = p.Lsw; r[1] = ADSP_SID; r[2] = handle; r[3] = ns.TopoSize;
    ok = Cmd(APR_SVC_CORE, AVCS_REGISTER, r, sizeof r, 0);
    if (!ok) { PutU(L"NsRegisterError", g.Answer[1]); if (!Refused(AVCS_REGISTER)) { PutU(L"NsRegister", 2); return FALSE; } }
    if (Cmd(APR_SVC_CORE, AVCS_MEM_UNMAP, &handle, sizeof handle, 0)) g.NsKept = FALSE;
    ns.Registered = ok; ns.Refused = !ok;
    PutU(L"NsRegister", ok ? 100 : 3);
    return ok;
}

// Every record of the device to the vocproc. FALSE: no answer, or far more refused than normal.
static BOOLEAN NsCalibrate(USHORT cvp, BOOLEAN spk)
{
    ULONG *b = (ULONG *)ns.Buf, at, z; const ULONG *c = ns.Cal[spk]; ULONGLONG t = KeQueryInterruptTime();
    ns.Sent = ns.Rejected = 0;
    for (at = 0; at < ns.CalSize[spk]; at += z) {
        z = 16 + ((c[at / 4 + 3] + 3) & ~3u);
        b[0] = b[1] = b[2] = 0; b[3] = z;       // in band: no memory handle, no address
        RtlCopyMemory(b + 4, c + at / 4, z);
        if (CmdPort(APR_SVC_CVP, 0, cvp, SET_PARAM_V3, b, 16 + z, 0)) ns.Sent++;
        else if (Refused(SET_PARAM_V3)) ns.Rejected++;
        else { PutU(L"NsCalibrationStop", at); return FALSE; }
    }
    PutU(L"NsParams", ns.Sent); PutU(L"NsParamsRefused", ns.Rejected); PutU(L"NsCalibrationMs", (ULONG)((KeQueryInterruptTime() - t) / 10000));
    return ns.Rejected <= NS_REJECTS;
}

// Order of the microphones: normal = bottom, top; swapped = top, bottom (loud speaker). SWR_MIC4 (top) counts as a digital microphone.
static void NsMics(BOOLEAN swap)
{
    if (!g.MicOn) { ns.Swapped = FALSE; return; }           // the next start of the microphones sets the normal order
    if (ns.Swapped == swap) return;
    Top(16, MSet(B_TX, TXM_PATH_CFG0, 0x80, swap ? 0x80 : 0));
    Top(17, MSet(B_TX, TXM_ADC_MUX0_CFG0, 0x0F, swap ? 5 : 1));
    Top(18, MSet(B_TX, TXM_PATH_CFG0 + TXM_DEC1, 0x80, swap ? 0 : 0x80));
    Top(19, MSet(B_TX, TXM_ADC_MUX1_CFG0, 0x0F, swap ? 1 : 5));
    ns.Swapped = swap;
}
// The calibration expects "EAR_PA Volume" 0 (+6 dB) like the Linux call route. VoiceNsEarPa: another value, 0 (loud) to 16 (quiet).
static void NsEar(BOOLEAN on)
{
    ULONG v = EAR_GAIN;
    if (on == ns.EarSet) return;
    if (on) { v = ParamValue(L"VoiceNsEarPa"); if (v > 16) v = 16; }
    if (g.EarOn && !CodecSet(WCD_ANA_EAR_COMP, 0x7C, (UCHAR)(v << 2))) PutU(L"NsEarError", v);
    ns.EarSet = on;
}

static BOOLEAN NsReady(BOOLEAN spk)             // wanted for this route; a headset bridge needs the plain path (the suppression removes its voice)
{
    return ns.Wanted && ns.Valid && !ns.Blocked && !ns.Failed && !ns.Refused && (spk || !g.VoiceBridge);
}
static void NsPoll(void)
{
    BOOLEAN w = ParamValue(L"VoiceNs") == 1;
    if (w != ns.Wanted) { if (w) NsLoad(); ns.Wanted = w; PutU(L"VoiceNsSeen", w); }
}
