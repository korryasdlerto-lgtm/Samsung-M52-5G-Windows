// USB OTG: polls the Type-C state and switches the 5 V boost for an attached device (logic in otg_logic.c).
// HKLM\SYSTEM\CurrentControlSet\Services\SM5714Pmic\Parameters:
//   OtgEnable (DWORD)   missing or 0: only watch the port, 1: switch VBUS on for devices; read when the device starts
//   OtgCcStatus, OtgBoost, OtgLastError, OtgHasMuic     written by the driver when they change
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

static EVT_WDF_TIMER TypecTimer;
static VOID TypecTimer(_In_ WDFTIMER Timer)
{
    PDEVICE_CONTEXT pDevice = GetTypecTimerContext(Timer)->Device;
    OTG_IO io = { pDevice, IoRead, IoWrite };

    if (pDevice->OtgStopping)
        return;
    PublishState(pDevice, OtgPoll(&pDevice->Otg, &io));
    if (!pDevice->OtgStopping)
        WdfTimerStart(Timer, WDF_REL_TIMEOUT_IN_MS(pDevice->Otg.BoostOn ? POLL_BOOST_MS : POLL_IDLE_MS));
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
    if (NT_SUCCESS(status))
        GetTypecTimerContext(pDevice->OtgTimer)->Device = pDevice;
    return status;
}

// Errors here must not stop the device: charging has to keep working without OTG.
VOID TypecStart(_In_ PDEVICE_CONTEXT pDevice)
{
    DECLARE_CONST_UNICODE_STRING(nameEnable, L"OtgEnable");
    OTG_IO io = { pDevice, IoRead, IoWrite };
    ULONG enable = 0;
    WDFKEY key;
    int rc;

    if (pDevice->SpbContextCount <= OTG_TYPEC)
        return;
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_QUERY_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key))) {
        if (!NT_SUCCESS(WdfRegistryQueryULong(key, &nameEnable, &enable)))
            enable = 0;
        WdfRegistryClose(key);
    }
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
    int i;

    pDevice->OtgStopping = TRUE;
    WdfTimerStop(pDevice->OtgTimer, TRUE);
    WdfTimerStop(pDevice->OtgTimer, TRUE);      // in case the callback re-armed the timer during the first call
    for (i = 0; i < 3 && OtgOff(&pDevice->Otg, &io); i++)
        ;
}
