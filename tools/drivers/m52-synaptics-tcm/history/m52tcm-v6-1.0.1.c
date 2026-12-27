/*
 * m52tcm - Windows (ARM64) touch driver for the Synaptics S3908 (TouchComm, I2C)
 * found in the Samsung Galaxy M52 5G (m52xq).
 *
 * KMDF function driver: talks to the controller over SPB (I2C) + GPIO interrupt
 * and exposes a HID multi-touch screen through the Virtual HID Framework (VHF).
 *
 * Protocol knowledge (facts about the device interface, written from scratch):
 *   - Every message from the chip starts with a 4-byte header:
 *       0xA5, code, length (u16 little endian), followed by <length> bytes.
 *   - Commands are written as a single byte (no payload commands only are used here).
 *   - Init: write 0x14 (run application firmware), chip answers with an IDENTIFY
 *     report (code 0x10) whose byte 5 is the mode (1 = application).
 *     Then poll 0x20 (get application info) until status (u16 @6) is not 1 or 2.
 *     max_x is u16 @36, max_y is u16 @38 of that response.
 *     Then write 0x05 (enable reports). Touch reports arrive with code 0x11.
 *   - Touch report payload (after the header): 1 byte frame rate, then 11-byte points:
 *       u8 unknown, u8 buttons, u32 (idx:4 class:4 x:12 y:12), u8 z, u8 wx, u8 wy, u8 tx, u8 rx
 *     This layout was reverse engineered by others on a different firmware (OnePlus 8T)
 *     and is NOT verified on the M52: the raw bytes are printed to the debugger
 *     (DbgPrint, see M52TCM_DUMP_RAW) so the layout can be corrected from real data.
 *
 * License: MIT (see repository LICENSE).
 */

#include <ntddk.h>
#include <wdf.h>
#define RESHUB_USE_HELPER_ROUTINES      /* without it reshub.h does not declare RESOURCE_HUB_CREATE_PATH_FROM_ID */
#include <reshub.h>
#include <vhf.h>

/* Always visible in WinDbg (error level), no need for ed nt!Kd_DEFAULT_Mask. */
#define DbgPrint(...) DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, __VA_ARGS__)

#define M52TCM_POOL_TAG 'mT25'
#define M52_MIN(a, b) ((a) < (b) ? (a) : (b))

/* Print raw touch reports to the kernel debugger. Set to 0 when the layout is confirmed. */
#define M52TCM_DUMP_RAW 1

#define TCM_MARKER              0xA5
#define TCM_CMD_RUN_APP_FW      0x14
#define TCM_CMD_GET_APP_INFO    0x20
#define TCM_CMD_ENABLE_REPORT   0x05
#define TCM_CMD_DISABLE_REPORT  0x06

#define TCM_CMD_REZERO          0x27

#define TCM_REPORT_IDLE         0x00
#define TCM_REPORT_OK           0x01
#define TCM_REPORT_IDENTIFY     0x10
#define TCM_REPORT_TOUCH        0x11
#define TCM_REPORT_SEC_COORD    0xC1     /* Samsung per-finger coordinate events, 16 bytes each */
#define SEC_EVENT_SIZE          16

#define TCM_RX_SIZE             256
#define TCM_HDR_SIZE            4
#define TCM_POINT_SIZE          11
#define TCM_MAX_CONTACTS        10
#define HID_LOGICAL_MAX         4095
#define HID_REPORT_ID_TOUCH     1
#define HID_REPORT_ID_MAXCNT    2

#pragma pack(push, 1)
typedef struct _HID_CONTACT {
    UCHAR Tip;          /* bit0 = tip switch, other bits padding */
    UCHAR ContactId;
    USHORT X;
    USHORT Y;
} HID_CONTACT;

typedef struct _HID_TOUCH_REPORT {
    UCHAR ReportId;
    HID_CONTACT Contact[TCM_MAX_CONTACTS];
    USHORT ScanTime;
    UCHAR ContactCount;
} HID_TOUCH_REPORT;
#pragma pack(pop)

/* HID report descriptor: touch screen, 10 contacts (tip, id, x, y), scan time, contact count,
 * feature report with the maximum contact count. Physical size 69.9 x 155.3 mm (0.01 cm units). */
#define FINGER_DESC \
    0x09, 0x22,             /* Usage (Finger) */ \
    0xA1, 0x02,             /* Collection (Logical) */ \
    0x09, 0x42,             /*   Usage (Tip Switch) */ \
    0x15, 0x00, 0x25, 0x01, /*   Logical 0..1 */ \
    0x75, 0x01, 0x95, 0x01, 0x81, 0x02, \
    0x75, 0x07, 0x95, 0x01, 0x81, 0x03, /* padding */ \
    0x09, 0x51,             /*   Usage (Contact Identifier) */ \
    0x75, 0x08, 0x95, 0x01, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x81, 0x02, \
    0x05, 0x01,             /*   Usage Page (Generic Desktop) */ \
    0x09, 0x30,             /*   Usage (X) */ \
    0x55, 0x0E, 0x65, 0x11, 0x35, 0x00, 0x46, 0xBB, 0x02, \
    0x15, 0x00, 0x26, 0xFF, 0x0F, 0x75, 0x10, 0x95, 0x01, 0x81, 0x02, \
    0x09, 0x31,             /*   Usage (Y) */ \
    0x46, 0x11, 0x06, \
    0x81, 0x02, \
    0x05, 0x0D,             /*   Usage Page (Digitizer) */ \
    0xC0                    /* End Collection */

static const UCHAR g_HidDescriptor[] = {
    0x05, 0x0D,             /* Usage Page (Digitizer) */
    0x09, 0x04,             /* Usage (Touch Screen) */
    0xA1, 0x01,             /* Collection (Application) */
    0x85, HID_REPORT_ID_TOUCH,
    FINGER_DESC, FINGER_DESC, FINGER_DESC, FINGER_DESC, FINGER_DESC,
    FINGER_DESC, FINGER_DESC, FINGER_DESC, FINGER_DESC, FINGER_DESC,
    0x05, 0x0D,
    0x09, 0x56,             /* Usage (Scan Time) */
    0x55, 0x0C, 0x66, 0x01, 0x10,
    0x47, 0xFF, 0xFF, 0x00, 0x00,
    0x15, 0x00, 0x27, 0xFF, 0xFF, 0x00, 0x00,
    0x75, 0x10, 0x95, 0x01, 0x81, 0x02,
    0x09, 0x54,             /* Usage (Contact Count) */
    0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02,
    0x85, HID_REPORT_ID_MAXCNT,
    0x09, 0x55,             /* Usage (Contact Count Maximum) */
    0x25, 0x0A, 0x75, 0x08, 0x95, 0x01, 0xB1, 0x02,
    0xC0
};

typedef struct _DEVICE_CONTEXT {
    WDFDEVICE   Device;
    WDFIOTARGET I2cTarget;
    LARGE_INTEGER I2cConnectionId;
    WDFINTERRUPT Interrupt;
    VHFHANDLE   Vhf;
    BOOLEAN     VhfStarted;
    BOOLEAN     ReportsEnabled;

    /* command/response handshake used during init */
    KEVENT      ResponseEvent;
    volatile LONG Waiting;
    UCHAR       Response[TCM_RX_SIZE];
    ULONG       ResponseLen;

    UCHAR       Rx[TCM_RX_SIZE];

    USHORT      MaxX;
    USHORT      MaxY;

    /* contact tracking (so releases can be reported) */
    USHORT      PrevMask;               /* bit per contact id 0..15 */
    USHORT      LastX[16];
    USHORT      LastY[16];
    USHORT      ScanTime;

    WDFTIMER    PollTimer;                  /* fallback: read the bus ourselves while no interrupt has ever fired */
    volatile LONG IsrCount;
    volatile LONG MsgLogged;                /* how many unusual messages were printed so far */
} DEVICE_CONTEXT, *PDEVICE_CONTEXT;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEVICE_CONTEXT, GetDeviceContext)

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD EvtDeviceAdd;
EVT_WDF_DEVICE_PREPARE_HARDWARE EvtPrepareHardware;
EVT_WDF_DEVICE_RELEASE_HARDWARE EvtReleaseHardware;
EVT_WDF_DEVICE_D0_ENTRY_POST_INTERRUPTS_ENABLED EvtD0EntryPostInterruptsEnabled;
EVT_WDF_DEVICE_D0_EXIT_PRE_INTERRUPTS_DISABLED EvtD0ExitPreInterruptsDisabled;
EVT_WDF_INTERRUPT_ISR EvtInterruptIsr;
EVT_WDF_TIMER EvtPollTimer;
EVT_VHF_ASYNC_OPERATION EvtVhfGetFeature;
EVT_WDF_OBJECT_CONTEXT_CLEANUP EvtDeviceCleanup;

/* ---------------------------------------------------------------- TLMM GPIO (touch power and reset) */

/* Board facts (mainline DTB of the M52, touchscreen@4b): vcc = regulator "tsp_avdd", enable GPIO 106 (active high);
 * reset GPIO 105 (active low); vdd = LDO7_C (switched by ACPI/PEP); IRQ GPIO 81. ACPI of the A52s-derived UEFI does not
 * know GPIO 105/106, so the driver drives them itself through the TLMM registers (SM7325 TLMM @ 0x0F100000,
 * 0x1000 bytes per GPIO: +0 CFG (func [5:2], drive [8:6], OE bit 9, pull [1:0]), +4 IN_OUT (in bit0, out bit1)). */
#define TLMM_PHYS_BASE   0x0F100000ULL
#define TLMM_GPIO_STRIDE 0x1000
#define TLMM_GPIO_AVDD   106
#define TLMM_GPIO_RESET  105
#define TLMM_GPIO_IRQ    81

static VOID TlmmDump(ULONG gpio, PCSTR tag)
{
    PHYSICAL_ADDRESS pa;
    volatile ULONG *r;

    pa.QuadPart = TLMM_PHYS_BASE + (ULONGLONG)gpio * TLMM_GPIO_STRIDE;
    r = (volatile ULONG *)MmMapIoSpaceEx(pa, TLMM_GPIO_STRIDE, PAGE_READWRITE | PAGE_NOCACHE);
    if (r == NULL) {
        DbgPrint("m52tcm: tlmm gpio %lu: map failed\n", gpio);
        return;
    }
    DbgPrint("m52tcm: tlmm gpio %lu %s: cfg 0x%08x io 0x%08x\n", gpio, tag,
             READ_REGISTER_ULONG((volatile ULONG *)&r[0]), READ_REGISTER_ULONG((volatile ULONG *)&r[1]));
    MmUnmapIoSpace((PVOID)r, TLMM_GPIO_STRIDE);
}

/* drive a GPIO as push-pull output at the given level */
static VOID TlmmOut(ULONG gpio, ULONG level)
{
    PHYSICAL_ADDRESS pa;
    volatile ULONG *r;
    ULONG cfg;

    pa.QuadPart = TLMM_PHYS_BASE + (ULONGLONG)gpio * TLMM_GPIO_STRIDE;
    r = (volatile ULONG *)MmMapIoSpaceEx(pa, TLMM_GPIO_STRIDE, PAGE_READWRITE | PAGE_NOCACHE);
    if (r == NULL) {
        DbgPrint("m52tcm: tlmm gpio %lu: map failed\n", gpio);
        return;
    }
    cfg = READ_REGISTER_ULONG((volatile ULONG *)&r[0]);
    WRITE_REGISTER_ULONG((volatile ULONG *)&r[1], level ? 2UL : 0UL);          /* output value first */
    cfg &= ~(0xFUL << 2);                                                       /* func_sel = 0 (GPIO) */
    if (((cfg >> 6) & 7) == 0) {
        cfg |= (2UL << 6);                                                      /* drive strength 6 mA if it was 2 mA */
    }
    cfg |= (1UL << 9);                                                          /* output enable */
    WRITE_REGISTER_ULONG((volatile ULONG *)&r[0], cfg);
    DbgPrint("m52tcm: tlmm gpio %lu -> %lu: cfg 0x%08x io 0x%08x\n", gpio, level,
             READ_REGISTER_ULONG((volatile ULONG *)&r[0]), READ_REGISTER_ULONG((volatile ULONG *)&r[1]));
    MmUnmapIoSpace((PVOID)r, TLMM_GPIO_STRIDE);
}

static VOID DelayMs(ULONG ms)
{
    LARGE_INTEGER d;
    d.QuadPart = -(LONGLONG)ms * 10000;
    KeDelayExecutionThread(KernelMode, FALSE, &d);
}

/* power-up sequence of the reference Linux driver: supplies on, reset asserted 10 ms, released, 80 ms to boot */
static VOID TouchPowerSequence(VOID)
{
    TlmmDump(TLMM_GPIO_IRQ, "irq (before)");
    TlmmDump(TLMM_GPIO_RESET, "reset (before)");
    TlmmDump(TLMM_GPIO_AVDD, "avdd (before)");
    TlmmOut(TLMM_GPIO_AVDD, 1);        /* tsp_avdd on */
    DelayMs(20);
    TlmmOut(TLMM_GPIO_RESET, 0);       /* reset asserted (active low) */
    DelayMs(10);
    TlmmOut(TLMM_GPIO_RESET, 1);       /* reset released */
    DelayMs(150);
}

/* the reference Linux driver reports that the first transfer after power-on is often NAKed and that only a REAL power cycle
 * (supplies off, reset, supplies on) recovers; so: avdd off, reset low, wait, then the normal sequence again */
static VOID TouchPowerCycle(VOID)
{
    TlmmOut(TLMM_GPIO_RESET, 0);
    TlmmOut(TLMM_GPIO_AVDD, 0);
    DelayMs(100);
    TlmmOut(TLMM_GPIO_AVDD, 1);
    DelayMs(20);
    TlmmOut(TLMM_GPIO_RESET, 1);
    DelayMs(150);
}

/* ---------------------------------------------------------------- I2C helpers */

static NTSTATUS TcmWriteCmd(PDEVICE_CONTEXT ctx, UCHAR cmd)
{
    WDF_MEMORY_DESCRIPTOR md;
    WDF_REQUEST_SEND_OPTIONS opts;
    UCHAR buf[1];
    ULONG_PTR bytes = 0;

    buf[0] = cmd;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&md, buf, sizeof(buf));
    WDF_REQUEST_SEND_OPTIONS_INIT(&opts, 0);
    opts.Flags = WDF_REQUEST_SEND_OPTION_TIMEOUT;
    opts.Timeout = WDF_REL_TIMEOUT_IN_MS(500);
    return WdfIoTargetSendWriteSynchronously(ctx->I2cTarget, NULL, &md, NULL, &opts, &bytes);
}

static NTSTATUS TcmRead(PDEVICE_CONTEXT ctx, PUCHAR buf, ULONG len)
{
    WDF_MEMORY_DESCRIPTOR md;
    WDF_REQUEST_SEND_OPTIONS opts;
    ULONG_PTR bytes = 0;

    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&md, buf, len);
    WDF_REQUEST_SEND_OPTIONS_INIT(&opts, 0);
    opts.Flags = WDF_REQUEST_SEND_OPTION_TIMEOUT;
    opts.Timeout = WDF_REL_TIMEOUT_IN_MS(500);
    return WdfIoTargetSendReadSynchronously(ctx->I2cTarget, NULL, &md, NULL, &opts, &bytes);
}

/* Send a command and wait for the answer: either the ISR stores it in ctx->Response,
 * or (if the GPIO interrupt never fires) we poll the bus ourselves every 20 ms. */
static NTSTATUS TcmCommand(PDEVICE_CONTEXT ctx, UCHAR cmd, ULONG timeoutMs)
{
    NTSTATUS status, rs;
    LARGE_INTEGER to;
    ULONG waited = 0;
    UCHAR poll[16];

    KeClearEvent(&ctx->ResponseEvent);
    ctx->ResponseLen = 0;
    InterlockedExchange(&ctx->Waiting, 1);

    status = TcmWriteCmd(ctx, cmd);
    if (!NT_SUCCESS(status)) {
        DbgPrint("m52tcm: cmd 0x%02x write failed 0x%08x\n", cmd, status);
        InterlockedExchange(&ctx->Waiting, 0);
        return status;
    }

    while (waited < timeoutMs) {
        to.QuadPart = -(LONGLONG)20 * 10000;
        status = KeWaitForSingleObject(&ctx->ResponseEvent, Executive, KernelMode, FALSE, &to);
        waited += 20;
        if (status != STATUS_TIMEOUT) {
            InterlockedExchange(&ctx->Waiting, 0);
            return STATUS_SUCCESS;
        }
        /* no interrupt: try to read a message straight from the bus */
        rs = TcmRead(ctx, poll, sizeof(poll));
        if (NT_SUCCESS(rs) && poll[0] == TCM_MARKER) {
            ULONG plen = (ULONG)poll[2] | ((ULONG)poll[3] << 8);
            if ((poll[1] == TCM_REPORT_OK || poll[1] == TCM_REPORT_IDENTIFY) && plen + TCM_HDR_SIZE <= sizeof(poll)) {
                RtlCopyMemory(ctx->Response, poll, plen + TCM_HDR_SIZE);
                ctx->ResponseLen = plen + TCM_HDR_SIZE;
                InterlockedExchange(&ctx->Waiting, 0);
                return STATUS_SUCCESS;
            }
            if (poll[1] == TCM_REPORT_OK || poll[1] == TCM_REPORT_IDENTIFY) {
                /* longer than our poll buffer: read it fully */
                rs = TcmRead(ctx, ctx->Rx, TCM_RX_SIZE);
                if (NT_SUCCESS(rs) && ctx->Rx[0] == TCM_MARKER) {
                    ULONG l = ((ULONG)ctx->Rx[2] | ((ULONG)ctx->Rx[3] << 8)) + TCM_HDR_SIZE;
                    if (l <= TCM_RX_SIZE) {
                        RtlCopyMemory(ctx->Response, ctx->Rx, l);
                        ctx->ResponseLen = l;
                        InterlockedExchange(&ctx->Waiting, 0);
                        return STATUS_SUCCESS;
                    }
                }
            }
        } else if (waited == 20 || waited == 200) {
            DbgPrint("m52tcm: poll read after cmd 0x%02x: status 0x%08x bytes %02x %02x %02x %02x\n",
                     cmd, rs, poll[0], poll[1], poll[2], poll[3]);
        }
    }
    InterlockedExchange(&ctx->Waiting, 0);
    return STATUS_IO_TIMEOUT;
}

/* ---------------------------------------------------------------- touch reports */

static VOID TcmHandleTouch(PDEVICE_CONTEXT ctx, const UCHAR *msg, ULONG len)
{
    HID_TOUCH_REPORT rpt;
    HID_XFER_PACKET pkt;
    const UCHAR *p;
    ULONG payload, npoints, i, n = 0;
    USHORT curMask = 0;

    if (!ctx->VhfStarted || len < TCM_HDR_SIZE + 1) {
        return;
    }

#if M52TCM_DUMP_RAW
    {
        ULONG dump = M52_MIN(len, 48UL), k;
        CHAR line[48 * 3 + 1];
        for (k = 0; k < dump; k++) {
            static const CHAR hex[] = "0123456789abcdef";
            line[k * 3] = hex[msg[k] >> 4];
            line[k * 3 + 1] = hex[msg[k] & 15];
            line[k * 3 + 2] = ' ';
        }
        line[dump * 3] = 0;
        DbgPrint("m52tcm: touch len=%lu: %s\n", len, line);
    }
#endif

    payload = len - TCM_HDR_SIZE;
    p = msg + TCM_HDR_SIZE + 1;               /* skip the frame-rate byte */
    npoints = (payload - 1) / TCM_POINT_SIZE;

    RtlZeroMemory(&rpt, sizeof(rpt));
    rpt.ReportId = HID_REPORT_ID_TOUCH;

    for (i = 0; i < npoints && n < TCM_MAX_CONTACTS; i++, p += TCM_POINT_SIZE) {
        ULONG v = (ULONG)p[2] | ((ULONG)p[3] << 8) | ((ULONG)p[4] << 16) | ((ULONG)p[5] << 24);
        ULONG idx = v & 0xF;
        ULONG cls = (v >> 4) & 0xF;
        ULONG x = (v >> 8) & 0xFFF;
        ULONG y = (v >> 20) & 0xFFF;

        if (cls == 0) {
            continue;                           /* object not present */
        }
        if (ctx->MaxX) x = M52_MIN((ULONG)HID_LOGICAL_MAX, (x * HID_LOGICAL_MAX) / ctx->MaxX);
        if (ctx->MaxY) y = M52_MIN((ULONG)HID_LOGICAL_MAX, (y * HID_LOGICAL_MAX) / ctx->MaxY);

        rpt.Contact[n].Tip = 1;
        rpt.Contact[n].ContactId = (UCHAR)idx;
        rpt.Contact[n].X = (USHORT)x;
        rpt.Contact[n].Y = (USHORT)y;
        ctx->LastX[idx] = (USHORT)x;
        ctx->LastY[idx] = (USHORT)y;
        curMask |= (USHORT)(1u << idx);
        n++;
    }

    /* contacts that were down and are gone now: report one "tip up" */
    for (i = 0; i < 16 && n < TCM_MAX_CONTACTS; i++) {
        if ((ctx->PrevMask & (1u << i)) && !(curMask & (1u << i))) {
            rpt.Contact[n].Tip = 0;
            rpt.Contact[n].ContactId = (UCHAR)i;
            rpt.Contact[n].X = ctx->LastX[i];
            rpt.Contact[n].Y = ctx->LastY[i];
            n++;
        }
    }
    ctx->PrevMask = curMask;

    if (n == 0) {
        return;
    }
    ctx->ScanTime += 100;                       /* 100 us units, only needs to change */
    rpt.ScanTime = ctx->ScanTime;
    rpt.ContactCount = (UCHAR)n;

    pkt.reportId = HID_REPORT_ID_TOUCH;
    pkt.reportBuffer = (PUCHAR)&rpt;
    pkt.reportBufferLen = sizeof(rpt);
    VhfReadReportSubmit(ctx->Vhf, &pkt);
}

/* Samsung "SEC" coordinate report (code 0xC1): payload = N events of 16 bytes:
 *   b0: eid[1:0], tid[5:2], action[7:6] (0 none, 1 press, 2 move, 3 release)
 *   b1: x[11:4]   b2: y[11:4]   b3: x[3:0] in the high nibble, y[3:0] in the low nibble
 *   b6[7:6]/b7[7:6]: touch type (0 normal, 3 glove, 5 palm, 6 wet); other bytes are size/pressure/noise. */
static VOID TcmHandleSec(PDEVICE_CONTEXT ctx, const UCHAR *msg, ULONG len)
{
    HID_TOUCH_REPORT rpt;
    HID_XFER_PACKET pkt;
    const UCHAR *e = msg + TCM_HDR_SIZE;
    ULONG nev, i, n = 0;
    USHORT released = 0;

    if (!ctx->VhfStarted || len < TCM_HDR_SIZE + SEC_EVENT_SIZE) {
        return;
    }
    nev = (len - TCM_HDR_SIZE) / SEC_EVENT_SIZE;

    for (i = 0; i < nev; i++, e += SEC_EVENT_SIZE) {
        ULONG tid = (e[0] >> 2) & 0xF;
        ULONG action = (e[0] >> 6) & 3;
        ULONG x = ((ULONG)e[1] << 4) | (e[3] >> 4);
        ULONG y = ((ULONG)e[2] << 4) | (e[3] & 0xF);
        ULONG ttype = ((ULONG)((e[6] >> 6) & 3) << 2) | ((e[7] >> 6) & 3);

        if (tid >= TCM_MAX_CONTACTS) {
            continue;
        }
        if (action == 3) {                                  /* release */
            if (ctx->PrevMask & (1u << tid)) {
                released |= (USHORT)(1u << tid);
            }
            ctx->PrevMask &= (USHORT)~(1u << tid);
        } else if (action == 1 || action == 2) {            /* press / move */
            if (ttype == 0 || ttype == 3 || ttype == 5 || ttype == 6) {
                if (ctx->MaxX) x = M52_MIN((ULONG)HID_LOGICAL_MAX, (x * HID_LOGICAL_MAX) / ctx->MaxX);
                if (ctx->MaxY) y = M52_MIN((ULONG)HID_LOGICAL_MAX, (y * HID_LOGICAL_MAX) / ctx->MaxY);
                ctx->LastX[tid] = (USHORT)x;
                ctx->LastY[tid] = (USHORT)y;
                ctx->PrevMask |= (USHORT)(1u << tid);
            }
        }
    }

    RtlZeroMemory(&rpt, sizeof(rpt));
    rpt.ReportId = HID_REPORT_ID_TOUCH;
    for (i = 0; i < TCM_MAX_CONTACTS && n < TCM_MAX_CONTACTS; i++) {
        if (ctx->PrevMask & (1u << i)) {
            rpt.Contact[n].Tip = 1;
        } else if (released & (1u << i)) {
            rpt.Contact[n].Tip = 0;
        } else {
            continue;
        }
        rpt.Contact[n].ContactId = (UCHAR)i;
        rpt.Contact[n].X = ctx->LastX[i];
        rpt.Contact[n].Y = ctx->LastY[i];
        n++;
    }
    if (n == 0) {
        return;
    }
    ctx->ScanTime += 100;
    rpt.ScanTime = ctx->ScanTime;
    rpt.ContactCount = (UCHAR)n;

    pkt.reportId = HID_REPORT_ID_TOUCH;
    pkt.reportBuffer = (PUCHAR)&rpt;
    pkt.reportBufferLen = sizeof(rpt);
    VhfReadReportSubmit(ctx->Vhf, &pkt);
}

/* Read one message from the bus and dispatch it. Called from the ISR (interrupt lock held) or from the poll timer
 * (which takes the same lock). */
static VOID TcmServiceBus(PDEVICE_CONTEXT ctx)
{
    ULONG len, code;
    NTSTATUS rs;

    if (ctx->I2cTarget == NULL) {
        return;
    }
    rs = TcmRead(ctx, ctx->Rx, TCM_RX_SIZE);
    if (!NT_SUCCESS(rs)) {
        if (InterlockedIncrement(&ctx->MsgLogged) < 12) {
            DbgPrint("m52tcm: bus read failed 0x%08x\n", rs);
        }
        return;
    }
    if (ctx->Rx[0] != TCM_MARKER) {
        if (InterlockedIncrement(&ctx->MsgLogged) < 12) {
            DbgPrint("m52tcm: bad marker %02x %02x %02x %02x\n", ctx->Rx[0], ctx->Rx[1], ctx->Rx[2], ctx->Rx[3]);
        }
        return;
    }
    code = ctx->Rx[1];
    len = (ULONG)ctx->Rx[2] | ((ULONG)ctx->Rx[3] << 8);
    if (len > TCM_RX_SIZE - TCM_HDR_SIZE) {
        return;
    }
    len += TCM_HDR_SIZE;

    if (code != TCM_REPORT_IDLE && code != TCM_REPORT_TOUCH && InterlockedIncrement(&ctx->MsgLogged) < 40) {
        ULONG k, dump = M52_MIN(len, 24UL);
        CHAR line[24 * 3 + 1];
        static const CHAR hex[] = "0123456789abcdef";
        for (k = 0; k < dump; k++) {
            line[k * 3] = hex[ctx->Rx[k] >> 4];
            line[k * 3 + 1] = hex[ctx->Rx[k] & 15];
            line[k * 3 + 2] = ' ';
        }
        line[dump * 3] = 0;
        DbgPrint("m52tcm: msg code 0x%02x len %lu: %s\n", code, len, line);
    }

    if (ctx->Waiting && (code == TCM_REPORT_OK || code == TCM_REPORT_IDENTIFY)) {
        RtlCopyMemory(ctx->Response, ctx->Rx, len);
        ctx->ResponseLen = len;
        KeSetEvent(&ctx->ResponseEvent, IO_NO_INCREMENT, FALSE);
    } else if (code == TCM_REPORT_SEC_COORD) {
        TcmHandleSec(ctx, ctx->Rx, len);
    } else if (code == TCM_REPORT_TOUCH) {
        TcmHandleTouch(ctx, ctx->Rx, len);
    }
}

BOOLEAN EvtInterruptIsr(WDFINTERRUPT Interrupt, ULONG MessageID)
{
    PDEVICE_CONTEXT ctx = GetDeviceContext(WdfInterruptGetDevice(Interrupt));
    LONG n = InterlockedIncrement(&ctx->IsrCount);

    UNREFERENCED_PARAMETER(MessageID);

    if (n <= 5) {
        DbgPrint("m52tcm: isr #%ld\n", n);
    }
    TcmServiceBus(ctx);
    return TRUE;
}

/* fallback: if the GPIO interrupt never fires, look at the bus every 15 ms (stops being used once an interrupt has been seen) */
VOID EvtPollTimer(WDFTIMER Timer)
{
    PDEVICE_CONTEXT ctx = GetDeviceContext(WdfTimerGetParentObject(Timer));

    if (ctx->IsrCount > 0 || !ctx->ReportsEnabled || ctx->I2cTarget == NULL) {
        return;
    }
    WdfInterruptAcquireLock(ctx->Interrupt);
    TcmServiceBus(ctx);
    WdfInterruptReleaseLock(ctx->Interrupt);
}

/* ---------------------------------------------------------------- VHF */

VOID EvtVhfGetFeature(PVOID VhfClientContext, VHFOPERATIONHANDLE OperationHandle,
                      PVOID OperationContext, PHID_XFER_PACKET Packet)
{
    PDEVICE_CONTEXT ctx = (PDEVICE_CONTEXT)VhfClientContext;
    NTSTATUS status = STATUS_NOT_SUPPORTED;

    UNREFERENCED_PARAMETER(OperationContext);

    if (Packet->reportId == HID_REPORT_ID_MAXCNT && Packet->reportBufferLen >= 2) {
        Packet->reportBuffer[0] = HID_REPORT_ID_MAXCNT;
        Packet->reportBuffer[1] = TCM_MAX_CONTACTS;
        Packet->reportBufferLen = 2;
        status = STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(OperationHandle, status);
    (VOID)ctx;
}

VOID EvtDeviceCleanup(WDFOBJECT Object)
{
    PDEVICE_CONTEXT ctx = GetDeviceContext((WDFDEVICE)Object);

    if (ctx->Vhf) {
        VhfDelete(ctx->Vhf, TRUE);
        ctx->Vhf = NULL;
    }
}

/* ---------------------------------------------------------------- PnP / power */

NTSTATUS EvtPrepareHardware(WDFDEVICE Device, WDFCMRESLIST Raw, WDFCMRESLIST Translated)
{
    PDEVICE_CONTEXT ctx = GetDeviceContext(Device);
    ULONG i, count = WdfCmResourceListGetCount(Translated);
    BOOLEAN found = FALSE;
    DECLARE_UNICODE_STRING_SIZE(path, RESOURCE_HUB_PATH_SIZE);
    WDF_OBJECT_ATTRIBUTES attr;
    WDF_IO_TARGET_OPEN_PARAMS open;
    NTSTATUS status;

    UNREFERENCED_PARAMETER(Raw);

    for (i = 0; i < count; i++) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR d = WdfCmResourceListGetDescriptor(Translated, i);
        if (d->Type == CmResourceTypeConnection) {
            DbgPrint("m52tcm: res[%lu] connection class %u type %u id %08x:%08x\n", i,
                     d->u.Connection.Class, d->u.Connection.Type,
                     d->u.Connection.IdHighPart, d->u.Connection.IdLowPart);
        } else if (d->Type == CmResourceTypeInterrupt) {
            DbgPrint("m52tcm: res[%lu] interrupt vector %lu level %lu flags %04x\n", i,
                     d->u.Interrupt.Vector, d->u.Interrupt.Level, d->Flags);
        } else {
            DbgPrint("m52tcm: res[%lu] type %u\n", i, d->Type);
        }
        if (d->Type == CmResourceTypeConnection &&
            d->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_SERIAL &&
            d->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C) {
            ctx->I2cConnectionId.LowPart = d->u.Connection.IdLowPart;
            ctx->I2cConnectionId.HighPart = (LONG)d->u.Connection.IdHighPart;
            found = TRUE;
        }
    }
    if (!found) {
        DbgPrint("m52tcm: no I2C connection resource\n");
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    status = RESOURCE_HUB_CREATE_PATH_FROM_ID(&path, ctx->I2cConnectionId.LowPart,
                                              ctx->I2cConnectionId.HighPart);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    WDF_OBJECT_ATTRIBUTES_INIT(&attr);
    attr.ParentObject = Device;
    status = WdfIoTargetCreate(Device, &attr, &ctx->I2cTarget);
    if (!NT_SUCCESS(status)) {
        return status;
    }
    WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME(&open, &path, FILE_GENERIC_READ | FILE_GENERIC_WRITE);
    open.ShareAccess = 0;
    status = WdfIoTargetOpen(ctx->I2cTarget, &open);
    if (!NT_SUCCESS(status)) {
        DbgPrint("m52tcm: open I2C target failed 0x%08x\n", status);
        WdfObjectDelete(ctx->I2cTarget);
        ctx->I2cTarget = NULL;
    }
    return status;
}

NTSTATUS EvtReleaseHardware(WDFDEVICE Device, WDFCMRESLIST Translated)
{
    PDEVICE_CONTEXT ctx = GetDeviceContext(Device);

    UNREFERENCED_PARAMETER(Translated);
    if (ctx->I2cTarget) {
        WdfIoTargetClose(ctx->I2cTarget);
        WdfObjectDelete(ctx->I2cTarget);
        ctx->I2cTarget = NULL;
    }
    return STATUS_SUCCESS;
}

NTSTATUS EvtD0EntryPostInterruptsEnabled(WDFDEVICE Device, WDF_POWER_DEVICE_STATE PreviousState)
{
    PDEVICE_CONTEXT ctx = GetDeviceContext(Device);
    NTSTATUS status;
    ULONG tries;
    USHORT appStatus = 1;

    UNREFERENCED_PARAMETER(PreviousState);

    /* vdd (LDO7_C) is switched by ACPI/PEP (_PS0); tsp_avdd (GPIO 106) and reset (GPIO 105) are not described
     * in the ACPI, so the driver does the power-up sequence itself */
    TouchPowerSequence();

    ctx->PrevMask = 0;

    /* diagnostics 1: plain read before any command (the chip may already have an IDENTIFY report waiting) */
    {
        UCHAR b[16];
        NTSTATUS rs = STATUS_UNSUCCESSFUL;
        ULONG attempt;
        for (attempt = 0; attempt < 5; attempt++) {
            RtlZeroMemory(b, sizeof(b));
            rs = TcmRead(ctx, b, sizeof(b));
            DbgPrint("m52tcm: initial read #%lu 0x%08x: %02x %02x %02x %02x %02x %02x %02x %02x\n", attempt, rs,
                     b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
            if (NT_SUCCESS(rs)) {
                break;
            }
            TouchPowerCycle();                 /* a bare retry does not recover: power cycle like the Linux driver */
        }
    }

    status = TcmCommand(ctx, TCM_CMD_RUN_APP_FW, 600);
    DbgPrint("m52tcm: run-app status 0x%08x len %lu mode %u\n", status, ctx->ResponseLen,
             ctx->ResponseLen > 5 ? ctx->Response[5] : 0xFF);
    /* a timeout is not fatal: the chip may already run the application firmware */

    {
        ULONG failures = 0;
        for (tries = 0; tries < 15 && failures < 3; tries++) {
        LARGE_INTEGER d; d.QuadPart = -(LONGLONG)20 * 10000;
        KeDelayExecutionThread(KernelMode, FALSE, &d);
        status = TcmCommand(ctx, TCM_CMD_GET_APP_INFO, 600);
        if (!NT_SUCCESS(status) || ctx->ResponseLen < 40) {
            failures++;
            DbgPrint("m52tcm: app-info try %lu status 0x%08x len %lu\n", tries, status, ctx->ResponseLen);
            continue;
        }
        appStatus = (USHORT)(ctx->Response[6] | (ctx->Response[7] << 8));
        if (appStatus != 1 && appStatus != 2) {
            break;
        }
        }
    }
    if (ctx->ResponseLen >= 40) {
        ctx->MaxX = (USHORT)(ctx->Response[36] | (ctx->Response[37] << 8));
        ctx->MaxY = (USHORT)(ctx->Response[38] | (ctx->Response[39] << 8));
    }
    DbgPrint("m52tcm: app info status %u max_x %u max_y %u\n", appStatus, ctx->MaxX, ctx->MaxY);

    if (!ctx->VhfStarted) {
        status = VhfStart(ctx->Vhf);
        if (!NT_SUCCESS(status)) {
            DbgPrint("m52tcm: VhfStart failed 0x%08x\n", status);
            return status;
        }
        ctx->VhfStarted = TRUE;
    }

    /* REZERO (baseline recalibration), as the Linux driver does before enabling reports; its answer is only logged */
    status = TcmCommand(ctx, TCM_CMD_REZERO, 300);
    DbgPrint("m52tcm: rezero 0x%08x\n", status);

    status = TcmWriteCmd(ctx, TCM_CMD_ENABLE_REPORT);
    DbgPrint("m52tcm: enable reports 0x%08x\n", status);
    ctx->ReportsEnabled = NT_SUCCESS(status);
    if (ctx->ReportsEnabled && ctx->PollTimer) {
        WdfTimerStart(ctx->PollTimer, WDF_REL_TIMEOUT_IN_MS(15));
    }
    return STATUS_SUCCESS;                       /* keep the device alive even if init failed: look at the log */
}

NTSTATUS EvtD0ExitPreInterruptsDisabled(WDFDEVICE Device, WDF_POWER_DEVICE_STATE TargetState)
{
    PDEVICE_CONTEXT ctx = GetDeviceContext(Device);

    UNREFERENCED_PARAMETER(TargetState);
    if (ctx->PollTimer) {
        WdfTimerStop(ctx->PollTimer, TRUE);
    }
    if (ctx->ReportsEnabled && ctx->I2cTarget) {
        TcmWriteCmd(ctx, TCM_CMD_DISABLE_REPORT);
        ctx->ReportsEnabled = FALSE;
    }
    return STATUS_SUCCESS;
}

NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT DeviceInit)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pnp;
    WDF_OBJECT_ATTRIBUTES attr;
    WDF_INTERRUPT_CONFIG intr;
    VHF_CONFIG vhf;
    WDFDEVICE device;
    PDEVICE_CONTEXT ctx;
    NTSTATUS status;

    UNREFERENCED_PARAMETER(Driver);

    DbgPrint("m52tcm: EvtDeviceAdd enter\n");
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pnp);
    pnp.EvtDevicePrepareHardware = EvtPrepareHardware;
    pnp.EvtDeviceReleaseHardware = EvtReleaseHardware;
    pnp.EvtDeviceD0EntryPostInterruptsEnabled = EvtD0EntryPostInterruptsEnabled;
    pnp.EvtDeviceD0ExitPreInterruptsDisabled = EvtD0ExitPreInterruptsDisabled;
    WdfDeviceInitSetPnpPowerEventCallbacks(DeviceInit, &pnp);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr, DEVICE_CONTEXT);
    attr.EvtCleanupCallback = EvtDeviceCleanup;
    status = WdfDeviceCreate(&DeviceInit, &attr, &device);
    DbgPrint("m52tcm: WdfDeviceCreate 0x%08x\n", status);
    if (!NT_SUCCESS(status)) {
        return status;
    }
    ctx = GetDeviceContext(device);
    ctx->Device = device;
    KeInitializeEvent(&ctx->ResponseEvent, NotificationEvent, FALSE);

    /* level-triggered GPIO interrupt: handled at PASSIVE_LEVEL so the ISR may do I2C I/O */
    WDF_INTERRUPT_CONFIG_INIT(&intr, EvtInterruptIsr, NULL);
    intr.PassiveHandling = TRUE;
    status = WdfInterruptCreate(device, &intr, WDF_NO_OBJECT_ATTRIBUTES, &ctx->Interrupt);
    DbgPrint("m52tcm: WdfInterruptCreate 0x%08x\n", status);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    {
        WDF_TIMER_CONFIG tcfg;
        WDF_OBJECT_ATTRIBUTES tattr;

        WDF_TIMER_CONFIG_INIT_PERIODIC(&tcfg, EvtPollTimer, 15);
        tcfg.AutomaticSerialization = FALSE;
        WDF_OBJECT_ATTRIBUTES_INIT(&tattr);
        tattr.ParentObject = device;
        tattr.ExecutionLevel = WdfExecutionLevelPassive;
        status = WdfTimerCreate(&tcfg, &tattr, &ctx->PollTimer);
        DbgPrint("m52tcm: WdfTimerCreate 0x%08x\n", status);
        if (!NT_SUCCESS(status)) {
            ctx->PollTimer = NULL;               /* not fatal: interrupts only */
        }
    }

    VHF_CONFIG_INIT(&vhf, WdfDeviceWdmGetDeviceObject(device),
                    sizeof(g_HidDescriptor), (PUCHAR)g_HidDescriptor);
    vhf.VendorID = 0x06CB;                       /* Synaptics */
    vhf.ProductID = 0x3908;
    vhf.VersionNumber = 0x0001;
    vhf.VhfClientContext = ctx;
    vhf.EvtVhfAsyncOperationGetFeature = EvtVhfGetFeature;
    status = VhfCreate(&vhf, &ctx->Vhf);
    DbgPrint("m52tcm: VhfCreate 0x%08x\n", status);
    return status;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG cfg;
    NTSTATUS st;

    DbgPrint("m52tcm: DriverEntry\n");
    WDF_DRIVER_CONFIG_INIT(&cfg, EvtDeviceAdd);
    st = WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
    DbgPrint("m52tcm: WdfDriverCreate 0x%08x\n", st);
    return st;
}
