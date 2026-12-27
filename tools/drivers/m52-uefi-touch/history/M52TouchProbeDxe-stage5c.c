/*
 * Stage 5c probe for the Galaxy M52 touch controller (Synaptics S3908) in UEFI. MIT.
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

  LOG ("M52TOUCH5C %a ack=%u:", Name, Ack);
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

  LOG ("M52TOUCH5C cmd=0x%02x wack=%u after=%u answer:", Cmd, Ack, Try);
  for (i = 0; i < 12; i++) {
    LOG (" %02x", Msg[i]);
  }

  LOG ("\n");
  if (Cmd == 0x20 && Msg[1] == 0x01) {
    LOG ("M52TOUCH5C app status=%u max_x=%u max_y=%u\n", Msg[6] | (Msg[7] << 8), Msg[36] | (Msg[37] << 8), Msg[38] | (Msg[39] << 8));
  }
}

/*
 * Stage 5 printed nothing: it trusted GPIO81 (which had a pull-down) and stayed silent on bad reads. Stage 5b reads
 * every 20 ms regardless of the interrupt and reports once per 150 reads (a few seconds): IRQ level, how many reads
 * were acknowledged or not, how many had the 0xA5 marker, and the first bytes of the last answer.
 * Report 0xC1 = events of 16 bytes: b0 tid[5:2] action[7:6] (1 press, 2 move, 3 release),
 * x = b1<<4 | b3>>4, y = b2<<4 | b3&0xF.
 */
STATIC VOID
TouchLoop (VOID)
{
  UINT8   Msg[4 + 16 * 3] = { 0 };
  UINT32  Len, i, X, Y, Action, Tid, Moves = 0, Events = 0, Acks = 0, Naks = 0, Marked = 0, IrqLow = 0, N;

  LOG ("M52TOUCH5C TOUCH THE SCREEN NOW: corners, then the centre\n");
  for (N = 1; N <= 1200; N++) {
    IrqLow += (PinRead (81) == 0) ? 1 : 0;
    if (!I2cRead (Msg, sizeof (Msg))) {
      Naks++;
    } else {
      Acks++;
      if (Msg[0] == 0xA5) {
        Marked++;
        Len = (UINT32)Msg[2] | ((UINT32)Msg[3] << 8);
        if (Msg[1] == 0xC1) {
          for (i = 0; i + 16 <= Len && i + 20 <= sizeof (Msg); i += 16) {
            CONST UINT8  *E = &Msg[4 + i];

            Tid    = (E[0] >> 2) & 0xF;
            Action = (E[0] >> 6) & 3;
            X      = ((UINT32)E[1] << 4) | (E[3] >> 4);
            Y      = ((UINT32)E[2] << 4) | (E[3] & 0xF);
            Events++;
            if (Action == 1 || Action == 3 || (Action == 2 && (Moves++ % 10) == 0)) {
              LOG ("M52TOUCH5C f=%u %a x=%u y=%u\n", Tid, Action == 1 ? "DOWN" : (Action == 3 ? "UP" : "move"), X, Y);
            }
          }
        }
      }
    }

    if ((N % 150) == 0) {
      LOG ("M52TOUCH5C n=%u ack=%u nak=%u a5=%u irqlow=%u ev=%u last:", N, Acks, Naks, Marked, IrqLow, Events);
      for (i = 0; i < 10; i++) {
        LOG (" %02x", Msg[i]);
      }

      LOG ("\n");
    }

    gBS->Stall (20000);
  }

  LOG ("M52TOUCH5C loop end, events=%u\n", Events);
}

STATIC VOID
GpioOut (IN UINT32 n, IN BOOLEAN High)
{
  MmioWrite32 (TLMM_IO (n), High ? 2 : 0);
  MmioWrite32 (TLMM_CFG (n), CFG_OE | (3U << 6));
}

EFI_STATUS
EFIAPI
M52TouchProbeEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  UINT32        Pins[5] = { 105, 106, 52, 53, 81 };
  UINT32        SavedCfg[5], SavedIo[5];
  UINT8         Buf[32] = { 0 };
  CONST UINT8   Identify[3] = { 0x02, 0x00, 0x00 };
  UINTN         i, Order;
  BOOLEAN       Ack, Found = FALSE;

  LOG ("M52TOUCH5C probe start (software I2C)\n");
  for (i = 0; i < ARRAY_SIZE (Pins); i++) {
    SavedCfg[i] = MmioRead32 (TLMM_CFG (Pins[i]));
    SavedIo[i]  = MmioRead32 (TLMM_IO (Pins[i]));
  }

  PinRelease (52);
  PinRelease (53);
  PinRelease (81);   /* input with pull-up: the interrupt is active low */

  /* AVDD on, reset low 10 ms, reset high, wait 150 ms (same order as the Windows driver). */
  GpioOut (106, TRUE);
  gBS->Stall (20000);
  GpioOut (105, FALSE);
  gBS->Stall (10000);
  GpioOut (105, TRUE);
  gBS->Stall (150000);
  LOG ("M52TOUCH5C power done, idle gpio52=%u gpio53=%u irq81=%u\n", PinRead (52), PinRead (53), PinRead (81));

  for (Order = 0; Order < 2 && !Found; Order++) {
    mSda = (Order == 0) ? 52 : 53;
    mScl = (Order == 0) ? 53 : 52;
    LOG ("M52TOUCH5C try SDA=gpio%u SCL=gpio%u\n", mSda, mScl);
    for (i = 0; i < 3; i++) {
      Ack = I2cRead (Buf, 8);
      Dump ("read", Ack, Buf, 8);
      Found = Found || Ack;
      gBS->Stall (50000);
    }
  }

  if (Found) {
    Ack = I2cWrite (Identify, sizeof (Identify));
    LOG ("M52TOUCH5C identify write ack=%u\n", Ack);
    gBS->Stall (50000);
    Ack = I2cRead (Buf, 32);
    Dump ("identify", Ack, Buf, 32);
    TcmCommand (0x14);
    TcmCommand (0x20);
    TcmCommand (0x27);
    TcmCommand (0x05);
    TouchLoop ();
  }

  for (i = 0; i < ARRAY_SIZE (Pins); i++) {
    MmioWrite32 (TLMM_IO (Pins[i]), SavedIo[i]);
    MmioWrite32 (TLMM_CFG (Pins[i]), SavedCfg[i]);
  }

  LOG ("M52TOUCH5C pins restored\n");
  LOG ("M52TOUCH5C probe end, take a photo\n");
  gBS->Stall (15000000);
  return EFI_ABORTED;
}
