// USB OTG: polls the Type-C state and switches the 5 V boost for an attached device (logic in otg_logic.c).
// HKLM\SYSTEM\CurrentControlSet\Services\SM5714Pmic\Parameters:
//   OtgEnable (DWORD)   missing or 0: only watch the port, 1: switch VBUS on for devices; read when the device starts
//   OtgCcStatus, OtgBoost, OtgLastError, OtgHasMuic     written by the driver when they change
// AFC (9 V from a Samsung adapter, logic in afc_logic.c), same key, read when the device starts:
//   AfcEnable (DWORD)   missing or 0: only read the charger type, 1: ask the adapter for 9 V
//   AfcInputMa          input current at 9 V, default 1650, 500..1650
//   AfcChargeMa         battery charge current at 9 V, default 2100, 500..2900
//   AfcState (0 idle, 1 waiting, 2 at 9 V, 3 refused until unplug), AfcVbusMv, AfcDevType (DEVICETYPE1 | DEVICETYPE2 << 8),
//   AfcLastError, AfcRetries     written by the driver when they change
// Torch (v4, logic in torch_logic.c), same key:
//   TorchOn (DWORD)     1: light, anything else: dark; read every poll (set by the service m52phone); put to 0 when the device starts
//   TorchLevel          current 1..8 (code 0..7), default 8 as in the Linux port; read when the device starts
//   TorchState (0 off, 1 on, 2 on with its own boost, 4 on from the OTG boost of a USB device (v5; v4 gave 3 = blocked)), TorchLastError     written when they change
// v7 camera flash (logic TorchFlash in torch_logic.c), requested by the driver m52flash with IOCTL_M52_SM5714_FLASH
// (internal device control, interface GUID_M52_SM5714_FLASH). LedLock keeps the poll, the request and the flash timer apart.
//   FlashLevel (0 off, 1 low, 2 high)     written when it changes (from the poll)
#include "..\Common\registers.h"
#include "..\Common\spbhelper.h"
#include "typec.h"

static ULONG DebugLevel = 100;
static ULONG DebugCatagories = DBG_INIT | DBG_PNP | DBG_IOCTL;

#define POLL_IDLE_MS    1000
#define POLL_BOOST_MS   250     // notice a detach quickly while VBUS is on

typedef struct _TYPEC_TIMER_CONTEXT { PDEVICE_CONTEXT Device; } TYPEC_TIMER_CONTEXT;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(TYPEC_TIMER_CONTEXT, GetTypecTimerContext)

static int IoRead(void* Context, int Chip, unsigned char Reg, unsigned char* Value)
{
    return (int)read_reg((PDEVICE_CONTEXT)Context, (unsigned long)Chip, Reg, Value);
}

static int IoWrite(void* Context, int Chip, unsigned char Reg, unsigned char Value)
{
    return (int)write_reg((PDEVICE_CONTEXT)Context, (unsigned long)Chip, Reg, Value);
}

static VOID AfcSleep(void* Context, unsigned int Ms)
{
    LARGE_INTEGER interval;
    UNREFERENCED_PARAMETER(Context);
    interval.QuadPart = -10000LL * Ms;
    KeDelayExecutionThread(KernelMode, FALSE, &interval);
}

static VOID PublishAfc(_In_ PDEVICE_CONTEXT pDevice)
{
    DECLARE_CONST_UNICODE_STRING(nameState, L"AfcState");
    DECLARE_CONST_UNICODE_STRING(nameVbus, L"AfcVbusMv");
    DECLARE_CONST_UNICODE_STRING(nameDev, L"AfcDevType");
    DECLARE_CONST_UNICODE_STRING(nameError, L"AfcLastError");
    DECLARE_CONST_UNICODE_STRING(nameRetries, L"AfcRetries");
    AFC_STATE* a = &pDevice->Afc;
    ULONG dev = a->Dev1 | ((ULONG)a->Dev2 << 8);
    ULONG state = (ULONG)a->State | ((ULONG)a->Retries << 8);
    WDFKEY key;

    if (!a->HasMuic)
        return;
    if (pDevice->AfcPublished && state == pDevice->AfcLastState && a->VbusMv == pDevice->AfcLastVbus &&
        dev == pDevice->AfcLastDev && a->LastError == pDevice->AfcLastError)
        return;
    pDevice->AfcPublished = TRUE;
    pDevice->AfcLastState = state;
    pDevice->AfcLastVbus = a->VbusMv;
    pDevice->AfcLastDev = dev;
    pDevice->AfcLastError = a->LastError;
    Print(DEBUG_LEVEL_INFO, DBG_IOCTL, "AFC: state %d, VBUS %u mV, type 0x%04x, error 0x%08x\n", a->State, a->VbusMv, dev, a->LastError);
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key)))
        return;
    (void)WdfRegistryAssignULong(key, &nameState, (ULONG)a->State);
    (void)WdfRegistryAssignULong(key, &nameVbus, a->VbusMv);
    (void)WdfRegistryAssignULong(key, &nameDev, dev);
    (void)WdfRegistryAssignULong(key, &nameError, (ULONG)a->LastError);
    (void)WdfRegistryAssignULong(key, &nameRetries, (ULONG)a->Retries);
    WdfRegistryClose(key);
}

static ULONG Clamp(ULONG v, ULONG lo, ULONG hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static VOID PublishState(_In_ PDEVICE_CONTEXT pDevice, _In_ int Error)
{
    DECLARE_CONST_UNICODE_STRING(nameCc, L"OtgCcStatus");
    DECLARE_CONST_UNICODE_STRING(nameBoost, L"OtgBoost");
    DECLARE_CONST_UNICODE_STRING(nameError, L"OtgLastError");
    DECLARE_CONST_UNICODE_STRING(nameMuic, L"OtgHasMuic");
    ULONG state = pDevice->Otg.CcStatus | (pDevice->Otg.BoostOn ? 0x100UL : 0);
    WDFKEY key;

    if (pDevice->OtgPublished && state == pDevice->OtgLastState && Error == pDevice->OtgLastError)
        return;
    pDevice->OtgPublished = TRUE;
    pDevice->OtgLastState = state;
    pDevice->OtgLastError = Error;
    Print(DEBUG_LEVEL_INFO, DBG_IOCTL, "OTG: CC_STATUS 0x%02x, boost %d, error 0x%08x\n",
        pDevice->Otg.CcStatus, pDevice->Otg.BoostOn, Error);
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key)))
        return;
    (void)WdfRegistryAssignULong(key, &nameCc, pDevice->Otg.CcStatus);
    (void)WdfRegistryAssignULong(key, &nameBoost, pDevice->Otg.BoostOn ? 1 : 0);
    (void)WdfRegistryAssignULong(key, &nameError, (ULONG)Error);
    (void)WdfRegistryAssignULong(key, &nameMuic, pDevice->Otg.HasMuic ? 1 : 0);
    WdfRegistryClose(key);
}

static VOID PublishTorch(_In_ PDEVICE_CONTEXT pDevice, _In_ int Error)
{
    DECLARE_CONST_UNICODE_STRING(nameState, L"TorchState");
    DECLARE_CONST_UNICODE_STRING(nameError, L"TorchLastError");
    WDFKEY key;

    if (pDevice->TorchPublished && (ULONG)pDevice->Torch.State == pDevice->TorchLastState && Error == pDevice->TorchLastError)
        return;
    pDevice->TorchPublished = TRUE;
    pDevice->TorchLastState = (ULONG)pDevice->Torch.State;
    pDevice->TorchLastError = Error;
    Print(DEBUG_LEVEL_INFO, DBG_IOCTL, "Torch: state %d, error 0x%08x\n", pDevice->Torch.State, Error);
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key)))
        return;
    (void)WdfRegistryAssignULong(key, &nameState, (ULONG)pDevice->Torch.State);
    (void)WdfRegistryAssignULong(key, &nameError, (ULONG)Error);
    WdfRegistryClose(key);
}

static int TorchWanted(void)
{
    DECLARE_CONST_UNICODE_STRING(nameOn, L"TorchOn");
    ULONG on = 0;
    WDFKEY key;
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_QUERY_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key)))
        return 0;
    if (!NT_SUCCESS(WdfRegistryQueryULong(key, &nameOn, &on)))
        on = 0;
    WdfRegistryClose(key);
    return on == 1;
}

static VOID PublishFlash(_In_ PDEVICE_CONTEXT pDevice)
{
    DECLARE_CONST_UNICODE_STRING(nameLevel, L"FlashLevel");
    ULONG level = (ULONG)pDevice->Torch.FlashLevel;
    WDFKEY key;
    if (pDevice->FlashPublished && level == pDevice->FlashLastPublished)
        return;
    pDevice->FlashPublished = TRUE;
    pDevice->FlashLastPublished = level;
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key)))
        return;
    (void)WdfRegistryAssignULong(key, &nameLevel, level);
    WdfRegistryClose(key);
}

static int FlashNoHigh(_In_ PDEVICE_CONTEXT pDevice)
{
    return pDevice->Afc.State == AFC_HV || pDevice->Afc.VbusMv > 5500;    // Samsung drops AFC to 5 V for the flash; we use low instead
}

// Called with LedLock held.
static VOID FlashExpire(_In_ PDEVICE_CONTEXT pDevice, _In_ const OTG_IO* io)
{
    ULONGLONG age = (KeQueryInterruptTime() - pDevice->FlashSetTime) / 10000;      // ms
    if (pDevice->Torch.FlashLevel == FLASH_OFF)
        return;
    ULONGLONG high = (KeQueryInterruptTime() - pDevice->FlashHighSince) / 10000;  // ms since HIGH started (refreshes do not extend it)
    if (age >= M52FLASH_REFRESH_MS || (pDevice->Torch.FlashLevel == FLASH_HIGH && high >= M52FLASH_HIGH_MAX_MS)) {
        Print(DEBUG_LEVEL_INFO, DBG_IOCTL, "Flash: level %d off after %llu ms\n", pDevice->Torch.FlashLevel, age);
        (void)TorchFlash(&pDevice->Torch, io, FLASH_OFF, pDevice->Otg.BoostOn, 1);
    }
}

static EVT_WDF_TIMER TypecTimer;
static VOID TypecTimer(_In_ WDFTIMER Timer)
{
    PDEVICE_CONTEXT pDevice = GetTypecTimerContext(Timer)->Device;
    OTG_IO io = { pDevice, IoRead, IoWrite };
    AFC_IO afcIo = { pDevice, IoRead, IoWrite, AfcSleep };
    int torchRc;

    if (pDevice->OtgStopping)
        return;
    WdfWaitLockAcquire(pDevice->LedLock, NULL);
    FlashExpire(pDevice, &io);
    if (pDevice->Torch.FlashLevel == FLASH_LOW)               // v7: the camera owns the LED; keep its supply right
        torchRc = TorchFlash(&pDevice->Torch, &io, FLASH_LOW, pDevice->Otg.BoostOn, 1);
    else if (pDevice->Torch.FlashLevel == FLASH_HIGH)
        torchRc = 0;                                          // FlashTimer ends it
    else if (pDevice->Torch.FlashCurSaved)                    // an earlier flash switch-off failed: again
        torchRc = TorchFlash(&pDevice->Torch, &io, FLASH_OFF, pDevice->Otg.BoostOn, 1);
    else
        torchRc = TorchPoll(&pDevice->Torch, &io, TorchWanted(), pDevice->Otg.BoostOn);     // first: it gives the boost back to a new USB device
    PublishTorch(pDevice, torchRc);
    PublishFlash(pDevice);
    PublishState(pDevice, OtgPoll(&pDevice->Otg, &io));
    if (!pDevice->OtgStopping) {
        (void)AfcPoll(&pDevice->Afc, &afcIo, !pDevice->Otg.BoostOn && (pDevice->Otg.CcStatus & 0x07) == 0x01);
        PublishAfc(pDevice);
    }
    WdfWaitLockRelease(pDevice->LedLock);
    if (!pDevice->OtgStopping)
        WdfTimerStart(Timer, WDF_REL_TIMEOUT_IN_MS(pDevice->Otg.BoostOn ? POLL_BOOST_MS : POLL_IDLE_MS));
}

static EVT_WDF_TIMER FlashTimerFn;
static VOID FlashTimerFn(_In_ WDFTIMER Timer)
{
    PDEVICE_CONTEXT pDevice = GetTypecTimerContext(Timer)->Device;
    OTG_IO io = { pDevice, IoRead, IoWrite };
    WdfWaitLockAcquire(pDevice->LedLock, NULL);
    FlashExpire(pDevice, &io);
    WdfWaitLockRelease(pDevice->LedLock);
}

// IOCTL_M52_SM5714_FLASH, PASSIVE_LEVEL (internal device control from m52flash's work item).
NTSTATUS TypecFlashRequest(_In_ PDEVICE_CONTEXT pDevice, _In_ ULONG Level, _Out_ ULONG* Actual)
{
    OTG_IO io = { pDevice, IoRead, IoWrite };
    int rc;
    BOOLEAN startTimer;

    *Actual = FLASH_OFF;
    if (Level > FLASH_HIGH)
        return STATUS_INVALID_PARAMETER;
    if (pDevice->OtgStopping || pDevice->SpbContextCount <= OTG_TYPEC || KeGetCurrentIrql() != PASSIVE_LEVEL)
        return STATUS_DEVICE_NOT_READY;
    WdfWaitLockAcquire(pDevice->LedLock, NULL);
    if (pDevice->OtgStopping) {
        WdfWaitLockRelease(pDevice->LedLock);
        return STATUS_DEVICE_NOT_READY;
    }
    {
        int wasHigh = pDevice->Torch.FlashLevel == FLASH_HIGH;
        rc = TorchFlash(&pDevice->Torch, &io, (int)Level, pDevice->Otg.BoostOn, FlashNoHigh(pDevice));
        pDevice->FlashSetTime = KeQueryInterruptTime();
        *Actual = (ULONG)pDevice->Torch.FlashLevel;
        startTimer = *Actual == FLASH_HIGH && !wasHigh;
        if (startTimer)
            pDevice->FlashHighSince = pDevice->FlashSetTime;
    }
    WdfWaitLockRelease(pDevice->LedLock);
    if (startTimer)
        WdfTimerStart(pDevice->FlashTimer, WDF_REL_TIMEOUT_IN_MS(M52FLASH_HIGH_MAX_MS + 20));
    Print(DEBUG_LEVEL_INFO, DBG_IOCTL, "Flash: want %lu, set %lu, rc 0x%08x\n", Level, *Actual, rc);
    return rc ? STATUS_IO_DEVICE_ERROR : STATUS_SUCCESS;
}

NTSTATUS TypecCreate(_In_ PDEVICE_CONTEXT pDevice)
{
    WDF_TIMER_CONFIG config;
    WDF_OBJECT_ATTRIBUTES attributes;
    NTSTATUS status;

    WDF_TIMER_CONFIG_INIT(&config, TypecTimer);
    config.AutomaticSerialization = FALSE;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attributes, TYPEC_TIMER_CONTEXT);
    attributes.ParentObject = pDevice->FxDevice;
    attributes.ExecutionLevel = WdfExecutionLevelPassive;   // I2C transfers wait
    status = WdfTimerCreate(&config, &attributes, &pDevice->OtgTimer);
    if (!NT_SUCCESS(status))
        return status;
    GetTypecTimerContext(pDevice->OtgTimer)->Device = pDevice;

    WDF_TIMER_CONFIG_INIT(&config, FlashTimerFn);         // v7
    config.AutomaticSerialization = FALSE;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attributes, TYPEC_TIMER_CONTEXT);
    attributes.ParentObject = pDevice->FxDevice;
    attributes.ExecutionLevel = WdfExecutionLevelPassive;
    status = WdfTimerCreate(&config, &attributes, &pDevice->FlashTimer);
    if (!NT_SUCCESS(status))
        return status;
    GetTypecTimerContext(pDevice->FlashTimer)->Device = pDevice;

    WDF_OBJECT_ATTRIBUTES_INIT(&attributes);
    attributes.ParentObject = pDevice->FxDevice;
    return WdfWaitLockCreate(&attributes, &pDevice->LedLock);
}

// Errors here must not stop the device: charging has to keep working without OTG.
VOID TypecStart(_In_ PDEVICE_CONTEXT pDevice)
{
    DECLARE_CONST_UNICODE_STRING(nameEnable, L"OtgEnable");
    DECLARE_CONST_UNICODE_STRING(nameAfc, L"AfcEnable");
    DECLARE_CONST_UNICODE_STRING(nameAfcIn, L"AfcInputMa");
    DECLARE_CONST_UNICODE_STRING(nameAfcChg, L"AfcChargeMa");
    DECLARE_CONST_UNICODE_STRING(nameTorchOn, L"TorchOn");
    DECLARE_CONST_UNICODE_STRING(nameTorchLevel, L"TorchLevel");
    OTG_IO io = { pDevice, IoRead, IoWrite };
    ULONG enable = 0, afc = 0, afcIn = 1650, afcChg = 2100, torchLevel = 8;
    WDFKEY key;
    int rc;

    if (pDevice->SpbContextCount <= OTG_TYPEC)
        return;
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_QUERY_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key))) {
        if (!NT_SUCCESS(WdfRegistryQueryULong(key, &nameEnable, &enable)))
            enable = 0;
        if (!NT_SUCCESS(WdfRegistryQueryULong(key, &nameAfc, &afc)))
            afc = 0;
        if (!NT_SUCCESS(WdfRegistryQueryULong(key, &nameAfcIn, &afcIn)))
            afcIn = 1650;
        if (!NT_SUCCESS(WdfRegistryQueryULong(key, &nameAfcChg, &afcChg)))
            afcChg = 2100;
        if (!NT_SUCCESS(WdfRegistryQueryULong(key, &nameTorchLevel, &torchLevel)))
            torchLevel = 8;
        WdfRegistryClose(key);
    }
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key))) {
        (void)WdfRegistryAssignULong(key, &nameTorchOn, 0);      // no light by itself after a start
        WdfRegistryClose(key);
    }
    RtlZeroMemory(&pDevice->Torch, sizeof(pDevice->Torch));
    pDevice->Torch.Code = (int)Clamp(torchLevel, 1, 8) - 1;
    pDevice->TorchPublished = FALSE;
    pDevice->FlashPublished = FALSE;
    RtlZeroMemory(&pDevice->Afc, sizeof(pDevice->Afc));
    pDevice->Afc.Allowed = afc == 1;
    pDevice->Afc.HasMuic = pDevice->SpbContextCount > OTG_MUIC;
    pDevice->Afc.DefInputMa = pDevice->InputCurrentLimit;
    pDevice->Afc.DefChargeMa = pDevice->ChargingCurrent;
    pDevice->Afc.HvInputMa = Clamp(afcIn, 500, 1650);        // adapter limit 1.65 A at 9 V
    pDevice->Afc.HvChargeMa = Clamp(afcChg, 500, 2900);      // Samsung maximum for this phone
    AfcInit(&pDevice->Afc);
    pDevice->AfcPublished = FALSE;
    Print(DEBUG_LEVEL_INFO, DBG_INIT, "AFC: enable %lu, input %lu mA, charge %lu mA\n", afc, pDevice->Afc.HvInputMa, pDevice->Afc.HvChargeMa);
    RtlZeroMemory(&pDevice->Otg, sizeof(pDevice->Otg));
    pDevice->Otg.Allowed = enable == 1;
    pDevice->Otg.HasMuic = pDevice->SpbContextCount > OTG_MUIC;
    pDevice->OtgPublished = FALSE;
    rc = OtgInit(&pDevice->Otg, &io);
    Print(DEBUG_LEVEL_INFO, DBG_INIT, "OTG: enable %lu, MUIC %d, init 0x%08x\n", enable, pDevice->Otg.HasMuic, rc);
    pDevice->OtgStopping = FALSE;
    WdfTimerStart(pDevice->OtgTimer, WDF_REL_TIMEOUT_IN_MS(POLL_IDLE_MS));
}

VOID TypecStop(_In_ PDEVICE_CONTEXT pDevice)
{
    OTG_IO io = { pDevice, IoRead, IoWrite };
    AFC_IO afcIo = { pDevice, IoRead, IoWrite, AfcSleep };
    int i;

    pDevice->OtgStopping = TRUE;
    WdfTimerStop(pDevice->OtgTimer, TRUE);
    WdfTimerStop(pDevice->OtgTimer, TRUE);      // in case the callback re-armed the timer during the first call
    WdfTimerStop(pDevice->FlashTimer, TRUE);
    WdfWaitLockAcquire(pDevice->LedLock, NULL);    // a flash request in progress finishes first
    for (i = 0; i < 3 && TorchFlash(&pDevice->Torch, &io, FLASH_OFF, pDevice->Otg.BoostOn, 1); i++)
        ;
    WdfWaitLockRelease(pDevice->LedLock);
    for (i = 0; i < 3 && TorchOff(&pDevice->Torch, &io); i++)
        ;
    for (i = 0; i < 3 && OtgOff(&pDevice->Otg, &io); i++)
        ;
    (void)AfcStop(&pDevice->Afc, &afcIo);        // back to 5 V before shutdown or a driver change
}
