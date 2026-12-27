/*
 * M52: remove the TrustZone listeners of the firmware before Windows takes over the memory. MIT.
 *
 * UFSDxe registers listeners (RPMB 0x2000, GPT) with a buffer in boot services memory. ScmDxe removes them when the event
 * group c1e2200d-ef9d-448b-b646-cd6e5d2783e9 is signalled. The stock Qualcomm DXE core signals it in ExitBootServices(),
 * right after the ExitBootServices group and only when the memory map was accepted. The open DXE core used here does not,
 * so TrustZone kept the buffer and wrote an RPMB request into it about 60 s later, into memory owned by Windows.
 *
 * This driver signals the group at the same point. A RAM-only ACPI table "M52T" keeps what was registered before and what
 * was left after (nothing is written to any disk). Only ScmDxeLA listens to this group in this firmware.
 */
#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <IndustryStandard/Acpi.h>
#include <Protocol/AcpiTable.h>
#include <Protocol/AcpiSystemDescriptionTable.h>
#include <Protocol/LoadedImage.h>

// ScmDxeLA.efi of the M52: image size, the group GUID and the listener table (read only here)
#define SCM_IMAGE_SIZE   0xF000
#define SCM_GUID_OFFSET  0xD038
#define SCM_TABLE_OFFSET 0xD210
#define SCM_LISTENERS    10

typedef struct {
  UINT32    Id;
  UINT32    Pad;
  UINT64    Callback;
  UINT64    Context;
  UINT64    Buffer;
  UINT64    Size;
} SCM_LISTENER;

#pragma pack(1)
typedef struct {
  UINT32    Id;
  UINT32    Size;
  UINT64    Buffer;
} M52_TZ_ENTRY;

typedef struct {
  UINT32          Version;     // 1
  UINT32          ScmFound;    // 1: the listener table of ScmDxe was found
  UINT32          Signalled;   // 1: the group was signalled at ExitBootServices
  UINT32          AfterRan;    // 1: the check after the removal ran
  UINT32          Before;      // listeners registered before
  UINT32          After;       // listeners left in the table of ScmDxe
  UINT64          SignalStatus;
  M52_TZ_ENTRY    Entry[SCM_LISTENERS];
} M52_TZ_DIAG;

typedef struct {
  EFI_ACPI_DESCRIPTION_HEADER    Header;
  M52_TZ_DIAG                    Diag;
} M52_TZ_TABLE;
#pragma pack()

STATIC EFI_GUID      mRemoveGuid = {
  0xc1e2200d, 0xef9d, 0x448b, { 0xb6, 0x46, 0xcd, 0x6e, 0x5d, 0x27, 0x83, 0xe9 }
};
STATIC M52_TZ_DIAG   mDiag;
STATIC M52_TZ_TABLE  *mTable;
STATIC SCM_LISTENER  *mScm;
STATIC EFI_EVENT     mGroupEvent;
STATIC EFI_EVENT     mAfterEvent;
STATIC BOOLEAN       mTried;

STATIC VOID
DiagSave (VOID)
{
  UINT8  *P;
  UINT8  Sum;
  UINTN  I;

  if (mTable == NULL) {
    return;
  }

  CopyMem (&mTable->Diag, &mDiag, sizeof (mDiag));
  mTable->Header.Checksum = 0;
  for (P = (UINT8 *)mTable, Sum = 0, I = 0; I < sizeof (M52_TZ_TABLE); I++) {
    Sum = (UINT8)(Sum + P[I]);
  }

  mTable->Header.Checksum = (UINT8)(0 - Sum);
}

STATIC UINT32
CountListeners (IN BOOLEAN Record)
{
  UINT32  Count;
  UINTN   I;

  for (Count = 0, I = 0; mScm != NULL && I < SCM_LISTENERS; I++) {
    if (mScm[I].Id == 0) {
      continue;
    }

    if (Record) {
      mDiag.Entry[Count].Id     = mScm[I].Id;
      mDiag.Entry[Count].Size   = (UINT32)mScm[I].Size;
      mDiag.Entry[Count].Buffer = mScm[I].Buffer;
    }

    Count++;
  }

  return Count;
}

STATIC VOID
FindScm (VOID)
{
  EFI_HANDLE                 *Handles;
  EFI_LOADED_IMAGE_PROTOCOL  *Image;
  UINTN                      Count;
  UINTN                      I;

  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiLoadedImageProtocolGuid, NULL, &Count, &Handles))) {
    return;
  }

  for (I = 0; I < Count; I++) {
    if (EFI_ERROR (gBS->HandleProtocol (Handles[I], &gEfiLoadedImageProtocolGuid, (VOID **)&Image)) || (Image->ImageSize != SCM_IMAGE_SIZE)) {
      continue;
    }

    if (CompareMem ((UINT8 *)Image->ImageBase + SCM_GUID_OFFSET, &mRemoveGuid, sizeof (mRemoveGuid)) == 0) {
      mScm           = (SCM_LISTENER *)((UINT8 *)Image->ImageBase + SCM_TABLE_OFFSET);
      mDiag.ScmFound = 1;
      break;
    }
  }

  gBS->FreePool (Handles);
}

STATIC VOID
InstallTable (VOID)
{
  EFI_ACPI_TABLE_PROTOCOL  *AcpiTable;
  EFI_ACPI_SDT_PROTOCOL    *Sdt;
  EFI_ACPI_SDT_HEADER      *Hdr;
  EFI_ACPI_TABLE_VERSION   Version;
  M52_TZ_TABLE             Tpl;
  UINTN                    Key;
  UINTN                    Index;

  if (EFI_ERROR (gBS->LocateProtocol (&gEfiAcpiTableProtocolGuid, NULL, (VOID **)&AcpiTable)) ||
      EFI_ERROR (gBS->LocateProtocol (&gEfiAcpiSdtProtocolGuid, NULL, (VOID **)&Sdt)))
  {
    return;
  }

  ZeroMem (&Tpl, sizeof (Tpl));
  Tpl.Header.Signature = SIGNATURE_32 ('M', '5', '2', 'T');
  Tpl.Header.Length    = sizeof (Tpl);
  Tpl.Header.Revision  = 1;
  CopyMem (Tpl.Header.OemId, "M52   ", 6);
  Tpl.Header.OemTableId      = SIGNATURE_64 ('M', '5', '2', 'T', 'Z', 'L', 'S', 'T');
  Tpl.Header.OemRevision     = 1;
  Tpl.Header.CreatorId       = SIGNATURE_32 ('M', '5', '2', ' ');
  Tpl.Header.CreatorRevision = 1;
  if (EFI_ERROR (AcpiTable->InstallAcpiTable (AcpiTable, &Tpl, sizeof (Tpl), &Key))) {
    return;
  }

  for (Index = 0; !EFI_ERROR (Sdt->GetAcpiTable (Index, &Hdr, &Version, &Key)); Index++) {
    if (Hdr->Signature == Tpl.Header.Signature) {
      mTable = (M52_TZ_TABLE *)Hdr;
      return;
    }
  }
}

STATIC VOID
EFIAPI
OnReadyToBoot (IN EFI_EVENT Event, IN VOID *Context)
{
  if (mTried) {
    return;
  }

  mTried = TRUE;
  FindScm ();
  InstallTable ();
  DiagSave ();
}

STATIC VOID
EFIAPI
OnGroup (IN EFI_EVENT Event, IN VOID *Context)
{
}

// Runs behind the ScmDxe callback: both are TPL_CALLBACK and this one is queued later.
STATIC VOID
EFIAPI
OnAfter (IN EFI_EVENT Event, IN VOID *Context)
{
  mDiag.AfterRan = 1;
  mDiag.After    = CountListeners (FALSE);
  DiagSave ();
}

// Only called when the memory map was accepted, like in the stock core. No allocation here: the events exist already.
STATIC VOID
EFIAPI
OnExitBootServices (IN EFI_EVENT Event, IN VOID *Context)
{
  if (mDiag.Signalled != 0) {
    return;
  }

  mDiag.Before       = CountListeners (TRUE);
  mDiag.Signalled    = 1;
  mDiag.SignalStatus = gBS->SignalEvent (mGroupEvent);
  gBS->SignalEvent (mAfterEvent);
  DiagSave ();
}

EFI_STATUS
EFIAPI
M52TzListenerEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_STATUS  Status;
  EFI_EVENT   Event;

  mDiag.Version = 1;
  Status        = gBS->CreateEventEx (EVT_NOTIFY_SIGNAL, TPL_CALLBACK, OnGroup, NULL, &mRemoveGuid, &mGroupEvent);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = gBS->CreateEvent (EVT_NOTIFY_SIGNAL, TPL_CALLBACK, OnAfter, NULL, &mAfterEvent);
  if (EFI_ERROR (Status)) {
    gBS->CloseEvent (mGroupEvent);
    return Status;
  }

  Status = gBS->CreateEvent (EVT_SIGNAL_EXIT_BOOT_SERVICES, TPL_NOTIFY, OnExitBootServices, NULL, &Event);
  if (EFI_ERROR (Status)) {
    gBS->CloseEvent (mAfterEvent);
    gBS->CloseEvent (mGroupEvent);
    return Status;
  }

  EfiCreateEventReadyToBootEx (TPL_CALLBACK, OnReadyToBoot, NULL, &Event);   // diagnostics only
  return EFI_SUCCESS;
}
