// Samsung AFC (9 V charging) for the SM5714. No Windows dependencies, so that it can be tested on a PC.
// Sequence from the Samsung kernel (sm5714-muic-afc.c), checked on this phone under Linux on 2026-09-26: 9 V accepted, VBUS 8.7 V.
#pragma once

typedef struct _AFC_IO {
    void* Context;
    int (*Read)(void* Context, int Chip, unsigned char Reg, unsigned char* Value);   // 0 = ok
    int (*Write)(void* Context, int Chip, unsigned char Reg, unsigned char Value);   // 0 = ok
    void (*Sleep)(void* Context, unsigned int Ms);
} AFC_IO;

enum { AFC_IDLE = 0, AFC_WAIT = 1, AFC_HV = 2, AFC_FAILED = 3 };
// Own errors; bus errors are NTSTATUS values (negative).
enum { AFC_E_REJECTED = 0xAF02, AFC_E_VBUS = 0xAF03, AFC_E_MUIC = 0xAF04 };

typedef struct _AFC_STATE {
    // settings
    int Allowed;                    // 0: only read the charger type, never write
    int HasMuic;
    unsigned int DefInputMa;        // from ACPI, used without AFC
    unsigned int DefChargeMa;
    unsigned int HvInputMa;         // at 9 V
    unsigned int HvChargeMa;
    // state
    int State;
    int Polls;                      // polls in the current state
    int Retries;                    // 9 V requests since the cable was plugged in
    int Failures;                   // consecutive failed reads of the charger status
    unsigned char Dev1, Dev2;       // MUIC DEVICETYPE1/2
    unsigned int VbusMv;            // last measured VBUS, 0 = not measured
    int LastError;
} AFC_STATE;

void AfcInit(AFC_STATE* S);
// Source: a charger is attached according to the Type-C chip and our own 5 V boost is off.
int AfcPoll(AFC_STATE* S, const AFC_IO* Io, int Source);
// Before the driver stops: back to 5 V and the ACPI currents.
int AfcStop(AFC_STATE* S, const AFC_IO* Io);
