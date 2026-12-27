/*
 * M52: "reboot to recovery (TWRP)" requested from Windows. MIT.
 *
 * v1/v2 wrapped gRT->ResetSystem at OS runtime and never fired: Windows on ARM64 resets through PSCI from the HAL, not
 * through the UEFI runtime service. v3 works at the next boot instead:
 *   Windows (m52-twrp.cmd) creates \EFI\m52\twrp.flg on the ESP and restarts normally.
 *   On ReadyToBoot (right before an OS is started) this driver looks for that file on every simple file system,
 *   DELETES it and, only if the delete succeeded, resets with the Qualcomm reset data {L"RESET_PARAM", RECOVERY_MODE 0x01},
 *   the call ABL uses for "fastboot reboot recovery" (QcomModulePkg ShutdownServices.c RebootDevice). The Qualcomm
 *   ResetRuntimeDxe stores the reason in the PMIC (SDAM2, recovery = 0x01), the Samsung bootloader then starts recovery.
 *   Samsung restart_reason in IMEM (0x146AA65C = 0x77665502, as on mainline M52) is written as well.
 * If the file cannot be deleted nothing happens (no reboot loop): the normal boot continues.
 */
#include <Uefi.h>
#include <Guid/EventGroup.h>
#include <Protocol/SimpleFileSystem.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UefiLib.h>

#define M52_RECOVERY_MODE    0x01
#define M52_RESTART_REASON   0x146AA65CULL
#define M52_RR_RECOVERY      0x77665502

// Debug builds: every [M52] line stays on the screen for 5 s so it can be photographed.
#ifdef MDEPKG_NDEBUG
#define M52_LOG(x)  do { } while (0)
#else
#define M52_LOG(x)  do { DEBUG (x); gBS->Stall (5 * 1000 * 1000); } while (0)
#endif

#pragma pack(1)
typedef struct {
  CHAR16    DataBuffer[12];
  UINT8     Bdata;
} M52_RESET_DATA;
#pragma pack()

STATIC CHAR16  mFlagPath[] = L"\\EFI\\m52\\twrp.flg";

STATIC BOOLEAN
TakeFlag (IN EFI_HANDLE Handle)
{
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
  EFI_FILE_PROTOCOL                *Root;
  EFI_FILE_PROTOCOL                *File;
  EFI_STATUS                       Status;

  if (EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs))) {
    return FALSE;
  }

  if (EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
    return FALSE;
  }

  Status = Root->Open (Root, &File, mFlagPath, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
  M52_LOG ((DEBUG_ERROR, "[M52] fs %p open twrp.flg: %r\n", Handle, Status));
  if (EFI_ERROR (Status)) {
    Root->Close (Root);
    return FALSE;
  }

  Status = File->Delete (File);   // closes the handle; EFI_WARN_DELETE_FAILURE if the file is still there
  Root->Close (Root);
  M52_LOG ((DEBUG_ERROR, "[M52] twrp.flg found, delete: %r\n", Status));
  return (Status == EFI_SUCCESS);
}

STATIC VOID
EFIAPI
OnReadyToBoot (IN EFI_EVENT Event, IN VOID *Context)
{
  EFI_HANDLE      *Handles;
  UINTN           Count;
  UINTN           Index;
  M52_RESET_DATA  Data = {
    { L'R', L'E', L'S', L'E', L'T', L'_', L'P', L'A', L'R', L'A', L'M', L'\0' }, M52_RECOVERY_MODE
  };

  M52_LOG ((DEBUG_ERROR, "[M52] ReadyToBoot: looking for twrp.flg\n"));
  // v3b: the event stays registered: ReadyToBoot is signalled for every boot attempt (MsBootPolicy tries devices in turn).
  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &Handles))) {
    return;
  }

  for (Index = 0; Index < Count; Index++) {
    if (TakeFlag (Handles[Index])) {
      gBS->FreePool (Handles);
      M52_LOG ((DEBUG_ERROR, "[M52] rebooting to recovery\n"));
      *(volatile UINT32 *)(UINTN)M52_RESTART_REASON = M52_RR_RECOVERY;
      // v4: v3b (PMIC reason + IMEM + COLD reset) came back to a normal boot. Mainline M52 reaches TWRP with the IMEM
      // restart_reason and a WARM reset (reboot=warm), so: IMEM magic + EfiResetWarm with the same Qualcomm reset data.
      M52_LOG ((DEBUG_ERROR, "[M52] v4: IMEM 0x146AA65C = %08x, warm reset\n", *(volatile UINT32 *)(UINTN)M52_RESTART_REASON));
      gRT->ResetSystem (EfiResetWarm, EFI_SUCCESS, sizeof (Data), &Data);
      return;
    }
  }

  gBS->FreePool (Handles);
}

EFI_STATUS
EFIAPI
M52RebootModeEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_EVENT  Event;

  M52_LOG ((DEBUG_ERROR, "[M52] reboot-mode v4 loaded\n"));
  return EfiCreateEventReadyToBootEx (TPL_CALLBACK, OnReadyToBoot, NULL, &Event);
}
