/*
 * M52 diagnostic: pause before a reset while UEFI is running, so that the last log lines can be photographed. MIT.
 * gRT->ResetSystem is wrapped as soon as the Reset architectural protocol exists; the wrapper prints the reset type
 * and the optional reset string, waits 60 s and then calls the original. On ExitBootServices the original pointer is
 * put back (this driver lives in boot-services memory), so resets from the OS are not affected.
 */
#include <Uefi.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/Reset.h>

STATIC EFI_RESET_SYSTEM  mOrigReset;
STATIC EFI_EVENT         mNotify;
STATIC VOID              *mRegistration;

STATIC VOID
SetResetPointer (IN EFI_RESET_SYSTEM Fn)
{
  UINT32  Crc = 0;

  gRT->ResetSystem = Fn;
  gRT->Hdr.CRC32   = 0;
  gBS->CalculateCrc32 (gRT, gRT->Hdr.HeaderSize, &Crc);
  gRT->Hdr.CRC32 = Crc;
}

STATIC VOID
EFIAPI
PausedReset (
  IN EFI_RESET_TYPE  ResetType,
  IN EFI_STATUS      ResetStatus,
  IN UINTN           DataSize,
  IN VOID            *ResetData OPTIONAL
  )
{
  DEBUG ((DEBUG_ERROR, "[M52] ResetSystem type %d status %r: PAUSE 60 s, take a photo\n", ResetType, ResetStatus));
  if ((ResetData != NULL) && (DataSize >= sizeof (CHAR16))) {
    DEBUG ((DEBUG_ERROR, "[M52] reset string: %s\n", (CHAR16 *)ResetData));
  }

  gBS->Stall (60 * 1000 * 1000);
  DEBUG ((DEBUG_ERROR, "[M52] resetting now\n"));
  mOrigReset (ResetType, ResetStatus, DataSize, ResetData);
}

STATIC VOID
Hook (VOID)
{
  if ((mOrigReset == NULL) && (gRT->ResetSystem != NULL) && (gRT->ResetSystem != PausedReset)) {
    mOrigReset = gRT->ResetSystem;
    SetResetPointer (PausedReset);
    DEBUG ((DEBUG_ERROR, "[M52] reset pause armed\n"));
  }
}

STATIC VOID
EFIAPI
OnResetArch (IN EFI_EVENT Event, IN VOID *Context)
{
  VOID  *Iface;

  if (!EFI_ERROR (gBS->LocateProtocol (&gEfiResetArchProtocolGuid, NULL, &Iface))) {
    Hook ();
  }
}

STATIC VOID
EFIAPI
OnExitBootServices (IN EFI_EVENT Event, IN VOID *Context)
{
  if ((mOrigReset != NULL) && (gRT->ResetSystem == PausedReset)) {
    SetResetPointer (mOrigReset);
  }
}

EFI_STATUS
EFIAPI
M52ResetPauseEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_EVENT  Exit;
  VOID       *Iface;

  gBS->CreateEvent (EVT_SIGNAL_EXIT_BOOT_SERVICES, TPL_NOTIFY, OnExitBootServices, NULL, &Exit);
  if (!EFI_ERROR (gBS->LocateProtocol (&gEfiResetArchProtocolGuid, NULL, &Iface))) {
    Hook ();
  } else {
    gBS->CreateEvent (EVT_NOTIFY_SIGNAL, TPL_CALLBACK, OnResetArch, NULL, &mNotify);
    gBS->RegisterProtocolNotify (&gEfiResetArchProtocolGuid, mNotify, &mRegistration);
  }

  return EFI_SUCCESS;
}
