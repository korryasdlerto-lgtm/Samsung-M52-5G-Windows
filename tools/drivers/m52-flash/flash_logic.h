// m52flash: the camera command interface of qccamflash7280.sys (Qualcomm 1.0.4056.4400, A52s package), rebuilt from its code
// (see ../README.md). No Windows dependencies, tested on a PC. The LED itself is switched by SM5714Pmic (IOCTL_M52_SM5714_FLASH).
#pragma once
#if defined(_MSC_VER)                   // kernel build (clang-cl): the WDK has no stdint.h
typedef unsigned __int8 uint8_t;
typedef unsigned __int32 uint32_t;
typedef unsigned __int64 uint64_t;
#else
#include <stdint.h>
#endif

enum { FL_OFF = 0, FL_LOW = 1, FL_HIGH = 2 };
// Return codes of the Qualcomm dispatch (AEE style), as the original returns them.
enum { FL_OK = 0, FL_EBADPARM = 14, FL_EUNSUPPORTED = 20, FL_ENULL = 29 };
#define FL_CMD_SLOTS 32             // counters: commands 0..26 in slots 0..26, 2049..2053 in 27..31

typedef struct _FLASH_LOGIC {
    int Level;                      // FL_*: what the LED should do
    int MainOn;                     // HIGH from a CSL FIREHIGH, waiting for the SOF of OffReq
    uint64_t OffReq;                // request id at which HIGH goes off (fire request + 3, as the original)
    uint64_t LastSof;               // request id of the last SOF
    uint32_t LowMa[2], HighMa[2];   // currents CamX asked for (logged only; the chip has its own)
    uint32_t TriggerType;           // from command 2050 (logged only)
    uint8_t  Byte25;                // command 25 (stored, as the original obj+224)
    uint32_t Word26;                // command 26 (obj+192)
    uint32_t Counts[FL_CMD_SLOTS];
    uint32_t CslPackets, CslFire[4];   // CSL packets; FIRE opcodes 1..3
    uint32_t LastCslOp;             // device type << 24 | packet opcode
    uint32_t LastError;             // last error of a command other than 2051
    uint32_t CslStatus;             // result of the own parse of the last CSL packet (2051 itself always answers FL_OK since 0.2)
    uint8_t  Raw[4][128];           // CSL packets: the first three and the last one, first 128 bytes
    uint32_t RawLen[4];             // their InLen
    uint8_t  Cmd[4][32];            // command buffers of the last flash packet (descriptors 0..3) that could be read
    uint32_t CmdN;                  // how many of Cmd are valid
    uint8_t  Raw2050[64];           // last strobe configuration (command 2050), first 64 bytes
    uint32_t Raw2050Len;
    uint32_t CslAvail;              // 0.3: bytes readable at a CSL packet (>= InLen), set by the caller before each 2051; 0 = InLen.
                                    // CamX gives InLen 116 while the offset of descriptor 0 lies at 116..119 (the original reads it anyway)
    uint32_t CslOps[5];             // 0.3: CSL packets of the flash by opcode: 0 init, 1 set ops (FIRE), 2 non-realtime, 0x7f NOP, other
} FLASH_LOGIC;

// Resolves a command buffer handle of a CSL packet (the u64 at descriptor + 12) and an offset to a readable pointer of at
// least Need bytes, or NULL. In the driver: the handle points to a mapping whose u64 at +8 is the kernel address (as the original).
typedef const uint8_t* (*FL_RESOLVE)(void* Context, uint64_t Handle, uint32_t Offset, uint32_t Need);

void FlashLogicInit(FLASH_LOGIC* S);
// One call of the Qualcomm dispatch: Dispatch(obj, Cmd, In, InLen, Out, OutLen, Written). Returns the FL_* code.
int FlashLogicDispatch(FLASH_LOGIC* S, uint32_t Cmd, const void* In, uint32_t InLen, void* Out, uint32_t OutLen,
                       uint32_t* Written, FL_RESOLVE Resolve, void* Context);
