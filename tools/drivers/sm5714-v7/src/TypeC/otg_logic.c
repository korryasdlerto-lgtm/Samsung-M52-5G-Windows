#include "otg_logic.h"

#define CHG_STATUS1         0x0D    // bit 0: VBUS present
#define CHG_CNTL2           0x14    // bits 3:0: operating mode
#define CHG_BSTCNTL1        0x23    // bits 7:6: OTG current limit, bits 3:0: boost voltage
#define MODE_MASK           0x0F
#define MODE_CHARGE         0x05
#define MODE_OTG            0x07
#define BST_MASK            0xCF
#define BST_5V1_900MA       0x46

#define TC_STATUS1          0x0B    // bit 0: VBUS present, bit 3: attached
#define TC_CC_STATUS        0x28    // bits 2:0: 1 = source, 2 = sink, 3 = audio, 4/5 = debug accessory
#define TC_CC_CNTL1         0x29
#define TC_CC_CNTL3         0x2B
#define TC_PD_STATE0        0xD5
#define CC_ATTACH_MASK      0x07
#define CC_SINK             0x02

#define MUIC_MANUAL_SW      0x06
#define MUIC_USB            0x89
#define MUIC_AUTO           0x00

#define MAX_FAILURES        3

static int Update(const OTG_IO* Io, int Chip, unsigned char Reg, unsigned char Mask, unsigned char Value)
{
    unsigned char old;
    int rc = Io->Read(Io->Context, Chip, Reg, &old);
    if (rc)
        return rc;      // never write a value based on a failed read
    return Io->Write(Io->Context, Chip, Reg, (unsigned char)((old & ~Mask) | (Value & Mask)));
}

// Always tries every step, so that one failed transfer does not leave VBUS on. Repeated by OtgPoll until all of them worked.
int OtgOff(OTG_STATE* S, const OTG_IO* Io)
{
    int mode, muic = 0, bst;
    if (!S->BoostOn)
        return 0;
    mode = Update(Io, OTG_CHG, CHG_CNTL2, MODE_MASK, MODE_CHARGE);
    if (S->HasMuic)
        muic = Io->Write(Io->Context, OTG_MUIC, MUIC_MANUAL_SW, MUIC_AUTO);
    bst = Io->Write(Io->Context, OTG_CHG, CHG_BSTCNTL1, S->SavedBst);
    S->OffPending = mode || muic || bst;
    S->BoostOn = S->OffPending;
    return mode ? mode : muic ? muic : bst;
}

static int OtgOn(OTG_STATE* S, const OTG_IO* Io)
{
    unsigned char status;
    int rc = Io->Read(Io->Context, OTG_CHG, CHG_STATUS1, &status);
    if (rc)
        return rc;
    if (status & 1)     // somebody else already drives VBUS
        return -1;
    rc = Io->Read(Io->Context, OTG_CHG, CHG_BSTCNTL1, &S->SavedBst);
    if (rc)
        return rc;
    S->BoostOn = 1;     // from here on OtgOff has something to undo
    rc = Update(Io, OTG_CHG, CHG_BSTCNTL1, BST_MASK, BST_5V1_900MA);
    if (!rc && S->HasMuic)
        rc = Io->Write(Io->Context, OTG_MUIC, MUIC_MANUAL_SW, MUIC_USB);
    if (!rc)
        rc = Update(Io, OTG_CHG, CHG_CNTL2, MODE_MASK, MODE_OTG);
    if (rc)
        OtgOff(S, Io);
    return rc;
}

// Dual-role toggling, so that the chip can detect a device. Changes nothing in watch-only mode.
int OtgInit(OTG_STATE* S, const OTG_IO* Io)
{
    unsigned char status, state;
    int rc;
    if (!S->Allowed)
        return 0;
    rc = Io->Write(Io->Context, OTG_TYPEC, TC_CC_CNTL1, 0x41);
    if (!rc) rc = Io->Read(Io->Context, OTG_TYPEC, TC_STATUS1, &status);
    if (!rc) rc = Io->Read(Io->Context, OTG_TYPEC, TC_PD_STATE0, &state);
    if (rc || (status & 0x08))
        return rc;
    state &= 0x0F;
    return Io->Write(Io->Context, OTG_TYPEC, TC_CC_CNTL3,
                     (state == 0x1 || (state == 0xA && (status & 1))) ? 0x82 : 0x80);
}

int OtgPoll(OTG_STATE* S, const OTG_IO* Io)
{
    unsigned char cc;
    int rc = Io->Read(Io->Context, OTG_TYPEC, TC_CC_STATUS, &cc);
    if (rc) {
        if (++S->Failures >= MAX_FAILURES)
            OtgOff(S, Io);
        return rc;
    }
    S->Failures = 0;
    S->CcStatus = cc;
    if ((cc & CC_ATTACH_MASK) != CC_SINK) {
        S->Blocked = 0;
        return OtgOff(S, Io);
    }
    if (!S->Allowed || S->Blocked)
        return OtgOff(S, Io);   // also retries a switch-off that failed before
    if (S->OffPending) {
        rc = OtgOff(S, Io);
        if (rc)
            return rc;
    }
    if (S->BoostOn)
        return 0;
    rc = OtgOn(S, Io);
    if (rc)
        S->Blocked = 1;
    return rc;
}
