// m52flash 0.3: camera flash of the Samsung Galaxy M52 5G for the Qualcomm Windows camera stack (AVStream qccamavs7280.sys).
// It takes the place of qccamflash7280.sys (Qualcomm PMIC flash, does not fit: the M52 flash LED is on the SM5714 charger):
// - device ACPI\QCOM0A27 (FLSH, child of CAMP, no resources);
// - device interface {d2ff3f74-880f-4858-841c-fb0bc634676c}, which AVStream watches;
// - internal IOCTL 0x2326ab (CAMERA_DEVICE_IRPCMD_GETFNTABLE) returns an object whose first field is the dispatch
//   Dispatch(obj, cmd, in, inLen, out, outLen, written); command semantics in flash_logic.c (from the original's code);
// - the LED is switched by SM5714Pmic v7 (IOCTL_M52_SM5714_FLASH, interface GUID_M52_SM5714_FLASH) from a work item,
//   because Dispatch can run at DISPATCH_LEVEL (start of frame).
// Version 0.1 also logs every command (DbgPrintEx IHVDRIVER, read with m52dbglog) and counts them in
// HKLM\SYSTEM\CurrentControlSet\Services\m52flash\Parameters: CmdCounts (REG_BINARY, 32 x u32: 0..26, 2049..2053), CslPackets,
// CslFire (4 x u32, FIRE opcodes 0..3), LastCslOp, LastSof (QWORD), LastError, LevelWanted, LevelSet, SmStatus.
// 0.2 (21.12): with the flash block in the sensor module CamX sent CSL packets (2051), 0.1 answered 14 (descriptor bounds) and the
// main camera did not start (0x80004005). Now 2051 always answers 0, the own parse result goes to CslStatus, and the packets are logged:
// CslRaw0..CslRaw3 (first three and last packet, first 128 bytes, REG_BINARY), CslLen (4 x u32), CslCmd (command buffers of the last
// flash packet, 32 bytes each), Raw2050 (strobe configuration, first 64 bytes), Raw2050Len.
// 0.3 (21.12): every packet of 0.2 had CslStatus 14: CamX gives InLen 116, the offset of descriptor 0 lies at 116..119 (the original
// reads it without a length check). Now bytes after InLen are read only when MmIsAddressValid says so (CslAvail, up to 256);
// FIRE only in opcode 1 as the original; CslOps counts packets by opcode (0, 1, 2, 0x7f, other).
// Safety: HIGH goes off after HIGH_MAX_MS here (checked every 500 ms) and after M52FLASH_HIGH_MAX_MS from its start in SM5714Pmic;
// LOW goes off in SM5714Pmic when it is not refreshed (this driver refreshes it every 500 ms); all off on stream stop, close, D0 exit.
#include <ntddk.h>
#include <wdf.h>
#include <initguid.h>
#include "flash_logic.h"
#include "../common/m52flash_ioctl.h"

DEFINE_GUID(GUID_QC_CAMERA_FLASH, 0xd2ff3f74, 0x880f, 0x4858, 0x84, 0x1c, 0xfb, 0x0b, 0xc6, 0x34, 0x67, 0x6c);
#define IOCTL_QC_GETFNTABLE 0x2326ab    // CTL_CODE(0x23, 0x9AA, METHOD_NEITHER, FILE_ANY_ACCESS); the original tests (code & 0x3ffc) == 0x26a8
#define HIGH_MAX_MS   400
#define KEEPALIVE_MS  2000
#define CSL_AVAIL     256              // bytes of a CSL packet that may be read when the memory is valid
#define LOG(fmt, ...) DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "m52flash: " fmt "\n", __VA_ARGS__)

typedef int (*FLASH_DISPATCH)(void* Obj, int Cmd, const void* In, unsigned InLen, void* Out, unsigned OutLen, unsigned* Written);
struct _DEVICE_CONTEXT;
typedef struct _FLASH_OBJ {             // what AVStream gets: +0 dispatch, +8 destroy, +16 stub (as the original's object)
    void* Fn[3];
    struct _DEVICE_CONTEXT* Ctx;
} FLASH_OBJ;

typedef struct _DEVICE_CONTEXT {
    FLASH_OBJ Obj;
    KSPIN_LOCK Lock;                    // Logic, Wanted, HighSince
    FLASH_LOGIC Logic;
    LONG Wanted;                        // FL_* for SM5714Pmic
    volatile LONG Sent;                 // last level SM5714Pmic accepted (-1 unknown / send again)
    ULONG Ticks;
    LONG LastSet;                       // what it really set
    LONG SmStatus;
    ULONGLONG HighSince;                // KeQueryInterruptTime when HIGH started (0 = not high)
    WDFWORKITEM Work;
    WDFTIMER Timer;                     // periodic: keepalive, HIGH limit, statistics
    WDFIOTARGET Sm;                     // SM5714Pmic
    volatile LONG Stopping;
    FLASH_LOGIC Published;
    LONG PublishedSet, PublishedStatus, PublishedWanted;
    BOOLEAN PublishedOnce;
} DEVICE_CONTEXT, *PDEVICE_CONTEXT;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEVICE_CONTEXT, GetCtx)
typedef struct _CHILD_CONTEXT { PDEVICE_CONTEXT Dev; } CHILD_CONTEXT;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(CHILD_CONTEXT, GetChild)

DRIVER_INITIALIZE DriverEntry;
static EVT_WDF_DRIVER_DEVICE_ADD EvtDeviceAdd;
static EVT_WDF_DEVICE_D0_ENTRY EvtD0Entry;
static EVT_WDF_DEVICE_D0_EXIT EvtD0Exit;
static EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL EvtIoctl;
static EVT_WDF_IO_QUEUE_IO_INTERNAL_DEVICE_CONTROL EvtInternalIoctl;
static EVT_WDF_WORKITEM WorkFn;
static EVT_WDF_TIMER TimerFn;

// Command buffer of a CSL packet: the handle points to a mapping whose u64 at +8 is the kernel address (as the original reads it).
static const uint8_t* Resolve(void* Context, uint64_t Handle, uint32_t Offset, uint32_t Need)
{
    const uint8_t* map = (const uint8_t*)(ULONG_PTR)Handle;
    const uint8_t* p;
    UNREFERENCED_PARAMETER(Context);
    if ((ULONG_PTR)map < (ULONG_PTR)MmSystemRangeStart || !MmIsAddressValid((PVOID)map) || !MmIsAddressValid((PVOID)(map + 15)))
        return NULL;
    p = (const uint8_t*)(ULONG_PTR)(*(const ULONG64*)(map + 8) + Offset);
    if ((ULONG_PTR)p < (ULONG_PTR)MmSystemRangeStart || !MmIsAddressValid((PVOID)p) || !MmIsAddressValid((PVOID)(p + Need - 1)))
        return NULL;
    return p;
}

static void HexIn(const void* In, unsigned InLen, char* Out, size_t OutSize)
{
    static const char hx[] = "0123456789abcdef";
    const uint8_t* b = (const uint8_t*)In;
    size_t o = 0;
    unsigned i;
    for (i = 0; b && i < InLen && i < 32 && o + 3 < OutSize; i++) {
        Out[o++] = hx[b[i] >> 4]; Out[o++] = hx[b[i] & 15];
    }
    Out[o] = 0;
}

static int FlashDispatch(void* ObjPtr, int Cmd, const void* In, unsigned InLen, void* Out, unsigned OutLen, unsigned* Written)
{
    FLASH_OBJ* obj = (FLASH_OBJ*)ObjPtr;
    PDEVICE_CONTEXT ctx;
    KIRQL irql;
    int rc, before, level;
    unsigned avail;
    char hex[72];
    if (!obj || !obj->Ctx)
        return FL_ENULL;
    ctx = obj->Ctx;
    avail = InLen;
    if (Cmd == 2051 && In && InLen >= 32 && InLen < CSL_AVAIL && (ULONG_PTR)In >= (ULONG_PTR)MmSystemRangeStart &&
        MmIsAddressValid((PVOID)In) && MmIsAddressValid((PVOID)((const UCHAR*)In + CSL_AVAIL - 1)))
        avail = CSL_AVAIL;                      // the packet's last descriptor field lies after InLen (see 0.3 above)
    KeAcquireSpinLock(&ctx->Lock, &irql);
    before = ctx->Logic.Level;
    ctx->Logic.CslAvail = avail;
    rc = FlashLogicDispatch(&ctx->Logic, (uint32_t)Cmd, In, InLen, Out, OutLen, (uint32_t*)Written, Resolve, NULL);
    level = ctx->Logic.Level;
    ctx->Wanted = level;
    if (level == FL_HIGH && before != FL_HIGH)
        ctx->HighSince = KeQueryInterruptTime();
    else if (level != FL_HIGH)
        ctx->HighSince = 0;
    KeReleaseSpinLock(&ctx->Lock, irql);
    if (Cmd != 22 || level != before) {         // every command except the start of frame, which comes 30 times a second
        HexIn(In, InLen, hex, sizeof(hex));
        LOG("cmd %d in %u out %u rc %d level %d->%d [%s]", Cmd, InLen, OutLen, rc, before, level, hex);
    }
    if (level != before && !ctx->Stopping)
        WdfWorkItemEnqueue(ctx->Work);
    return rc;
}

static int FlashDestroy(void* ObjPtr)           // the object lives in the device context: nothing to free
{
    UNREFERENCED_PARAMETER(ObjPtr);
    return FL_OK;
}

static int FlashStub(void* ObjPtr)
{
    UNREFERENCED_PARAMETER(ObjPtr);
    return FL_EUNSUPPORTED;
}

static NTSTATUS OpenSm(PDEVICE_CONTEXT ctx, WDFDEVICE Device)
{
    PWSTR list = NULL;
    UNICODE_STRING name;
    WDF_IO_TARGET_OPEN_PARAMS open;
    WDF_OBJECT_ATTRIBUTES attr;
    NTSTATUS status;
    if (ctx->Sm)
        return STATUS_SUCCESS;
    status = IoGetDeviceInterfaces(&GUID_M52_SM5714_FLASH, NULL, 0, &list);
    if (!NT_SUCCESS(status))
        return status;
    if (!list || !*list) {
        if (list) ExFreePool(list);
        return STATUS_DEVICE_DOES_NOT_EXIST;
    }
    RtlInitUnicodeString(&name, list);
    WDF_OBJECT_ATTRIBUTES_INIT(&attr);
    attr.ParentObject = Device;
    status = WdfIoTargetCreate(Device, &attr, &ctx->Sm);
    if (NT_SUCCESS(status)) {
        WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME(&open, &name, GENERIC_READ | GENERIC_WRITE);
        status = WdfIoTargetOpen(ctx->Sm, &open);
        if (!NT_SUCCESS(status)) {
            WdfObjectDelete(ctx->Sm);
            ctx->Sm = NULL;
        }
    }
    ExFreePool(list);
    return status;
}

static void CloseSm(PDEVICE_CONTEXT ctx)
{
    if (ctx->Sm) {
        WdfIoTargetClose(ctx->Sm);
        WdfObjectDelete(ctx->Sm);
        ctx->Sm = NULL;
    }
}

// PASSIVE_LEVEL. Sends the level to SM5714Pmic; on any failure the target is reopened next time.
static NTSTATUS SendLevel(PDEVICE_CONTEXT ctx, WDFDEVICE Device, LONG Level)
{
    WDF_MEMORY_DESCRIPTOR in, out;
    ULONG lv = (ULONG)Level, set = 0;
    ULONG_PTR info = 0;
    NTSTATUS status = OpenSm(ctx, Device);
    if (NT_SUCCESS(status)) {
        WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&in, &lv, sizeof(lv));
        WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&out, &set, sizeof(set));
        status = WdfIoTargetSendInternalIoctlSynchronously(ctx->Sm, NULL, IOCTL_M52_SM5714_FLASH, &in, &out, NULL, &info);
        if (!NT_SUCCESS(status))
            CloseSm(ctx);
    }
    ctx->SmStatus = status;
    if (NT_SUCCESS(status)) {
        InterlockedExchange(&ctx->Sent, Level);
        ctx->LastSet = (LONG)set;
    } else {
        InterlockedExchange(&ctx->Sent, -1);
        LOG("SM5714 level %ld failed 0x%08x", Level, status);
    }
    return status;
}

static void Publish(PDEVICE_CONTEXT ctx)
{
    DECLARE_CONST_UNICODE_STRING(nCounts, L"CmdCounts");
    DECLARE_CONST_UNICODE_STRING(nCsl, L"CslPackets");
    DECLARE_CONST_UNICODE_STRING(nFire, L"CslFire");
    DECLARE_CONST_UNICODE_STRING(nOp, L"LastCslOp");
    DECLARE_CONST_UNICODE_STRING(nSof, L"LastSof");
    DECLARE_CONST_UNICODE_STRING(nErr, L"LastError");
    DECLARE_CONST_UNICODE_STRING(nWanted, L"LevelWanted");
    DECLARE_CONST_UNICODE_STRING(nSet, L"LevelSet");
    DECLARE_CONST_UNICODE_STRING(nSm, L"SmStatus");
    FLASH_LOGIC snap;
    KIRQL irql;
    WDFKEY key;
    UNICODE_STRING s;
    KeAcquireSpinLock(&ctx->Lock, &irql);
    snap = ctx->Logic;
    KeReleaseSpinLock(&ctx->Lock, irql);
    if (ctx->PublishedOnce && RtlEqualMemory(&snap.Counts, &ctx->Published.Counts, sizeof(snap.Counts)) &&
        snap.CslPackets == ctx->Published.CslPackets && snap.CslStatus == ctx->Published.CslStatus && snap.LastError == ctx->Published.LastError &&
        ctx->LastSet == ctx->PublishedSet && ctx->SmStatus == ctx->PublishedStatus && ctx->Wanted == ctx->PublishedWanted)
        return;
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key)))
        return;
    s = nCounts; (void)WdfRegistryAssignValue(key, &s, REG_BINARY, sizeof(snap.Counts), snap.Counts);
    (void)WdfRegistryAssignULong(key, &nCsl, snap.CslPackets);
    s = nFire; (void)WdfRegistryAssignValue(key, &s, REG_BINARY, sizeof(snap.CslFire), snap.CslFire);
    (void)WdfRegistryAssignULong(key, &nOp, snap.LastCslOp);
    s = nSof; (void)WdfRegistryAssignValue(key, &s, REG_QWORD, sizeof(snap.LastSof), &snap.LastSof);
    (void)WdfRegistryAssignULong(key, &nErr, snap.LastError);
    (void)WdfRegistryAssignULong(key, &nWanted, (ULONG)ctx->Wanted);
    (void)WdfRegistryAssignULong(key, &nSet, (ULONG)ctx->LastSet);
    (void)WdfRegistryAssignULong(key, &nSm, (ULONG)ctx->SmStatus);
    {
        DECLARE_CONST_UNICODE_STRING(nSt, L"CslStatus");
        DECLARE_CONST_UNICODE_STRING(nLen, L"CslLen");
        DECLARE_CONST_UNICODE_STRING(nCmd, L"CslCmd");
        DECLARE_CONST_UNICODE_STRING(n2050, L"Raw2050");
        DECLARE_CONST_UNICODE_STRING(n2050l, L"Raw2050Len");
        static const WCHAR* raw[4] = { L"CslRaw0", L"CslRaw1", L"CslRaw2", L"CslRaw3" };
        ULONG i, have = snap.CslPackets < 4 ? snap.CslPackets : 4;
        (void)WdfRegistryAssignULong(key, &nSt, snap.CslStatus);
        s = nLen; (void)WdfRegistryAssignValue(key, &s, REG_BINARY, sizeof(snap.RawLen), snap.RawLen);
        for (i = 0; i < have; i++) {
            ULONG n = snap.RawLen[i] < sizeof(snap.Raw[i]) ? snap.RawLen[i] : sizeof(snap.Raw[i]);
            RtlInitUnicodeString(&s, raw[i]);
            (void)WdfRegistryAssignValue(key, &s, REG_BINARY, n ? n : 1, snap.Raw[i]);
        }
        { DECLARE_CONST_UNICODE_STRING(nOps, L"CslOps"); s = nOps; (void)WdfRegistryAssignValue(key, &s, REG_BINARY, sizeof(snap.CslOps), snap.CslOps); }
        if (snap.CmdN) { s = nCmd; (void)WdfRegistryAssignValue(key, &s, REG_BINARY, snap.CmdN * sizeof(snap.Cmd[0]), snap.Cmd); }
        if (snap.Counts[28]) {
            ULONG n = snap.Raw2050Len < sizeof(snap.Raw2050) ? snap.Raw2050Len : sizeof(snap.Raw2050);
            s = n2050; (void)WdfRegistryAssignValue(key, &s, REG_BINARY, n ? n : 1, snap.Raw2050);
            (void)WdfRegistryAssignULong(key, &n2050l, snap.Raw2050Len);
        }
    }
    WdfRegistryClose(key);
    ctx->Published = snap;
    ctx->PublishedSet = ctx->LastSet;
    ctx->PublishedStatus = ctx->SmStatus;
    ctx->PublishedWanted = ctx->Wanted;
    ctx->PublishedOnce = TRUE;
}

// Work item: level changes, keepalive and statistics. One instance at a time (WDF work items do not run in parallel with themselves).
static VOID WorkFn(WDFWORKITEM Work)
{
    PDEVICE_CONTEXT ctx = GetChild(Work)->Dev;
    WDFDEVICE dev = (WDFDEVICE)WdfWorkItemGetParentObject(Work);
    LONG want, tries;
    for (tries = 0; tries < 4 && !ctx->Stopping; tries++) {
        want = InterlockedCompareExchange(&ctx->Wanted, 0, 0);
        if (want == ctx->Sent)
            break;
        if (!NT_SUCCESS(SendLevel(ctx, dev, want)))
            break;
    }
    Publish(ctx);
}

static VOID TimerFn(WDFTIMER Timer)
{
    PDEVICE_CONTEXT ctx = GetChild(Timer)->Dev;
    KIRQL irql;
    BOOLEAN expired = FALSE;
    LONG level;
    KeAcquireSpinLock(&ctx->Lock, &irql);
    if (ctx->Logic.Level == FL_HIGH && ctx->HighSince && (KeQueryInterruptTime() - ctx->HighSince) / 10000 >= HIGH_MAX_MS) {
        ctx->Logic.Level = FL_OFF;              // main flash too long (no SOF of its request): off
        ctx->Logic.MainOn = 0;
        ctx->Wanted = FL_OFF;
        ctx->HighSince = 0;
        expired = TRUE;
    }
    level = ctx->Logic.Level;
    KeReleaseSpinLock(&ctx->Lock, irql);
    if (expired)
        LOG("main flash off after %d ms without its frame", HIGH_MAX_MS);
    if (level == FL_LOW)
        InterlockedExchange(&ctx->Sent, -1);    // keepalive of the low light (SM5714Pmic switches it off after M52FLASH_REFRESH_MS)
    ctx->Ticks++;
    if (!ctx->Stopping && (expired || level == FL_LOW || ctx->Ticks % 4 == 0))      // statistics every 2 s
        WdfWorkItemEnqueue(ctx->Work);
}

static VOID GetFnTable(WDFREQUEST Request, size_t OutLen)
{
    PDEVICE_CONTEXT ctx = GetCtx(WdfIoQueueGetDevice(WdfRequestGetIoQueue(Request)));
    PUCHAR out = NULL;
    NTSTATUS status;
    if (WdfRequestGetRequestorMode(Request) != KernelMode) {        // kernel callers only (AVStream, platform): it returns a kernel pointer
        WdfRequestComplete(Request, STATUS_ACCESS_DENIED);
        return;
    }
    status = WdfRequestRetrieveOutputBuffer(Request, sizeof(PVOID), (PVOID*)&out, NULL);
    if (NT_SUCCESS(status)) {
        size_t n = OutLen >= 32 ? 32 : sizeof(PVOID);
        RtlZeroMemory(out, n);
        *(FLASH_OBJ**)out = &ctx->Obj;          // the original: {object, byte 0, 16 zero bytes}
    }
    LOG("GETFNTABLE out %Iu status 0x%08x", OutLen, status);
    WdfRequestComplete(Request, status);
}

static VOID EvtIoctl(WDFQUEUE Queue, WDFREQUEST Request, size_t OutLen, size_t InLen, ULONG Code)
{
    UNREFERENCED_PARAMETER(Queue);
    UNREFERENCED_PARAMETER(InLen);
    if ((Code & 0x3ffc) == (IOCTL_QC_GETFNTABLE & 0x3ffc)) {
        GetFnTable(Request, OutLen);
        return;
    }
    LOG("IOCTL 0x%08x not supported (in %Iu out %Iu)", Code, InLen, OutLen);    // e.g. the Windows Lamp interface: not in 0.1
    WdfRequestComplete(Request, STATUS_NOT_SUPPORTED);
}

static VOID EvtInternalIoctl(WDFQUEUE Queue, WDFREQUEST Request, size_t OutLen, size_t InLen, ULONG Code)
{
    EvtIoctl(Queue, Request, OutLen, InLen, Code);
}

static NTSTATUS EvtD0Entry(WDFDEVICE Device, WDF_POWER_DEVICE_STATE Previous)
{
    PDEVICE_CONTEXT ctx = GetCtx(Device);
    UNREFERENCED_PARAMETER(Previous);
    InterlockedExchange(&ctx->Stopping, 0);
    WdfTimerStart(ctx->Timer, WDF_REL_TIMEOUT_IN_MS(KEEPALIVE_MS));
    return STATUS_SUCCESS;
}

static NTSTATUS EvtD0Exit(WDFDEVICE Device, WDF_POWER_DEVICE_STATE Target)
{
    PDEVICE_CONTEXT ctx = GetCtx(Device);
    KIRQL irql;
    UNREFERENCED_PARAMETER(Target);
    InterlockedExchange(&ctx->Stopping, 1);
    WdfTimerStop(ctx->Timer, TRUE);
    WdfWorkItemFlush(ctx->Work);
    KeAcquireSpinLock(&ctx->Lock, &irql);
    ctx->Logic.Level = FL_OFF;
    ctx->Logic.MainOn = 0;
    ctx->Wanted = FL_OFF;
    ctx->HighSince = 0;
    KeReleaseSpinLock(&ctx->Lock, irql);
    if (ctx->Sent != FL_OFF)
        (void)SendLevel(ctx, Device, FL_OFF);
    CloseSm(ctx);
    return STATUS_SUCCESS;
}

static NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pnp;
    WDF_OBJECT_ATTRIBUTES attr;
    WDF_IO_QUEUE_CONFIG qc;
    WDF_WORKITEM_CONFIG wc;
    WDF_TIMER_CONFIG tc;
    WDFDEVICE dev;
    PDEVICE_CONTEXT ctx;
    NTSTATUS status;
    UNREFERENCED_PARAMETER(Driver);

    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pnp);
    pnp.EvtDeviceD0Entry = EvtD0Entry;
    pnp.EvtDeviceD0Exit = EvtD0Exit;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pnp);
    WdfDeviceInitSetCharacteristics(Init, FILE_DEVICE_SECURE_OPEN, TRUE);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr, DEVICE_CONTEXT);
    status = WdfDeviceCreate(&Init, &attr, &dev);
    if (!NT_SUCCESS(status))
        return status;
    ctx = GetCtx(dev);
    ctx->Obj.Fn[0] = (void*)FlashDispatch;
    ctx->Obj.Fn[1] = (void*)FlashDestroy;
    ctx->Obj.Fn[2] = (void*)FlashStub;
    ctx->Obj.Ctx = ctx;
    KeInitializeSpinLock(&ctx->Lock);
    FlashLogicInit(&ctx->Logic);
    ctx->Sent = -1;
    ctx->Stopping = 1;

    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&qc, WdfIoQueueDispatchParallel);
    qc.EvtIoDeviceControl = EvtIoctl;
    qc.EvtIoInternalDeviceControl = EvtInternalIoctl;
    qc.PowerManaged = WdfFalse;                 // GETFNTABLE must work whatever the power state
    status = WdfIoQueueCreate(dev, &qc, WDF_NO_OBJECT_ATTRIBUTES, NULL);
    if (!NT_SUCCESS(status))
        return status;

    WDF_WORKITEM_CONFIG_INIT(&wc, WorkFn);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr, CHILD_CONTEXT);
    attr.ParentObject = dev;
    status = WdfWorkItemCreate(&wc, &attr, &ctx->Work);
    if (!NT_SUCCESS(status))
        return status;
    GetChild(ctx->Work)->Dev = ctx;

    WDF_TIMER_CONFIG_INIT_PERIODIC(&tc, TimerFn, KEEPALIVE_MS / 4);    // 500 ms: HIGH limit, keepalive of LOW, statistics every 4th tick
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr, CHILD_CONTEXT);
    attr.ParentObject = dev;
    status = WdfTimerCreate(&tc, &attr, &ctx->Timer);
    if (!NT_SUCCESS(status))
        return status;
    GetChild(ctx->Timer)->Dev = ctx;

    status = WdfDeviceCreateDeviceInterface(dev, &GUID_QC_CAMERA_FLASH, NULL);
    LOG("device added, interface 0x%08x", status);
    return status;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &config, WDF_NO_HANDLE);
}
