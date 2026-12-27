/*
 * M52: "reboot to recovery (TWRP)" from Windows. MIT.
 *
 * Windows "shutdown /r /fw" sets the OsIndications bit EFI_OS_INDICATIONS_BOOT_TO_FW_UI and calls ResetSystem at
 * runtime. This runtime driver wraps gRT->ResetSystem: at OS runtime (EfiAtRuntime) with that bit set it clears the
 * bit (so the next normal boot is not sent to the UEFI menu) and resets with the Qualcomm reset data
 * {L"RESET_PARAM", RECOVERY_MODE = 0x01}, the same call ABL uses for "fastboot reboot recovery"
 * (QcomModulePkg ShutdownServices.c RebootDevice). The Qualcomm ResetRuntimeDxe stores that reboot reason in the PMIC
 * (PMK8350 SDAM2 0x7148, recovery = 0x01, also used by the mainline M52 DT); the Samsung bootloader then starts recovery.
 * Before ExitBootServices nothing changes: the UEFI menu itself uses BOOT_TO_FW_UI to enter the front page.
 * v2: v1 (PMIC reason + cold reset) still booted Windows. Now also the mechanism that works on mainline M52: Samsung
 * restart_reason in IMEM (0x146AA000 + 0x65C) = 0x77665502 followed by a WARM reset. The IMEM cookie page is marked
 * EFI_MEMORY_RUNTIME so the OS maps it for runtime services.
 */
#include <Uefi.h>
#include <Guid/GlobalVariable.h>
#include <Guid/EventGroup.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UefiRuntimeLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/IoLib.h>

#define M52_RECOVERY_MODE  0x01
#define M52_IMEM_PAGE      0x146AA000ULL
#define M52_RESTART_REASON 0x65C
#define M52_RR_RECOVERY    0x77665502

#pragma pack(1)
typedef struct {
  CHAR16    DataBuffer[12];
  UINT8     Bdata;
} M52_RESET_DATA;
#pragma pack()

STATIC EFI_RESET_SYSTEM  mOrigReset;
STATIC EFI_EVENT         mVirtualEvent;
STATIC UINTN             mRestartReason;
STATIC M52_RESET_DATA    mRecoveryData = {
  { L'R', L'E', L'S', L'E', L'T', L'_', L'P', L'A', L'R', L'A', L'M', L'\0' }, M52_RECOVERY_MODE
};

STATIC VOID
EFIAPI
M52ResetSystem (
  IN EFI_RESET_TYPE  ResetType,
  IN EFI_STATUS      ResetStatus,
  IN UINTN           DataSize,
  IN VOID            *ResetData OPTIONAL
  )
{
  UINT64      OsIndications;
  UINTN       Size;
  UINT32      Attr;
  EFI_STATUS  Status;

  if (EfiAtRuntime () && ((ResetType == EfiResetCold) || (ResetType == EfiResetWarm))) {
    OsIndications = 0;
    Size          = sizeof (OsIndications);
    Status        = EfiGetVariable (L"OsIndications", &gEfiGlobalVariableGuid, &Attr, &Size, &OsIndications);
    if (!EFI_ERROR (Status) && (Size == sizeof (OsIndications)) &&
        ((OsIndications & EFI_OS_INDICATIONS_BOOT_TO_FW_UI) != 0))
    {
      OsIndications &= ~((UINT64)EFI_OS_INDICATIONS_BOOT_TO_FW_UI);
      EfiSetVariable (L"OsIndications", &gEfiGlobalVariableGuid, Attr, sizeof (OsIndications), &OsIndications);
      if (mRestartReason != 0) {
        MmioWrite32 (mRestartReason, M52_RR_RECOVERY);
      }

      mOrigReset (EfiResetWarm, EFI_SUCCESS, sizeof (mRecoveryData), &mRecoveryData);
    }
  }

  mOrigReset (ResetType, ResetStatus, DataSize, ResetData);
}

STATIC VOID
EFIAPI
OnVirtualAddressChange (IN EFI_EVENT Event, IN VOID *Context)
{
  EfiConvertPointer (0x0, (VOID **)&mOrigReset);
  if (mRestartReason != 0) {
    EfiConvertPointer (0x0, (VOID **)&mRestartReason);
  }
}

EFI_STATUS
EFIAPI
M52RebootModeEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  UINT32      Crc;
  EFI_STATUS  Status;

  if ((gRT->ResetSystem == NULL) || (gRT->ResetSystem == M52ResetSystem)) {
    return EFI_UNSUPPORTED;
  }

  Status = gBS->CreateEventEx (
                  EVT_NOTIFY_SIGNAL,
                  TPL_NOTIFY,
                  OnVirtualAddressChange,
                  NULL,
                  &gEfiEventVirtualAddressChangeGuid,
                  &mVirtualEvent
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  {
    EFI_GCD_MEMORY_SPACE_DESCRIPTOR  Desc;

    if (!EFI_ERROR (gDS->GetMemorySpaceDescriptor (M52_IMEM_PAGE, &Desc)) &&
        (Desc.GcdMemoryType == EfiGcdMemoryTypeMemoryMappedIo))
    {
      gDS->SetMemorySpaceCapabilities (M52_IMEM_PAGE, SIZE_4KB, Desc.Capabilities | EFI_MEMORY_UC | EFI_MEMORY_RUNTIME);
      if (!EFI_ERROR (gDS->SetMemorySpaceAttributes (M52_IMEM_PAGE, SIZE_4KB, EFI_MEMORY_UC | EFI_MEMORY_RUNTIME))) {
        mRestartReason = (UINTN)(M52_IMEM_PAGE + M52_RESTART_REASON);
      }
    }

    DEBUG ((DEBUG_ERROR, "[M52] reboot-mode: IMEM restart_reason %a\n", mRestartReason != 0 ? "runtime-mapped" : "NOT available"));
  }

  mOrigReset       = gRT->ResetSystem;
  gRT->ResetSystem = M52ResetSystem;
  gRT->Hdr.CRC32   = 0;
  Crc              = 0;
  gBS->CalculateCrc32 (gRT, gRT->Hdr.HeaderSize, &Crc);
  gRT->Hdr.CRC32 = Crc;
  DEBUG ((DEBUG_ERROR, "[M52] reboot-mode: shutdown /r /fw from the OS -> recovery\n"));
  return EFI_SUCCESS;
}
