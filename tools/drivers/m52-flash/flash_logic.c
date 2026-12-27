#include "flash_logic.h"
#include <string.h>

static uint32_t Rd32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t Rd64(const uint8_t* p) { return (uint64_t)Rd32(p) | (uint64_t)Rd32(p + 4) << 32; }

void FlashLogicInit(FLASH_LOGIC* S)
{
    memset(S, 0, sizeof(*S));
}

static void Count(FLASH_LOGIC* S, uint32_t Cmd)
{
    if (Cmd < 27) S->Counts[Cmd]++;
    else if (Cmd >= 2049 && Cmd <= 2053) S->Counts[27 + Cmd - 2049]++;
}

static void Off(FLASH_LOGIC* S)
{
    S->Level = FL_OFF;
    S->MainOn = 0;
}

// CSL packet (command 2051), layout as in SendCSLPacket (0x7138 of the original), close to Linux cam_flash:
//   +0 u32 op_code: bits 31:24 device type (7 = flash), bits 23:0 packet opcode (0 init, 1 set ops, 2 non-realtime, 0x7f nop)
//   +8 u64 request id, +24 u32 cmd_buf_offset, +28 u32 num_cmd_buf; descriptor i at d = 96 + cmd_buf_offset + 28 * i:
//   +12 u64 handle, +20 u32 offset (the original: x11 = P + off + 28 i, [x11 + 108], [x11 + 116], no length check).
//   Opcode 1: command byte 3 = 11 (flash fire), byte 2 = operation (1 off, 2 fire low, 3 fire high), +4/+8 u32 LED1/LED2 mA,
//   +24 u64 request id (fire high). Opcode 2: the original looks for type 14 operation 2 (meaning unknown): logged only.
//   Other opcodes (0x7f nop on every request): nothing.
static int Csl(FLASH_LOGIC* S, const uint8_t* P, uint32_t Len, FL_RESOLVE Resolve, void* Context)
{
    uint32_t op, dev, code, off, n, i, avail;
    int rc = FL_OK;
    uint32_t k = S->CslPackets < 3 ? S->CslPackets : 3;     // keep the first three packets and the last one (0.2)
    S->CslPackets++;
    S->RawLen[k] = Len;
    avail = S->CslAvail > Len ? S->CslAvail : Len;
    memset(S->Raw[k], 0, sizeof(S->Raw[k]));
    if (P) memcpy(S->Raw[k], P, avail < sizeof(S->Raw[k]) ? avail : sizeof(S->Raw[k]));
    if (!P || Len < 32)
        return FL_EBADPARM;
    op = Rd32(P); dev = op >> 24; code = op & 0xFFFFFF;
    off = Rd32(P + 24); n = Rd32(P + 28);
    S->LastCslOp = op;
    if (dev == 7)
        S->CslOps[code == 0 ? 0 : code == 1 ? 1 : code == 2 ? 2 : code == 0x7f ? 3 : 4]++;
    if (n > 16 || (n && 96ull + off + 28ull * (n - 1) + 24 > avail))   // handle and offset of every descriptor readable, checked first
        return FL_EBADPARM;
    if (dev == 7 && code <= 2) S->CmdN = 0;
    for (i = 0; i < n; i++) {
        uint64_t d = 96ull + off + 28ull * i;
        const uint8_t* c;
        if (dev != 7) { rc = FL_EUNSUPPORTED; continue; }      // the original logs and goes on
        if (code > 2)
            continue;                                         // nop and others: nothing to read or switch
        c = Resolve ? Resolve(Context, Rd64(P + d + 12), Rd32(P + d + 20), 32) : 0;
        if (c && i < 4) { memcpy(S->Cmd[i], c, 32); S->CmdN = i + 1; }    // logged, also for init and non-realtime packets
        if (code != 1)
            continue;                                         // init / non-realtime: nothing to switch
        if (!c)
            return FL_EBADPARM;
        if (c[3] != 11)
            continue;
        switch (c[2]) {
        case 1:                                               // off; while a main flash waits for its SOF it stays (original)
            S->CslFire[1]++;
            if (!S->MainOn)
                Off(S);
            break;
        case 2:                                               // fire low: pre-flash / video light
            S->CslFire[2]++;
            S->LowMa[0] = Rd32(c + 4); S->LowMa[1] = Rd32(c + 8);
            if (!S->MainOn)
                S->Level = FL_LOW;
            break;
        case 3:                                               // fire high: main flash, off at the SOF of request + 3
            S->CslFire[3]++;
            S->HighMa[0] = Rd32(c + 4); S->HighMa[1] = Rd32(c + 8);
            S->OffReq = Rd64(c + 24) + 3;
            S->MainOn = 1;
            S->Level = FL_HIGH;
            break;
        default:
            break;
        }
    }
    return rc;
}

static int OutU32(void* Out, uint32_t OutLen, uint32_t* Written, uint32_t Value)
{
    if (Written) *Written = 4;
    if (!Out) return FL_OK;
    if (OutLen != 4) return FL_EBADPARM;
    memcpy(Out, &Value, 4);
    return FL_OK;
}

int FlashLogicDispatch(FLASH_LOGIC* S, uint32_t Cmd, const void* In, uint32_t InLen, void* Out, uint32_t OutLen,
                       uint32_t* Written, FL_RESOLVE Resolve, void* Context)
{
    const uint8_t* in = (const uint8_t*)In;
    int rc = FL_OK;
    if (!S || (!In && InLen) || (!Out && OutLen) || (Out && !Written))     // the checks of the original, same order of meaning
        return FL_ENULL;
    Count(S, Cmd);
    switch (Cmd) {
    case 1: case 3: case 4: Off(S); break;                    // close / power down: dark
    case 0: case 2: case 11: case 12: case 18: case 20: case 23:
        if (Written && Out) *Written = 0;
        break;
    case 5: rc = OutU32(Out, OutLen, Written, 2); break;
    case 7: case 9: rc = OutU32(Out, OutLen, Written, 3); break;
    case 6:                                                   // capabilities (40 bytes); zero: AVStream does not send it to the flash
        if (Written) *Written = 40;
        if (Out) { if (OutLen != 40) rc = FL_EBADPARM; else memset(Out, 0, 40); }
        break;
    case 19: if (!in || InLen != 8) rc = FL_EBADPARM; break;
    case 22:                                                  // SOF: u64 request id
        if (!in || InLen < 8) { rc = FL_EBADPARM; break; }
        S->LastSof = Rd64(in);
        if (S->MainOn && S->OffReq <= S->LastSof)
            Off(S);
        break;
    case 24: Off(S); break;                                   // stream stop
    case 25: if (in && InLen >= 1) S->Byte25 = in[0]; break;
    case 26: if (in && InLen >= 4) S->Word26 = Rd32(in); break;
    case 2050:                                                // strobe configuration
        S->Raw2050Len = InLen;
        memset(S->Raw2050, 0, sizeof(S->Raw2050));
        if (in) memcpy(S->Raw2050, in, InLen < sizeof(S->Raw2050) ? InLen : sizeof(S->Raw2050));
        if (in && InLen >= 12) S->TriggerType = Rd32(in + 8);
        break;
    case 2051:                                                // CSL packet: own result kept, CamX always gets OK (0.2):
        S->CslStatus = (uint32_t)Csl(S, in, InLen, Resolve, Context);   // with 14 the main camera did not start at all
        return FL_OK;
    default: rc = FL_EUNSUPPORTED; break;                     // 8, 10, 13..17, 21, 2049, 2052.. as the original
    }
    if (rc) S->LastError = rc;
    return rc;
}
