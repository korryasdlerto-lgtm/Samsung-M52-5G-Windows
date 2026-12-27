#include "torch_logic.h"

#define CHG_STATUS1     0x0D    // bit 0: VBUS present
#define CHG_CNTL2       0x14    // bits 3:0: operating mode
#define CHG_BSTCNTL1    0x23
#define FLEDCNTL1       0x41    // bits 1:0: 0 off, 1 torch, 2 flash, 3 by GPIO
#define FLEDCNTL2       0x42    // bits 6:4: torch current
#define TC_CC_STATUS    0x28
#define MODE_MASK       0x0F
#define MODE_FLASH_BOOST 0x08
#define BST_MASK        0xCF
#define BST_5V1_900MA   0x46
#define CUR_MASK        0x70
#define FLASH_CUR_MASK  0x0F    // FLEDCNTL2 bits 3:0: flash current (Samsung flash-brightness 15)
#define FLASH_CUR_MAX   0x0F

static int Update(const OTG_IO* Io, unsigned char Reg, unsigned char Mask, unsigned char Value)
{
    unsigned char old;
    int rc = Io->Read(Io->Context, OTG_CHG, Reg, &old);
    if (rc)
        return rc;      // never write a value based on a failed read
    return Io->Write(Io->Context, OTG_CHG, Reg, (unsigned char)((old & ~Mask) | (Value & Mask)));
}

static int BoostOff(TORCH_STATE* S, const OTG_IO* Io)
{
    int mode, bst;
    if (!S->OwnBoost)
        return 0;
    mode = Update(Io, CHG_CNTL2, MODE_MASK, S->SavedMode);
    bst = Io->Write(Io->Context, OTG_CHG, CHG_BSTCNTL1, S->SavedBst);
    S->OwnBoost = mode || bst;
    return mode ? mode : bst;
}

int TorchOff(TORCH_STATE* S, const OTG_IO* Io)
{
    int led = 0, cur = 0, boost;
    if (!S->On && !S->OwnBoost && !S->OffPending && !S->CurSaved)
        return 0;
    if (S->On || S->OffPending)
        led = Update(Io, FLEDCNTL1, 0x03, 0);
    if (S->CurSaved) {
        cur = Update(Io, FLEDCNTL2, CUR_MASK, S->SavedCur);
        S->CurSaved = cur != 0;
    }
    boost = BoostOff(S, Io);                    // the LED first, then its supply
    S->OffPending = led || cur || boost;
    S->On = led != 0;
    return led ? led : cur ? cur : boost;
}

static int BoostOn(TORCH_STATE* S, const OTG_IO* Io)
{
    unsigned char mode;
    int rc = Io->Read(Io->Context, OTG_CHG, CHG_CNTL2, &mode);
    if (!rc) rc = Io->Read(Io->Context, OTG_CHG, CHG_BSTCNTL1, &S->SavedBst);
    if (rc)
        return rc;
    S->SavedMode = mode & MODE_MASK;
    S->OwnBoost = 1;                            // from here on BoostOff has something to undo
    rc = Update(Io, CHG_BSTCNTL1, BST_MASK, BST_5V1_900MA);
    if (!rc) rc = Update(Io, CHG_CNTL2, MODE_MASK, MODE_FLASH_BOOST);
    return rc;
}

int TorchPoll(TORCH_STATE* S, const OTG_IO* Io, int Want, int OtgBoost)
{
    unsigned char cc, status;
    int rc, otg;
    if (S->OffPending) {
        rc = TorchOff(S, Io);
        if (rc)
            return rc;
    }
    if (!Want) {
        S->State = TORCH_OFF;
        return TorchOff(S, Io);
    }
    rc = Io->Read(Io->Context, OTG_TYPEC, TC_CC_STATUS, &cc);
    if (!rc) rc = Io->Read(Io->Context, OTG_CHG, CHG_STATUS1, &status);
    if (rc) {
        TorchOff(S, Io);                        // do not leave the boost on blind
        S->State = TORCH_OFF;
        return rc;
    }
    otg = OtgBoost || (cc & 0x07) == 0x02;
    if (otg || (status & 1)) {                  // v5: a device on the port (the LED runs from the OTG boost), or a charger: no boost of ours
        rc = BoostOff(S, Io);
        if (rc) { TorchOff(S, Io); S->State = TORCH_OFF; return rc; }
    } else if (!S->OwnBoost) {
        if (S->On) {                            // the charger went away under a lit LED: dark until the boost runs
            rc = Update(Io, FLEDCNTL1, 0x03, 0);
            if (rc) { TorchOff(S, Io); S->State = TORCH_OFF; return rc; }
            S->On = 0;
        }
        rc = BoostOn(S, Io);
        if (rc) { TorchOff(S, Io); S->State = TORCH_OFF; return rc; }
    }
    if (!S->On) {
        rc = 0;
        if (!S->CurSaved) {
            unsigned char cur;
            rc = Io->Read(Io->Context, OTG_CHG, FLEDCNTL2, &cur);
            if (!rc) { S->SavedCur = cur & CUR_MASK; S->CurSaved = 1; }
        }
        if (!rc) rc = Update(Io, FLEDCNTL2, CUR_MASK, (unsigned char)((S->Code & 7) << 4));
        if (!rc) { S->On = 1; rc = Update(Io, FLEDCNTL1, 0x03, 0x01); }
        if (rc) { S->On = 1; TorchOff(S, Io); S->State = TORCH_OFF; return rc; }
    }
    S->State = otg ? TORCH_ON_OTG : S->OwnBoost ? TORCH_ON_BOOST : TORCH_ON;
    return 0;
}

// v7 camera flash. Off: the flash current back, then everything the torch path saved (LED, torch current, boost).
static int FlashOff(TORCH_STATE* S, const OTG_IO* Io)
{
    int led = 0, cur = 0, rest;
    if (S->FlashLevel == FLASH_HIGH || S->On || S->OffPending)
        led = Update(Io, FLEDCNTL1, 0x03, 0);
    if (S->FlashCurSaved) {
        cur = Update(Io, FLEDCNTL2, FLASH_CUR_MASK, S->SavedFlashCur);
        S->FlashCurSaved = cur != 0;
    }
    if (led)
        S->OffPending = 1;
    rest = TorchOff(S, Io);
    if (S->FlashCurSaved)
        S->OffPending = 1;
    S->FlashLevel = FLASH_OFF;
    S->State = TORCH_OFF;
    return led ? led : cur ? cur : rest;
}

int TorchFlash(TORCH_STATE* S, const OTG_IO* Io, int Level, int OtgBoost, int NoHigh)
{
    unsigned char cc, cur;
    int rc;
    if (Level == FLASH_OFF)
        return FlashOff(S, Io);
    if (Level == FLASH_HIGH && !NoHigh && !OtgBoost) {
        rc = Io->Read(Io->Context, OTG_TYPEC, TC_CC_STATUS, &cc);
        if (rc) { FlashOff(S, Io); return rc; }
        if ((cc & 0x07) == 0x02)
            NoHigh = 1;                         // a device on the port: its OTG boost is the supply, no flash current from it
    } else
        NoHigh = 1;
    if (Level == FLASH_HIGH && !NoHigh) {
        if (S->FlashLevel == FLASH_HIGH)
            return 0;
        if (S->On) {                            // torch light from before: dark while the supply changes
            rc = Update(Io, FLEDCNTL1, 0x03, 0);
            if (rc) { FlashOff(S, Io); return rc; }
            S->On = 0;
        }
        if (!S->OwnBoost) {
            rc = BoostOn(S, Io);                // FLASH_BOOST also with a charger, as Samsung does
            if (rc) { FlashOff(S, Io); return rc; }
        }
        if (!S->FlashCurSaved) {
            rc = Io->Read(Io->Context, OTG_CHG, FLEDCNTL2, &cur);
            if (rc) { FlashOff(S, Io); return rc; }
            S->SavedFlashCur = cur & FLASH_CUR_MASK;
            S->FlashCurSaved = 1;
        }
        rc = Update(Io, FLEDCNTL2, FLASH_CUR_MASK, FLASH_CUR_MAX);
        if (!rc) { S->On = 1; rc = Update(Io, FLEDCNTL1, 0x03, 0x02); }
        if (rc) { S->On = 1; FlashOff(S, Io); return rc; }
        S->FlashLevel = FLASH_HIGH;
        S->State = TORCH_ON_BOOST;
        return 0;
    }
    if (S->FlashLevel == FLASH_HIGH) {          // HIGH -> LOW: through off, the torch path then sets its own supply
        rc = FlashOff(S, Io);
        if (rc) return rc;
    }
    rc = TorchPoll(S, Io, 1, OtgBoost);
    if (rc) { FlashOff(S, Io); return rc; }
    S->FlashLevel = FLASH_LOW;
    return 0;
}
