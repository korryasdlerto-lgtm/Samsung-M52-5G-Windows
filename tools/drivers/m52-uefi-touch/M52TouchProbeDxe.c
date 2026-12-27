/*
 * Stage 5d probe (runs in the menu: resident, timer driven) for the Galaxy M52 touch controller (Synaptics S3908) in UEFI. MIT.
 * Diagnostic only: powers the chip and talks to it with a SOFTWARE (bit-banged) I2C on GPIO52 (SDA) / GPIO53 (SCL).
 * It publishes no protocol and puts every touched GPIO back at the end.
 *
 * Why bit-bang (photos of stages 1-3c): the GENI engine at 0xA94000 has I2C firmware, but GENI_IF_DISABLE = 1
 * (FIFO interface disabled, GSI DMA only) and touching the FIFO path reset the phone. The TLMM registers are
 * safe to write, so the pins are driven directly. Open drain: "low" = output 0, "high" = input with pull-up.
 * Which of the two pins is SDA is not stated by the DTB: GPIO52=SDA, GPIO53=SCL is assumed (lane order of the
 * QUP engines), and the other order is tried if nothing answers.
 */
#include <Uefi.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/UefiBootServicesTableLib.h>

#define LOG(...)      DEBUG ((DEBUG_ERROR, __VA_ARGS__))

#define TLMM_BASE     0x0F100000U
#define TLMM_CFG(n)   (TLMM_BASE + 0x1000U * (n))
#define TLMM_IO(n)    (TLMM_CFG (n) + 4U)
#define CFG_OE        BIT9
#define CFG_PULL_UP   3U

#define TOUCH_ADDR    0x4BU
#define HALF_US       5U      /* about 100 kHz */

STATIC UINT32  mSda = 52, mScl = 53;

STATIC VOID
PinLow (IN UINT32 n)
{
  MmioWrite32 (TLMM_IO (n), 0);
  MmioWrite32 (TLMM_CFG (n), CFG_OE | CFG_PULL_UP);
}

STATIC VOID
PinRelease (IN UINT32 n)
{
  MmioWrite32 (TLMM_CFG (n), CFG_PULL_UP);
}

STATIC UINT32
PinRead (IN UINT32 n)
{
  return MmioRead32 (TLMM_IO (n)) & BIT0;
}

STATIC VOID
Half (VOID)
{
  gBS->Stall (HALF_US);
}

/* Release SCL and wait while the chip stretches the clock (up to about 5 ms). */
STATIC VOID
SclHigh (VOID)
{
  UINTN  i;

  PinRelease (mScl);
  for (i = 0; i < 1000 && PinRead (mScl) == 0; i++) {
    gBS->Stall (5);
  }

  Half ();
}

STATIC VOID
I2cStart (VOID)
{
  PinRelease (mSda);
  SclHigh ();
  PinLow (mSda);
  Half ();
  PinLow (mScl);
  Half ();
}

STATIC VOID
I2cStop (VOID)
{
  PinLow (mSda);
  Half ();
  SclHigh ();
  PinRelease (mSda);
  Half ();
}

/* Returns TRUE when the byte was acknowledged. */
STATIC BOOLEAN
I2cPut (IN UINT8 Byte)
{
  UINTN    i;
  BOOLEAN  Ack;

  for (i = 0; i < 8; i++) {
    if ((Byte & (0x80 >> i)) != 0) {
      PinRelease (mSda);
    } else {
      PinLow (mSda);
    }

    Half ();
    SclHigh ();
    PinLow (mScl);
  }

  PinRelease (mSda);
  Half ();
  SclHigh ();
  Ack = (PinRead (mSda) == 0);
  PinLow (mScl);
  Half ();
  return Ack;
}

STATIC UINT8
I2cGet (IN BOOLEAN Ack)
{
  UINTN  i;
  UINT8  Byte = 0;

  PinRelease (mSda);
  for (i = 0; i < 8; i++) {
    Half ();
    SclHigh ();
    Byte = (UINT8)((Byte << 1) | PinRead (mSda));
    PinLow (mScl);
  }

  if (Ack) {
    PinLow (mSda);
  } else {
    PinRelease (mSda);
  }

  Half ();
  SclHigh ();
  PinLow (mScl);
  PinRelease (mSda);
  return Byte;
}

STATIC BOOLEAN
I2cRead (OUT UINT8 *Buf, IN UINT32 Len)
{
  UINT32   i;
  BOOLEAN  Ack;

  I2cStart ();
  Ack = I2cPut ((TOUCH_ADDR << 1) | 1);
  if (Ack) {
    for (i = 0; i < Len; i++) {
      Buf[i] = I2cGet (i + 1 < Len);
    }
  }

  I2cStop ();
  return Ack;
}

STATIC BOOLEAN
I2cWrite (IN CONST UINT8 *Buf, IN UINT32 Len)
{
  UINT32   i;
  BOOLEAN  Ack;

  I2cStart ();
  Ack = I2cPut (TOUCH_ADDR << 1);
  for (i = 0; Ack && i < Len; i++) {
    Ack = I2cPut (Buf[i]);
  }

  I2cStop ();
  return Ack;
}

STATIC VOID
Dump (IN CONST CHAR8 *Name, IN BOOLEAN Ack, IN UINT8 *Buf, IN UINT32 Len)
{
  UINT32  i;

  LOG ("M52TOUCH5D %a ack=%u:", Name, Ack);
  for (i = 0; Ack && i < Len; i++) {
    LOG (" %02x", Buf[i]);
  }

  LOG ("\n");
}

/*
 * One command byte, then read answers until a non-idle message arrives (about 600 ms). The same order as the
 * Windows driver: 0x14 run app firmware, 0x20 app info, 0x27 rezero, 0x05 enable reports.
 */
STATIC VOID
TcmCommand (IN UINT8 Cmd)
{
  UINT8   Msg[48] = { 0 };
  UINT32  Try, i;
  BOOLEAN Ack;

  Ack = I2cWrite (&Cmd, 1);
  for (Try = 0; Try < 30; Try++) {
    gBS->Stall (20000);
    if (I2cRead (Msg, sizeof (Msg)) && Msg[0] == 0xA5 && Msg[1] != 0x00) {
      break;
    }
  }

  LOG ("M52TOUCH5D cmd=0x%02x wack=%u after=%u answer:", Cmd, Ack, Try);
  for (i = 0; i < 12; i++) {
    LOG (" %02x", Msg[i]);
  }

  LOG ("\n");
  if (Cmd == 0x20 && Msg[1] == 0x01) {
    LOG ("M52TOUCH5D app status=%u max_x=%u max_y=%u\n", Msg[6] | (Msg[7] << 8), Msg[36] | (Msg[37] << 8), Msg[38] | (Msg[39] << 8));
  }
}

STATIC VOID
GpioOut (IN UINT32 n, IN BOOLEAN High)
{
  MmioWrite32 (TLMM_IO (n), High ? 2 : 0);
  MmioWrite32 (TLMM_CFG (n), CFG_OE | (3U << 6));
}

STATIC UINT32     mPins[5] = { 105, 106, 52, 53, 81 };
STATIC UINT32     mSavedCfg[5], mSavedIo[5];
STATIC EFI_EVENT  mTimer;
STATIC BOOLEAN    mStarted;
STATIC UINT32     mN, mAcks, mMarked, mIrqLow, mEvents, mMoves, mOthers;

/* Runs once, right after the driver was loaded; the periodic poll keeps running in the menu. */
STATIC VOID
TouchStart (VOID)
{
  UINT8  Buf[32] = { 0 };
  UINTN  i;

  LOG ("M52TOUCH5D start in menu\n");
  for (i = 0; i < ARRAY_SIZE (mPins); i++) {
    mSavedCfg[i] = MmioRead32 (TLMM_CFG (mPins[i]));
    mSavedIo[i]  = MmioRead32 (TLMM_IO (mPins[i]));
  }

  PinRelease (52);
  PinRelease (53);
  PinRelease (81);
  GpioOut (106, TRUE);
  gBS->Stall (20000);
  GpioOut (105, FALSE);
  gBS->Stall (10000);
  GpioOut (105, TRUE);
  gBS->Stall (200000);
  mStarted = TRUE;

  Dump ("first read", I2cRead (Buf, 24), Buf, 24);
  TcmCommand (0x04);       /* soft reset, then the same sequence as the Windows driver */
  gBS->Stall (300000);
  Dump ("after reset", I2cRead (Buf, 24), Buf, 24);
  TcmCommand (0x14);
  TcmCommand (0x20);
  TcmCommand (0x27);
  gBS->Stall (200000);
  TcmCommand (0x05);
  LOG ("M52TOUCH5D TOUCH THE SCREEN NOW (any time while in the menu)\n");
}

/* Every 50 ms: read one message; print touch events, and a status line about every 10 s. */
STATIC VOID
TouchPoll (VOID)
{
  UINT8   Msg[4 + 16 * 3] = { 0 };
  UINT32  Len, i, X, Y, Action, Tid;

  mN++;
  mIrqLow += (PinRead (81) == 0) ? 1 : 0;
  if (I2cRead (Msg, sizeof (Msg))) {
    mAcks++;
    if (Msg[0] == 0xA5) {
      mMarked++;
      Len = (UINT32)Msg[2] | ((UINT32)Msg[3] << 8);
      if (Msg[1] == 0xC1) {
        for (i = 0; i + 16 <= Len && i + 20 <= sizeof (Msg); i += 16) {
          CONST UINT8  *E = &Msg[4 + i];

          Tid    = (E[0] >> 2) & 0xF;
          Action = (E[0] >> 6) & 3;
          X      = ((UINT32)E[1] << 4) | (E[3] >> 4);
          Y      = ((UINT32)E[2] << 4) | (E[3] & 0xF);
          mEvents++;
          if (Action == 1 || Action == 3 || (Action == 2 && (mMoves++ % 10) == 0)) {
            LOG ("M52TOUCH5D f=%u %a x=%u y=%u\n", Tid, Action == 1 ? "DOWN" : (Action == 3 ? "UP" : "move"), X, Y);
          }
        }
      } else if (Msg[1] != 0x00 && mOthers++ < 8) {
        LOG ("M52TOUCH5D msg code=0x%02x %02x %02x %02x %02x\n", Msg[1], Msg[4], Msg[5], Msg[6], Msg[7]);
      }
    }
  }

  if ((mN % 200) == 0) {
    LOG ("M52TOUCH5D n=%u ack=%u a5=%u irqlow=%u ev=%u\n", mN, mAcks, mMarked, mIrqLow, mEvents);
  }
}

STATIC VOID
EFIAPI
OnTimer (IN EFI_EVENT Event, IN VOID *Context)
{
  if (!mStarted) {
    TouchStart ();
    gBS->SetTimer (mTimer, TimerPeriodic, 500000);   /* 50 ms in 100 ns units */
  } else {
    TouchPoll ();
  }
}

/* Before the OS takes over: put the pins back as they were found. */
STATIC VOID
EFIAPI
OnExitBootServices (IN EFI_EVENT Event, IN VOID *Context)
{
  UINTN  i;

  if (mStarted) {
    for (i = 0; i < ARRAY_SIZE (mPins); i++) {
      MmioWrite32 (TLMM_IO (mPins[i]), mSavedIo[i]);
      MmioWrite32 (TLMM_CFG (mPins[i]), mSavedCfg[i]);
    }
  }
}

EFI_STATUS
EFIAPI
M52TouchProbeEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_EVENT   Exit;
  EFI_STATUS  Status;

  Status = gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, OnTimer, NULL, &mTimer);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  gBS->CreateEvent (EVT_SIGNAL_EXIT_BOOT_SERVICES, TPL_NOTIFY, OnExitBootServices, NULL, &Exit);
  gBS->SetTimer (mTimer, TimerRelative, 1000000);    /* 0.1 s: no waiting, polling continues in the menu */
  LOG ("M52TOUCH5D loaded\n");
  return EFI_SUCCESS;                                 /* stay resident */
}
