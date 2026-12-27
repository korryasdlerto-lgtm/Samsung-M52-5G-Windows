/*
 * Stage 3c probe for the Galaxy M52 touch controller (Synaptics S3908) in UEFI. MIT.
 * Diagnostic only: powers the chip, drives I2C13 (QUP GENI SE at 0xA94000) in FIFO mode and prints what it reads.
 * It publishes no protocol.
 * Stage 1 result (photo, 2026-12-03): engine firmware is I2C (fw_rev 0x303) and clocked, but GPIO52/53 were plain
 * GPIOs with pull-down, so nothing was transferred. Stage 2 muxes them to function 1 (QUP, to be confirmed) with
 * pull-up and puts every touched register back at the end, so that Windows finds the hardware as before.
 *
 * Board facts: stock DTB (i2c@a94000, touchscreen@4b, SDA/SCL = GPIO52/53, IRQ GPIO81) and the working
 * Windows driver m52tcm (AVDD = GPIO106 active high, reset = GPIO105 active low, TouchComm marker 0xA5).
 * GENI register layout as used by the Linux i2c-qcom-geni driver.
 */
#include <Uefi.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/UefiBootServicesTableLib.h>

/* DEBUG, not Print: the driver runs before the console is connected; a debug build draws the log on screen. */
#define LOG(...)            DEBUG ((DEBUG_ERROR, __VA_ARGS__))

#define STEP(Name)          do { LOG ("M52TOUCH3 step: " Name "\n"); gBS->Stall (3000000); } while (0)

#define TLMM_BASE           0x0F100000U
#define TLMM_CFG(n)         (TLMM_BASE + 0x1000U * (n))
#define TLMM_IO(n)          (TLMM_CFG (n) + 4U)

#define SE_BASE             0x00A94000U
#define GENI_STATUS         0x040
#define GENI_SER_M_CLK_CFG  0x048
#define GENI_FW_REVISION    0x068
#define GENI_CLK_SEL        0x07C
#define GENI_DMA_MODE_EN    0x258
#define I2C_TX_TRANS_LEN    0x26C
#define I2C_RX_TRANS_LEN    0x270
#define I2C_SCL_COUNTERS    0x278
#define GENI_M_CMD0         0x600
#define GENI_M_CMD_CTRL     0x604
#define GENI_M_IRQ_STATUS   0x610
#define GENI_M_IRQ_EN       0x614
#define GENI_M_IRQ_CLEAR    0x618
#define GENI_TX_FIFO        0x700
#define GENI_RX_FIFO        0x780
#define GENI_RX_FIFO_STATUS 0x804
#define GENI_TX_WATERMARK   0x80C

#define M_CMD_DONE          BIT0
#define M_ERRORS            (BIT1 | BIT2 | BIT3 | BIT4 | BIT5 | BIT10 | BIT12 | BIT13)  /* overrun..abort, NACK, bus, arbitration */
#define M_CMD_ABORT         BIT1

#define OP_I2C_WRITE        1U
#define OP_I2C_READ         2U
#define TOUCH_ADDR          0x4BU

STATIC BOOLEAN  mTrace = TRUE;

#define TSTEP(Name)         do { if (mTrace) { STEP (Name); } } while (0)

STATIC VOID
SeAbort (VOID)
{
  UINTN  i;

  MmioWrite32 (SE_BASE + GENI_M_CMD_CTRL, M_CMD_ABORT);
  for (i = 0; i < 1000 && (MmioRead32 (SE_BASE + GENI_STATUS) & BIT0) != 0; i++) {
    gBS->Stall (10);
  }

  MmioWrite32 (SE_BASE + GENI_M_IRQ_CLEAR, 0xFFFFFFFF);
}

/* One I2C transfer with STOP. Returns the raw M_IRQ status; success = M_CMD_DONE and no error bit. */
STATIC UINT32
I2cXfer (
  IN     BOOLEAN  Read,
  IN OUT UINT8    *Buf,
  IN     UINT32   Len
  )
{
  UINT32  Irq = 0, Done = 0, Word, Words, n;
  UINTN   Poll;

  TSTEP ("xfer: write DMA_MODE_EN=0");
  MmioWrite32 (SE_BASE + GENI_DMA_MODE_EN, 0);
  TSTEP ("xfer: clear irq");
  MmioWrite32 (SE_BASE + GENI_M_IRQ_CLEAR, 0xFFFFFFFF);
  TSTEP ("xfer: write length");
  MmioWrite32 (SE_BASE + (Read ? I2C_RX_TRANS_LEN : I2C_TX_TRANS_LEN), Len);
  TSTEP ("xfer: write M_CMD0");
  MmioWrite32 (SE_BASE + GENI_M_CMD0, ((Read ? OP_I2C_READ : OP_I2C_WRITE) << 27) | (TOUCH_ADDR << 9));
  if (!Read) {
    MmioWrite32 (SE_BASE + GENI_TX_WATERMARK, 1);
  }

  TSTEP ("xfer: read irq status");
  Irq = MmioRead32 (SE_BASE + GENI_M_IRQ_STATUS);
  if (mTrace) {
    LOG ("M52TOUCH3 irq=0x%x\n", Irq);
  }

  TSTEP ("xfer: read rx fifo status");
  Words = MmioRead32 (SE_BASE + GENI_RX_FIFO_STATUS);
  if (mTrace) {
    LOG ("M52TOUCH3 rx_status=0x%x\n", Words);
  }

  TSTEP ("xfer: poll");
  mTrace = FALSE;

  for (Poll = 0; Poll < 20000; Poll++) {
    Irq = MmioRead32 (SE_BASE + GENI_M_IRQ_STATUS);
    if (!Read) {
      if (((Irq & BIT30) != 0) && (Done < Len)) {
        for (Word = 0, n = 0; n < 4 && Done < Len; n++, Done++) {
          Word |= (UINT32)Buf[Done] << (8 * n);
        }

        MmioWrite32 (SE_BASE + GENI_TX_FIFO, Word);
        if (Done == Len) {
          MmioWrite32 (SE_BASE + GENI_TX_WATERMARK, 0);
        }
      }
    } else {
      Words = MmioRead32 (SE_BASE + GENI_RX_FIFO_STATUS) & 0x01FFFFFF;
      while (Words-- != 0) {
        Word = MmioRead32 (SE_BASE + GENI_RX_FIFO);
        for (n = 0; n < 4 && Done < Len; n++, Done++) {
          Buf[Done] = (UINT8)(Word >> (8 * n));
        }
      }
    }

    MmioWrite32 (SE_BASE + GENI_M_IRQ_CLEAR, Irq);
    if ((Irq & (M_CMD_DONE | M_ERRORS)) != 0) {
      break;
    }

    gBS->Stall (50);
  }

  if (((Irq & M_CMD_DONE) == 0) || ((Irq & M_ERRORS) != 0)) {
    SeAbort ();
  }

  return Irq;
}

STATIC VOID
GpioShow (IN UINT32 n)
{
  LOG ("M52TOUCH gpio%u cfg=0x%x io=0x%x\n", n, MmioRead32 (TLMM_CFG (n)), MmioRead32 (TLMM_IO (n)));
}

STATIC VOID
GpioOut (IN UINT32 n, IN BOOLEAN High)
{
  MmioWrite32 (TLMM_IO (n), High ? 2 : 0);
  /* function 0 (gpio), 8 mA, no pull, output enable */
  MmioWrite32 (TLMM_CFG (n), BIT9 | (3U << 6));
}

STATIC VOID
Dump (IN CONST CHAR8 *Name, IN UINT32 Irq, IN UINT8 *Buf, IN UINT32 Len)
{
  UINT32  i;

  LOG ("M52TOUCH %a irq=0x%x:", Name, Irq);
  for (i = 0; i < Len; i++) {
    LOG (" %02x", Buf[i]);
  }

  LOG ("\n");
}

EFI_STATUS
EFIAPI
M52TouchProbeEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  UINT8   Buf[32] = { 0 };
  UINT8   Identify[3] = { 0x02, 0x00, 0x00 };
  UINT32  Irq, Rev, SavedDma, SavedClk, SavedClkSel, SavedScl, Try, IfDis, SavedCfg[4], SavedIo[4];
  UINT32  Pins[4] = { 105, 106, 52, 53 };  /* restored in this order: reset, power, bus */
  UINTN   i;

  LOG ("M52TOUCH3 probe start\n");
  for (i = 0; i < ARRAY_SIZE (Pins); i++) {
    SavedCfg[i] = MmioRead32 (TLMM_CFG (Pins[i]));
    SavedIo[i]  = MmioRead32 (TLMM_IO (Pins[i]));
  }

  SavedDma    = MmioRead32 (SE_BASE + GENI_DMA_MODE_EN);
  SavedClk    = MmioRead32 (SE_BASE + GENI_SER_M_CLK_CFG);
  SavedClkSel = MmioRead32 (SE_BASE + GENI_CLK_SEL);
  SavedScl    = MmioRead32 (SE_BASE + I2C_SCL_COUNTERS);


  /* function 1, pull-up, 2 mA, no GPIO output */
  MmioWrite32 (TLMM_CFG (52), (1U << 2) | 3U);
  MmioWrite32 (TLMM_CFG (53), (1U << 2) | 3U);
  gBS->Stall (1000);
  GpioShow (52);
  GpioShow (53);

  /* AVDD on, reset low 10 ms, reset high, wait 150 ms (same order as the Windows driver). */
  GpioOut (106, TRUE);
  gBS->Stall (20000);
  GpioOut (105, FALSE);
  gBS->Stall (10000);
  GpioOut (105, TRUE);
  gBS->Stall (150000);
  GpioShow (81);
  GpioShow (52);
  GpioShow (53);

  Rev = MmioRead32 (SE_BASE + GENI_FW_REVISION);
  LOG ("M52TOUCH3 fw_rev=0x%x clk=0x%x dma=0x%x\n", Rev, MmioRead32 (SE_BASE + GENI_SER_M_CLK_CFG), SavedDma);
  LOG ("M52TOUCH3 scl=0x%x gran=0x%x\n", MmioRead32 (SE_BASE + I2C_SCL_COUNTERS), MmioRead32 (SE_BASE + 0x254));
  LOG ("M52TOUCH3 txpack=0x%x 0x%x\n", MmioRead32 (SE_BASE + 0x260), MmioRead32 (SE_BASE + 0x264));
  LOG ("M52TOUCH3 rxpack=0x%x 0x%x\n", MmioRead32 (SE_BASE + 0x284), MmioRead32 (SE_BASE + 0x288));

  /* Read only: is the FIFO interface usable at all? Bit 0 of GENI_IF_DISABLE (0x64) = FIFO disabled. */
  STEP ("read IF_DISABLE 0x64");
  IfDis = MmioRead32 (SE_BASE + 0x064);
  LOG ("M52TOUCH3 if_disable=0x%x\n", IfDis);
  STEP ("read GSI and IRQ enables");
  LOG ("M52TOUCH3 gsi_evt=0x%x irq_en=0x%x m_irq_en=0x%x\n", MmioRead32 (SE_BASE + 0xE18), MmioRead32 (SE_BASE + 0xE1C), MmioRead32 (SE_BASE + GENI_M_IRQ_EN));
  if ((IfDis & BIT0) != 0) {
    LOG ("M52TOUCH3 FIFO interface is disabled: no transfer is started\n");
  }

  if ((((Rev >> 8) & 0xFF) == 3) && ((IfDis & BIT0) == 0)) {
    /*
     * Stage 3 rebooted right after the pin mux, with the clock writes done first. So: set the timing only now,
     * announce every write and wait, so that the last line on the screen names the write that resets the phone.
     * CLK_SEL is not written (it already reads 0). 100 kHz from a 19.2 MHz source (assumed): div 7, 10/11/26.
     */
    LOG ("M52TOUCH3 before: clk=0x%x clk_sel=0x%x scl=0x%x\n", SavedClk, SavedClkSel, SavedScl);
    STEP ("write SCL counters");
    MmioWrite32 (SE_BASE + I2C_SCL_COUNTERS, (10U << 20) | (11U << 10) | 26U);
    STEP ("write clock divider");
    MmioWrite32 (SE_BASE + GENI_SER_M_CLK_CFG, (7U << 4) | BIT0);
    STEP ("start transfers");

    for (Try = 0; Try < 3; Try++) {
      Irq = I2cXfer (TRUE, Buf, 8);
      Dump ("read", Irq, Buf, 8);
      gBS->Stall (50000);
    }

    Irq = I2cXfer (FALSE, Identify, sizeof (Identify));
    LOG ("M52TOUCH3 identify write irq=0x%x\n", Irq);
    gBS->Stall (50000);
    Irq = I2cXfer (TRUE, Buf, 24);
    Dump ("identify", Irq, Buf, 24);
  }

  /* Put everything back as it was found. */
  MmioWrite32 (SE_BASE + GENI_TX_WATERMARK, 0);
  MmioWrite32 (SE_BASE + GENI_M_IRQ_CLEAR, 0xFFFFFFFF);
  MmioWrite32 (SE_BASE + GENI_DMA_MODE_EN, SavedDma);
  MmioWrite32 (SE_BASE + I2C_SCL_COUNTERS, SavedScl);
  MmioWrite32 (SE_BASE + GENI_SER_M_CLK_CFG, SavedClk);
  for (i = 0; i < ARRAY_SIZE (Pins); i++) {
    MmioWrite32 (TLMM_IO (Pins[i]), SavedIo[i]);
    MmioWrite32 (TLMM_CFG (Pins[i]), SavedCfg[i]);
  }

  LOG ("M52TOUCH3 registers restored\n");
  LOG ("M52TOUCH probe end, take a photo\n");
  gBS->Stall (15000000);
  return EFI_ABORTED;  /* unload: nothing stays resident */
}
