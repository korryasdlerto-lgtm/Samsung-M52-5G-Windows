#include "afc_logic.h"
#include "otg_logic.h"      // chip indices OTG_CHG, OTG_MUIC

#define CHG_STATUS1         0x0D    // bit 0: VBUS present
#define CHG_VBUSCNTL        0x15    // bits 6:0: input current limit, 100 mA + 25 mA steps
#define CHG_CHGCNTL2        0x18    // charge current, 109.375 mA + 15.625 mA steps from 0x07

#define MUIC_INT2           0x02    // read-clear
#define MUIC_INTMASK2       0x04
#define MUIC_DEV1           0x07
#define MUIC_DEV2           0x08
#define MUIC_AFCCNTL        0x09
#define MUIC_AFCTXD         0x0A
#define MUIC_AFCSTATUS      0x0B
#define MUIC_VBUS_VOLTAGE   0x0C    // 100 mV steps

#define INT2_AFC_ACCEPTED   0x02
#define INT2_VBUS_UPDATE    0x04
#define INT2_AFC_ERROR      0x20
#define DEV1_DCP            0x04
#define DEV1_AFC_TA         0x20
#define DEV2_HVDCP          0x40
#define AFCCNTL_ENAFC       0x01
#define AFCCNTL_VBUS_READ   0x08

#define TXD_9V_1650MA       0x46
#define TXD_5V_1950MA       0x08
#define PRE_AFC_INPUT_MA    500

#define WAIT_POLLS          3       // about 3 s of a stable DCP before the request (Samsung waits 2 s)
#define CHECK_POLLS         30      // VBUS check at 9 V every ~30 s
#define MAX_RETRIES         3       // 9 V requests per plug-in
#define MAX_FAILURES        3

static int Update(const AFC_IO* Io, int Chip, unsigned char Reg, unsigned char Mask, unsigned char Value)
{
    unsigned char old;
    int rc = Io->Read(Io->Context, Chip, Reg, &old);
    if (rc)
        return rc;      // never write a value based on a failed read
    return Io->Write(Io->Context, Chip, Reg, (unsigned char)((old & ~Mask) | (Value & Mask)));
}

static int SetCurrents(const AFC_IO* Io, unsigned int InputMa, unsigned int ChargeMa)
{
    unsigned int ua = ChargeMa * 1000;
    unsigned char in = InputMa < 100 ? 0 : (unsigned char)(((InputMa - 100) / 25) & 0x7F);
    unsigned char chg = ua < 109375 ? 0x07 : ua > 3500000 ? 0xE0 : (unsigned char)(7 + (ua - 109375) / 15625);
    int rc = Update(Io, OTG_CHG, CHG_VBUSCNTL, 0x7F, in);
    int rc2 = Io->Write(Io->Context, OTG_CHG, CHG_CHGCNTL2, chg);
    return rc ? rc : rc2;
}

// VBUS in mV via the MUIC ADC, 0 if it could not be measured.
static unsigned int MeasureVbus(const AFC_IO* Io)
{
    unsigned char v = 0;
    int i, rc;
    if (Update(Io, OTG_MUIC, MUIC_AFCCNTL, AFCCNTL_VBUS_READ, AFCCNTL_VBUS_READ))
        return 0;
    for (i = 0; i < 10; i++) {
        Io->Sleep(Io->Context, 20);
        if (!Io->Read(Io->Context, OTG_MUIC, MUIC_INT2, &v) && (v & INT2_VBUS_UPDATE))
            break;
    }
    rc = Update(Io, OTG_MUIC, MUIC_AFCCNTL, AFCCNTL_VBUS_READ, 0);
    if (i == 10 || rc || Io->Read(Io->Context, OTG_MUIC, MUIC_VBUS_VOLTAGE, &v))
        return 0;
    return v * 100u;
}

// Asks the adapter for a voltage. Returns 0 if it accepted and VBUS is in [MinMv, MaxMv]. *Vbus: measured VBUS or 0.
static int Request(const AFC_IO* Io, unsigned char Txd, unsigned int MinMv, unsigned int MaxMv, unsigned int* Vbus)
{
    unsigned char mask, v;
    int rc, attempt, i, accepted = 0;

    *Vbus = 0;
    rc = Io->Read(Io->Context, OTG_MUIC, MUIC_INTMASK2, &mask);
    if (rc)
        return rc;
    rc = Io->Write(Io->Context, OTG_MUIC, MUIC_INTMASK2, (unsigned char)(mask | 0x3F));
    if (!rc) rc = Io->Read(Io->Context, OTG_MUIC, MUIC_INT2, &v);            // clear old events
    if (!rc) rc = Io->Read(Io->Context, OTG_MUIC, MUIC_AFCSTATUS, &v);
    if (!rc) rc = Io->Write(Io->Context, OTG_MUIC, MUIC_AFCTXD, Txd);
    for (attempt = 0; !rc && !accepted && attempt < 3; attempt++) {         // the phone needed 2 attempts under Linux
        if (attempt)
            rc = Update(Io, OTG_MUIC, MUIC_AFCCNTL, AFCCNTL_ENAFC, 0);
        if (!rc)
            rc = Update(Io, OTG_MUIC, MUIC_AFCCNTL, AFCCNTL_ENAFC, AFCCNTL_ENAFC);
        for (i = 0; !rc && i < 10; i++) {
            Io->Sleep(Io->Context, 50);
            if (Io->Read(Io->Context, OTG_MUIC, MUIC_INT2, &v))
                continue;
            if (v & INT2_AFC_ACCEPTED) { accepted = 1; break; }
            if (v & INT2_AFC_ERROR)
                break;
        }
    }
    (void)Update(Io, OTG_MUIC, MUIC_AFCCNTL, AFCCNTL_ENAFC, 0);
    if (!rc)
        *Vbus = MeasureVbus(Io);
    (void)Io->Write(Io->Context, OTG_MUIC, MUIC_INTMASK2, mask);
    if (rc)
        return rc;
    if (!accepted)
        return AFC_E_REJECTED;
    if (*Vbus < MinMv || *Vbus > MaxMv)
        return AFC_E_VBUS;
    return 0;
}

static int IsHvCharger(const AFC_STATE* S)
{
    return (S->Dev1 & DEV1_DCP) && ((S->Dev2 & DEV2_HVDCP) || (S->Dev1 & DEV1_AFC_TA));
}

// Back to 5 V and the ACPI currents. Lower the input first, as Samsung does.
static int To5V(AFC_STATE* S, const AFC_IO* Io)
{
    unsigned int vbus;
    int rc = SetCurrents(Io, PRE_AFC_INPUT_MA, S->DefChargeMa);
    int rc2 = Request(Io, TXD_5V_1950MA, 4000, 6000, &vbus);
    if (vbus)
        S->VbusMv = vbus;
    int rc3 = SetCurrents(Io, S->DefInputMa, S->DefChargeMa);     // the chip takes 9 V, so the ACPI currents are safe either way
    return rc2 ? rc2 : rc ? rc : rc3;
}

static int To9V(AFC_STATE* S, const AFC_IO* Io)
{
    unsigned int vbus = 0;
    int rc;
    S->Retries++;
    rc = SetCurrents(Io, PRE_AFC_INPUT_MA, S->DefChargeMa);
    if (!rc)
        rc = Request(Io, TXD_9V_1650MA, 7000, 10000, &vbus);
    if (!rc) {
        S->VbusMv = vbus;
        rc = SetCurrents(Io, S->HvInputMa, S->HvChargeMa);
        if (!rc)
            return 0;
    }
    if (vbus)
        S->VbusMv = vbus;
    (void)To5V(S, Io);
    return rc;
}

void AfcInit(AFC_STATE* S)
{
    S->State = AFC_IDLE;
    S->Polls = S->Retries = S->Failures = 0;
    S->Dev1 = S->Dev2 = 0;
    S->VbusMv = 0;
    S->LastError = 0;
}

static void Unplugged(AFC_STATE* S, const AFC_IO* Io)
{
    if (S->State == AFC_HV)     // the adapter is gone or will start at 5 V
        S->LastError = SetCurrents(Io, S->DefInputMa, S->DefChargeMa);
    S->State = AFC_IDLE;
    S->Polls = S->Retries = 0;
    S->VbusMv = 0;
}

int AfcPoll(AFC_STATE* S, const AFC_IO* Io, int Source)
{
    unsigned char status;
    int rc;

    if (!S->HasMuic)
        return 0;
    rc = Io->Read(Io->Context, OTG_CHG, CHG_STATUS1, &status);
    if (rc) {
        S->Failures++;
        return rc;
    }
    S->Failures = 0;
    if (!(status & 1)) {
        Unplugged(S, Io);
        S->Dev1 = S->Dev2 = 0;
        return 0;
    }
    if (Io->Read(Io->Context, OTG_MUIC, MUIC_DEV1, &S->Dev1) || Io->Read(Io->Context, OTG_MUIC, MUIC_DEV2, &S->Dev2))
        return AFC_E_MUIC;
    if (!S->Allowed)
        return 0;
    S->Polls++;
    switch (S->State) {
    case AFC_IDLE:
        if (Source && IsHvCharger(S)) {
            S->State = AFC_WAIT;
            S->Polls = 1;
        }
        return 0;
    case AFC_WAIT:
        if (!Source || !IsHvCharger(S)) {
            S->State = AFC_IDLE;
            return 0;
        }
        if (S->Polls < WAIT_POLLS)
            return 0;
        S->Polls = 0;
        rc = To9V(S, Io);
        S->LastError = rc;
        // a bus error may pass, a refusal or a wrong VBUS stays until the cable is unplugged
        S->State = !rc ? AFC_HV : rc != AFC_E_REJECTED && rc != AFC_E_VBUS && S->Retries < MAX_RETRIES ? AFC_IDLE : AFC_FAILED;
        return rc;
    case AFC_HV:
        if (!(S->Dev1 & DEV1_DCP)) {         // charger type changed under us: 5 V and leave it until unplug
            S->LastError = To5V(S, Io);
            S->State = AFC_FAILED;
            return S->LastError;
        }
        if (S->Polls < CHECK_POLLS)
            return 0;
        S->Polls = 0;
        S->VbusMv = MeasureVbus(Io);
        if (S->VbusMv && S->VbusMv < 7000) {   // the adapter went back to 5 V by itself: ACPI currents, try again
            S->LastError = SetCurrents(Io, S->DefInputMa, S->DefChargeMa);
            S->State = S->Retries < MAX_RETRIES ? AFC_IDLE : AFC_FAILED;
        } else if (S->VbusMv > 10000) {
            S->LastError = To5V(S, Io);
            S->State = AFC_FAILED;
        }
        return S->LastError;
    default:                                    // AFC_FAILED: wait for the cable to be unplugged
        return 0;
    }
}

int AfcStop(AFC_STATE* S, const AFC_IO* Io)
{
    int rc = 0;
    if (S->State == AFC_HV)
        rc = To5V(S, Io);
    S->State = AFC_IDLE;
    return rc;
}
