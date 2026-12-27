// Torch (flashlight LED) of the SM5714 FLED block, I2C 0x49 like the charger. No Windows dependencies, tested on a PC.
// From the Linux m52xq port (sm5714_charger.c + LED white:flash, boot v114, the torch worked; live test with a cable:
// FLEDCNTL2 0x25 -> 0x75, FLEDCNTL1 0x1c -> 0x1d lit, back to 0x1c/0x25 dark):
//   FLEDCNTL2 0x42 bits 6:4 = current code (Linux torch-brightness 7), FLEDCNTL1 0x41 bits 1:0 = mode (0 off, 1 torch).
//   Without VBUS the LED needs the boost: CNTL2 0x14 bits 3:0 = FLASH_BOOST 0x8, BSTCNTL1 0x23 = 5.1 V / 900 mA (saved, put back).
//   With VBUS (a charger) the chip stays in its charging mode.
// v5: a device on the port (CC sink) or the OTG boost on: the boost belongs to OTG (mode USB_OTG, 5.1 V / 900 mA) and the LED
// runs from it, as in the Samsung table (sm5714_charger_oper.c: OTG + TORCH -> OP_MODE_USB_OTG) and the Linux port
// (USB_OTG > FLASH_BOOST). Our own boost is given back first, so OTG never saves FLASH_BOOST as the mode to return to.
// (v4 switched the torch off here, TORCH_BLOCKED; no longer reported.)
#pragma once
#include "otg_logic.h"

enum { TORCH_OFF = 0, TORCH_ON = 1, TORCH_ON_BOOST = 2, TORCH_BLOCKED = 3, TORCH_ON_OTG = 4 };

typedef struct _TORCH_STATE {
    int Code;                   // current code 0..7
    int On;                     // the LED mode is set
    int OwnBoost;               // we changed CNTL2/BSTCNTL1
    int OffPending;             // a switch-off step failed: tried again at the next poll
    int CurSaved;               // SavedCur holds the current bits from before us
    int State;                  // TORCH_* for the registry
    unsigned char SavedMode, SavedBst, SavedCur;
    // v7: camera flash (driver m52flash through an internal IOCTL)
    int FlashLevel;             // FLASH_*: what the LED does for the camera now
    int FlashCurSaved;          // SavedFlashCur holds the flash current bits from before us
    unsigned char SavedFlashCur;
} TORCH_STATE;

// v7 camera flash, as in the Samsung driver leds-sm5714-fled.c and the M52 DTBO (flash-brightness 15):
//   LOW  = torch mode (FLEDCNTL1 = 1) with the torch current: pre-flash and the video light;
//   HIGH = flash mode (FLEDCNTL1 = 2) with the flash current FLEDCNTL2 bits 3:0 = 15; the chip always runs FLASH_BOOST for it,
//          also with a charger (Samsung table sm5714_charger_oper.c: VBUS + FLASH -> OP_MODE_FLASH_BOOST).
//   HIGH is not allowed with the OTG boost, a device on the port or a 9 V AFC charger (Samsung drops AFC to 5 V first;
//   we do not): then LOW is used. The caller limits how long HIGH stays on.
enum { FLASH_OFF = 0, FLASH_LOW = 1, FLASH_HIGH = 2 };
// Level: FLASH_*; NoHigh: HIGH not allowed now (9 V charger). Reads CC and VBUS itself. 0 = ok, else the bus error (LED then off).
int TorchFlash(TORCH_STATE* S, const OTG_IO* Io, int Level, int OtgBoost, int NoHigh);

// Want: the user wants light; OtgBoost: the OTG boost is on now. Reads CC and VBUS itself. 0 = ok, else the bus error.
int TorchPoll(TORCH_STATE* S, const OTG_IO* Io, int Want, int OtgBoost);
// Everything back as it was; every step is tried even if one fails.
int TorchOff(TORCH_STATE* S, const OTG_IO* Io);
