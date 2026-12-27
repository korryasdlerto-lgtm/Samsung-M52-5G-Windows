// SPDX-License-Identifier: BSD-2-Clause
// m52s2mpb03 1.4: Samsung S2MPB03 camera-sensor PMIC of the Galaxy M52 (ACPI M52S2B03, I2C 0x56 on QUP0 SE0 = \_SB.I2C1,
// GpioIo TLMM 15 = CAM_VANA2, enable of the external 2.8 V LDO of IMX258 VANA).
// On every D0 entry it reads registers 0x00..0x0A (0x00 = chip id 0x02, 0x03..0x09 = LDO1..LDO7 CTRL: bit 7 enable,
// bits 5:0 voltage) and stores them under Services\m52s2mpb03\Parameters (ChipId, Regs, ReadStatus, ReadCount, ...).
// 1.1 adds the IMX258 supplies, only when Parameters\CamPower (DWORD) = 1 (default 0 = touch nothing, like 1.0):
//   on  (D0 entry):  LDO3 (reg 0x05) |= 0x80 (VIO 1.8 V; only if its voltage field is 0x2C = 1.8 V), 1 ms, gpio15 high (VANA), 2 ms.
//   off (D0 exit, only if this driver switched it on): gpio15 low, LDO3 &= ~0x80.
// Changes of CamPower take effect at the next device restart (pnputil /restart-device ACPI\M52S2B03\1).
// 1.2 adds the IMX616 (front) supplies, only when Parameters\CamPower = 1 AND Parameters\CamPowerFront (DWORD) = 1 (default 0 = same as 1.1):
//   on:  LDO6 (reg 0x08) = 0x80 | 0x2C (VANA 2.9 V), 1 ms, LDO1 (reg 0x03) |= 0x80 (VDIG 1.05 V), 1 ms, then the 1.1 sequence (VIO).
//        LDO6 is touched only if its voltage field is 0x28 (2.8 V, the power-on value) or 0x2C; LDO1 only if it is 0x1C (1.05 V).
//   off: after the 1.1 sequence LDO1, then LDO6 (enable bits only). FrontStatus / FrontOn hold the result; a front error does not stop IMX258.
// 1.3 adds the S5KGW3 (main) supplies, only when CamPower = 1 AND Parameters\CamPowerMain (DWORD) = 1 (default 0 = same as 1.2):
//   on (after the 1.1 sequence, so VIO is up): LDO2 (reg 0x04) |= 0x80 (VDIG 1.1 V), LDO7 (0x09) |= 0x80 (VAF 2.8 V),
//        LDO5 (0x07) = 0x80 | 0x28 (VANA 2.8 V), 1 ms apart. Voltage fields must be 0x20 / 0x28 / 0x0E or 0x28, else nothing is switched on.
//   off: before the 1.1 sequence LDO5, LDO7, LDO2 (enable bits only). MainStatus / MainOn hold the result.
// 1.4 adds the GC5035 (macro) core supply, only when CamPower = 1 AND Parameters\CamPowerMacro (DWORD) = 1 (default 0 = same as 1.3):
//   on (after the 1.1 sequence, so VIO is up): LDO4 (reg 0x06) = 0x80 | 0x28 (VDIG 1.2 V), only if its voltage field is 0x20 (1.1 V, the
//        power-on value) or 0x28, else nothing is switched on. off: before the 1.1 sequence, enable bit only. MacroStatus / MacroOn.
//        The 2.8 V LDO of GC5035 (TLMM 14) is not handled here, the camera slot resource file switches it.
// Results: PowerStatus (NTSTATUS of the last on/off), PowerOn (1/0), Regs after the change (RegsAfter).
// 14.12.2026 the 1.0 dump showed all seven LDO off while touch works, so LDO3 does not feed touch in Windows.
#include <ntddk.h>
#include <wdf.h>
#define RESHUB_USE_HELPER_ROUTINES
#include <reshub.h>
#include <spb.h>
#include <gpio.h>

#define NREGS 11
#define REG_LDO3 0x05
#define LDO3_1V8 0x2C
#define REG_LDO1 0x03
#define LDO1_1V05 0x1C
#define REG_LDO6 0x08
#define LDO6_2V8 0x28
#define LDO6_2V9 0x2C
#define REG_LDO2 0x04
#define LDO2_1V1 0x20
#define REG_LDO5 0x07
#define LDO5_RESET 0x0E
#define LDO5_2V8 0x28
#define REG_LDO7 0x09
#define LDO7_2V8 0x28
#define REG_LDO4 0x06
#define LDO4_1V1 0x20
#define LDO4_1V2 0x28

typedef struct _DEVCTX {
    LARGE_INTEGER I2cId, GpioId;
    BOOLEAN HaveI2c, HaveGpio, PoweredByUs, Ldo1ByUs, Ldo6ByUs, MainByUs, MacroByUs;
    WDFIOTARGET Spb, Gpio;
} DEVCTX, *PDEVCTX;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEVCTX, GetCtx)

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD EvtAdd;
EVT_WDF_DEVICE_PREPARE_HARDWARE EvtPrepare;
EVT_WDF_DEVICE_RELEASE_HARDWARE EvtRelease;
EVT_WDF_DEVICE_D0_ENTRY EvtD0Entry;
EVT_WDF_DEVICE_D0_EXIT EvtD0Exit;

static void SaveULong(PCWSTR name, ULONG v)
{
    WDFKEY key; UNICODE_STRING n;
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &key))) return;
    RtlInitUnicodeString(&n, name);
    WdfRegistryAssignULong(key, &n, v);
    WdfRegistryClose(key);
}

static void SaveBinary(PCWSTR name, PVOID data, ULONG len)
{
    WDFKEY key; UNICODE_STRING n;
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &key))) return;
    RtlInitUnicodeString(&n, name);
    WdfRegistryAssignValue(key, &n, REG_BINARY, len, data);
    WdfRegistryClose(key);
}

static ULONG ReadParam(PCWSTR name)
{
    WDFKEY key; UNICODE_STRING n; ULONG v = 0;
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &key))) return 0;
    RtlInitUnicodeString(&n, name);
    if (!NT_SUCCESS(WdfRegistryQueryULong(key, &n, &v))) v = 0;
    WdfRegistryClose(key);
    return v;
}

// One I2C transaction: write the register address, then read len bytes (repeated start), via IOCTL_SPB_EXECUTE_SEQUENCE.
static NTSTATUS ReadRegs(WDFIOTARGET t, UCHAR reg, PUCHAR out, ULONG len)
{
    struct { SPB_TRANSFER_LIST List; SPB_TRANSFER_LIST_ENTRY Second; } seq;
    WDF_MEMORY_DESCRIPTOR md; ULONG_PTR got = 0; NTSTATUS st;
    RtlZeroMemory(&seq, sizeof(seq));
    SPB_TRANSFER_LIST_INIT(&seq.List, 2);
    seq.List.Transfers[0] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(SpbTransferDirectionToDevice, 0, &reg, 1);
    seq.List.Transfers[1] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(SpbTransferDirectionFromDevice, 0, out, len);
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&md, &seq, sizeof(seq));
    st = WdfIoTargetSendIoctlSynchronously(t, NULL, IOCTL_SPB_EXECUTE_SEQUENCE, &md, NULL, NULL, &got);
    if (NT_SUCCESS(st) && got != 1 + len) st = STATUS_DEVICE_PROTOCOL_ERROR;
    return st;
}

static NTSTATUS WriteReg(WDFIOTARGET t, UCHAR reg, UCHAR val)
{
    UCHAR b[2] = { reg, val }; WDF_MEMORY_DESCRIPTOR md; ULONG_PTR got = 0; NTSTATUS st;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&md, b, sizeof(b));
    st = WdfIoTargetSendWriteSynchronously(t, NULL, &md, NULL, NULL, &got);
    if (NT_SUCCESS(st) && got != sizeof(b)) st = STATUS_DEVICE_PROTOCOL_ERROR;
    return st;
}

static NTSTATUS GpioWrite(WDFIOTARGET t, UCHAR v)
{
    WDF_MEMORY_DESCRIPTOR md; ULONG_PTR got = 0;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&md, &v, 1);
    return WdfIoTargetSendIoctlSynchronously(t, NULL, IOCTL_GPIO_WRITE_PINS, &md, NULL, NULL, &got);
}

static void SleepMs(ULONG ms)
{
    LARGE_INTEGER t; t.QuadPart = -10000LL * ms;
    KeDelayExecutionThread(KernelMode, FALSE, &t);
}

static NTSTATUS OpenTarget(WDFDEVICE dev, LARGE_INTEGER id, ACCESS_MASK acc, WDFIOTARGET* out)
{
    WDF_IO_TARGET_OPEN_PARAMS op; DECLARE_UNICODE_STRING_SIZE(path, RESOURCE_HUB_PATH_SIZE); NTSTATUS st;
    st = RESOURCE_HUB_CREATE_PATH_FROM_ID(&path, id.LowPart, id.HighPart);
    if (!NT_SUCCESS(st)) return st;
    st = WdfIoTargetCreate(dev, WDF_NO_OBJECT_ATTRIBUTES, out);
    if (!NT_SUCCESS(st)) return st;
    WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME(&op, &path, acc);
    st = WdfIoTargetOpen(*out, &op);
    if (!NT_SUCCESS(st)) { WdfObjectDelete(*out); *out = NULL; }
    return st;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    WDF_DRIVER_CONFIG cfg;
    WDF_DRIVER_CONFIG_INIT(&cfg, EvtAdd);
    return WdfDriverCreate(drv, reg, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
}

NTSTATUS EvtAdd(WDFDRIVER drv, PWDFDEVICE_INIT init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pp; WDF_OBJECT_ATTRIBUTES a; WDFDEVICE dev;
    UNREFERENCED_PARAMETER(drv);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pp);
    pp.EvtDevicePrepareHardware = EvtPrepare;
    pp.EvtDeviceReleaseHardware = EvtRelease;
    pp.EvtDeviceD0Entry = EvtD0Entry;
    pp.EvtDeviceD0Exit = EvtD0Exit;
    WdfDeviceInitSetPnpPowerEventCallbacks(init, &pp);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&a, DEVCTX);
    return WdfDeviceCreate(&init, &a, &dev);
}

NTSTATUS EvtPrepare(WDFDEVICE dev, WDFCMRESLIST raw, WDFCMRESLIST tr)
{
    PDEVCTX c = GetCtx(dev); ULONG i, n = WdfCmResourceListGetCount(tr); NTSTATUS st;
    UNREFERENCED_PARAMETER(raw);
    for (i = 0; i < n; i++) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR d = WdfCmResourceListGetDescriptor(tr, i);
        if (d->Type != CmResourceTypeConnection) continue;
        if (d->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_SERIAL && d->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C && !c->HaveI2c) {
            c->I2cId.LowPart = d->u.Connection.IdLowPart; c->I2cId.HighPart = (LONG)d->u.Connection.IdHighPart; c->HaveI2c = TRUE;
        }
        if (d->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_GPIO && d->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_GPIO_IO && !c->HaveGpio) {
            c->GpioId.LowPart = d->u.Connection.IdLowPart; c->GpioId.HighPart = (LONG)d->u.Connection.IdHighPart; c->HaveGpio = TRUE;
        }
    }
    SaveULong(L"HaveI2c", c->HaveI2c); SaveULong(L"HaveGpio", c->HaveGpio);
    if (!c->HaveI2c) return STATUS_NOT_FOUND;
    st = OpenTarget(dev, c->I2cId, GENERIC_READ | GENERIC_WRITE, &c->Spb);
    SaveULong(L"OpenStatus", (ULONG)st);
    return st;   // the GPIO is opened only when CamPower asks for it (exclusive pin)
}

NTSTATUS EvtRelease(WDFDEVICE dev, WDFCMRESLIST tr)
{
    PDEVCTX c = GetCtx(dev);
    UNREFERENCED_PARAMETER(tr);
    if (c->Gpio) { WdfIoTargetClose(c->Gpio); WdfObjectDelete(c->Gpio); c->Gpio = NULL; }
    if (c->Spb) { WdfIoTargetClose(c->Spb); WdfObjectDelete(c->Spb); c->Spb = NULL; }
    return STATUS_SUCCESS;
}

static void Dump(PDEVCTX c, PCWSTR name)
{
    UCHAR r[NREGS]; NTSTATUS st;
    RtlZeroMemory(r, sizeof(r));
    st = ReadRegs(c->Spb, 0x00, r, NREGS);
    if (NT_SUCCESS(st)) SaveBinary(name, r, NREGS);
}

static NTSTATUS ClearEnable(PDEVCTX c, UCHAR reg)
{
    UCHAR v = 0; NTSTATUS st = ReadRegs(c->Spb, reg, &v, 1);
    return NT_SUCCESS(st) ? WriteReg(c->Spb, reg, (UCHAR)(v & 0x7F)) : st;
}

static NTSTATUS FrontSupplyOff(PDEVCTX c)
{
    NTSTATUS st = STATUS_SUCCESS, s2;
    if (c->Ldo1ByUs) { st = ClearEnable(c, REG_LDO1); SleepMs(1); c->Ldo1ByUs = FALSE; }
    if (c->Ldo6ByUs) { s2 = ClearEnable(c, REG_LDO6); c->Ldo6ByUs = FALSE; if (NT_SUCCESS(st)) st = s2; }
    return st;
}

static NTSTATUS FrontSupplyOn(PDEVCTX c)
{
    UCHAR v1 = 0, v6 = 0; NTSTATUS st;
    st = ReadRegs(c->Spb, REG_LDO1, &v1, 1);
    if (NT_SUCCESS(st)) st = ReadRegs(c->Spb, REG_LDO6, &v6, 1);
    if (!NT_SUCCESS(st)) return st;
    if ((v1 & 0x3F) != LDO1_1V05 || ((v6 & 0x3F) != LDO6_2V8 && (v6 & 0x3F) != LDO6_2V9)) return STATUS_REVISION_MISMATCH;
    c->Ldo6ByUs = TRUE;   // set before the write: an unacknowledged write is switched off too
    st = WriteReg(c->Spb, REG_LDO6, (UCHAR)((v6 & 0x40) | 0x80 | LDO6_2V9));
    if (NT_SUCCESS(st)) {
        SleepMs(1);
        c->Ldo1ByUs = TRUE;
        st = WriteReg(c->Spb, REG_LDO1, (UCHAR)(v1 | 0x80));
    }
    SleepMs(1);
    if (!NT_SUCCESS(st)) FrontSupplyOff(c);
    return st;
}

static NTSTATUS MainSupplyOff(PDEVCTX c)
{
    NTSTATUS st, s2;
    st = ClearEnable(c, REG_LDO5); SleepMs(1);
    s2 = ClearEnable(c, REG_LDO7); if (NT_SUCCESS(st)) st = s2;
    s2 = ClearEnable(c, REG_LDO2); if (NT_SUCCESS(st)) st = s2;
    c->MainByUs = FALSE;
    return st;
}

static NTSTATUS MainSupplyOn(PDEVCTX c)
{
    UCHAR v2 = 0, v5 = 0, v7 = 0; NTSTATUS st;
    st = ReadRegs(c->Spb, REG_LDO2, &v2, 1);
    if (NT_SUCCESS(st)) st = ReadRegs(c->Spb, REG_LDO5, &v5, 1);
    if (NT_SUCCESS(st)) st = ReadRegs(c->Spb, REG_LDO7, &v7, 1);
    if (!NT_SUCCESS(st)) return st;
    if ((v2 & 0x3F) != LDO2_1V1 || (v7 & 0x3F) != LDO7_2V8 || ((v5 & 0x3F) != LDO5_RESET && (v5 & 0x3F) != LDO5_2V8)) return STATUS_REVISION_MISMATCH;
    c->MainByUs = TRUE;   // set before the first write: an unacknowledged write is switched off too
    st = WriteReg(c->Spb, REG_LDO2, (UCHAR)(v2 | 0x80));
    SleepMs(1);
    if (NT_SUCCESS(st)) { st = WriteReg(c->Spb, REG_LDO7, (UCHAR)(v7 | 0x80)); SleepMs(1); }
    if (NT_SUCCESS(st)) { st = WriteReg(c->Spb, REG_LDO5, (UCHAR)((v5 & 0x40) | 0x80 | LDO5_2V8)); SleepMs(1); }
    if (!NT_SUCCESS(st)) MainSupplyOff(c);
    return st;
}

static NTSTATUS MacroSupplyOff(PDEVCTX c)
{
    NTSTATUS st = ClearEnable(c, REG_LDO4);
    SleepMs(1);
    c->MacroByUs = FALSE;
    return st;
}

static NTSTATUS MacroSupplyOn(PDEVCTX c)
{
    UCHAR v = 0; NTSTATUS st = ReadRegs(c->Spb, REG_LDO4, &v, 1);
    if (!NT_SUCCESS(st)) return st;
    if ((v & 0x3F) != LDO4_1V1 && (v & 0x3F) != LDO4_1V2) return STATUS_REVISION_MISMATCH;
    c->MacroByUs = TRUE;   // set before the write: an unacknowledged write is switched off too
    st = WriteReg(c->Spb, REG_LDO4, (UCHAR)((v & 0x40) | 0x80 | LDO4_1V2));
    SleepMs(1);
    if (!NT_SUCCESS(st)) MacroSupplyOff(c);
    return st;
}

static NTSTATUS CamSupplyOn(WDFDEVICE dev, PDEVCTX c)
{
    UCHAR v = 0; NTSTATUS st;
    st = ReadRegs(c->Spb, REG_LDO3, &v, 1);
    if (!NT_SUCCESS(st)) return st;
    if ((v & 0x3F) != LDO3_1V8) return STATUS_REVISION_MISMATCH;   // not the 1.8 V we expect: do not switch on
    if (!c->HaveGpio) return STATUS_NOT_FOUND;
    if (!c->Gpio) {
        st = OpenTarget(dev, c->GpioId, GENERIC_READ | GENERIC_WRITE, &c->Gpio);
        if (!NT_SUCCESS(st)) return st;
    }
    st = WriteReg(c->Spb, REG_LDO3, (UCHAR)(v | 0x80));
    if (!NT_SUCCESS(st)) return st;
    c->PoweredByUs = TRUE;
    SleepMs(1);
    st = GpioWrite(c->Gpio, 1);
    SleepMs(2);
    return st;
}

static NTSTATUS CamSupplyOff(PDEVCTX c)
{
    UCHAR v = 0; NTSTATUS st = STATUS_SUCCESS, s2;
    if (c->Gpio) { st = GpioWrite(c->Gpio, 0); SleepMs(1); }
    s2 = ReadRegs(c->Spb, REG_LDO3, &v, 1);
    if (NT_SUCCESS(s2)) s2 = WriteReg(c->Spb, REG_LDO3, (UCHAR)(v & 0x7F));
    c->PoweredByUs = FALSE;
    return NT_SUCCESS(st) ? s2 : st;
}

NTSTATUS EvtD0Entry(WDFDEVICE dev, WDF_POWER_DEVICE_STATE prev)
{
    static ULONG count;
    PDEVCTX c = GetCtx(dev); UCHAR r[NREGS]; NTSTATUS st;
    UNREFERENCED_PARAMETER(prev);
    RtlZeroMemory(r, sizeof(r));
    st = ReadRegs(c->Spb, 0x00, r, NREGS);
    SaveULong(L"ReadStatus", (ULONG)st);
    SaveULong(L"ReadCount", ++count);
    SaveULong(L"Version", 0x0104);
    if (NT_SUCCESS(st)) { SaveULong(L"ChipId", r[0]); SaveBinary(L"Regs", r, NREGS); }
    if (NT_SUCCESS(st) && r[0] == 0x02 && ReadParam(L"CamPower") == 1) {
        if (ReadParam(L"CamPowerFront") == 1) SaveULong(L"FrontStatus", (ULONG)FrontSupplyOn(c));
        SaveULong(L"FrontOn", c->Ldo1ByUs ? 1 : 0);
        st = CamSupplyOn(dev, c);
        SaveULong(L"PowerStatus", (ULONG)st);
        SaveULong(L"PowerOn", c->PoweredByUs ? 1 : 0);
        if (NT_SUCCESS(st) && ReadParam(L"CamPowerMain") == 1) SaveULong(L"MainStatus", (ULONG)MainSupplyOn(c));
        SaveULong(L"MainOn", c->MainByUs ? 1 : 0);
        if (NT_SUCCESS(st) && ReadParam(L"CamPowerMacro") == 1) SaveULong(L"MacroStatus", (ULONG)MacroSupplyOn(c));
        SaveULong(L"MacroOn", c->MacroByUs ? 1 : 0);
        Dump(c, L"RegsAfter");
    } else {
        SaveULong(L"PowerOn", 0); SaveULong(L"FrontOn", 0); SaveULong(L"MainOn", 0); SaveULong(L"MacroOn", 0);
    }
    return STATUS_SUCCESS;   // never fail the device
}

NTSTATUS EvtD0Exit(WDFDEVICE dev, WDF_POWER_DEVICE_STATE target)
{
    PDEVCTX c = GetCtx(dev);
    UNREFERENCED_PARAMETER(target);
    if (c->MacroByUs) { SaveULong(L"MacroOffStatus", (ULONG)MacroSupplyOff(c)); SaveULong(L"MacroOn", 0); }
    if (c->MainByUs) { SaveULong(L"MainOffStatus", (ULONG)MainSupplyOff(c)); SaveULong(L"MainOn", 0); }
    if (c->PoweredByUs) { SaveULong(L"PowerOffStatus", (ULONG)CamSupplyOff(c)); SaveULong(L"PowerOn", 0); }
    if (c->Ldo1ByUs || c->Ldo6ByUs) { SaveULong(L"FrontOffStatus", (ULONG)FrontSupplyOff(c)); SaveULong(L"FrontOn", 0); }
    return STATUS_SUCCESS;
}
