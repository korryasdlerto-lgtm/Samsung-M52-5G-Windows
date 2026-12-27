// USB OTG (VBUS out) logic for the SM5714. No Windows dependencies, so that it can be tested on a PC.
// Type-C: I2C 0x33, charger: I2C 0x49, MUIC (D+/D- switch): I2C 0x25.
#pragma once

enum { OTG_CHG = 0, OTG_TYPEC = 1, OTG_MUIC = 2 };

typedef struct _OTG_IO {
    void* Context;
    int (*Read)(void* Context, int Chip, unsigned char Reg, unsigned char* Value);   // 0 = ok
    int (*Write)(void* Context, int Chip, unsigned char Reg, unsigned char Value);   // 0 = ok
} OTG_IO;

typedef struct _OTG_STATE {
    int HasMuic;                // the ACPI node has the 0x25 resource
    int Allowed;                // 0: only watch the port, never switch VBUS on
    int BoostOn;                // we may be driving VBUS
    int OffPending;             // switching off failed somewhere: try again at the next poll
    int Blocked;                // sink seen while VBUS was already there, or switching on failed: wait for a detach
    int Failures;               // consecutive failed reads of CC_STATUS
    unsigned char SavedBst;     // BSTCNTL1 before the boost
    unsigned char CcStatus;     // last value read
} OTG_STATE;

int OtgInit(OTG_STATE* S, const OTG_IO* Io);
int OtgOff(OTG_STATE* S, const OTG_IO* Io);
int OtgPoll(OTG_STATE* S, const OTG_IO* Io);
