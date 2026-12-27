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
 * v7: the real cause: M52_LOG paused 5 s per line in RELEASE too (no MDEPKG_NDEBUG here). The pause is gone.
 * v6: v5f measured the cause of the slow boot: ReadyToBoot fires 6 times and every check took 15 s (two volumes without
 * partition info answer after a 5 s timeout each). Now only the ESP is opened, and only until it has been checked once.
 * Timing stays available in the RAM-only ACPI table "M52D" (m52diag3.exe).
 * v5: v4 made every normal boot ~3 minutes slower (proved by flashing the image without the driver). Now only the EFI
 * System Partition is looked at (EFI_PARTITION_INFO_PROTOCOL.System == 1) and the flag is first opened read-only; it is
 * reopened read/write only when it exists, to delete it.
 */
#include <Uefi.h>
#include <Guid/EventGroup.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/PartitionInfo.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/TimerLib.h>
#include <Library/BaseMemoryLib.h>
#include <IndustryStandard/Acpi.h>
#include <Protocol/AcpiTable.h>
#include <Protocol/AcpiSystemDescriptionTable.h>

#define M52_RECOVERY_MODE    0x01
#define M52_RESTART_REASON   0x146AA65CULL
#define M52_RR_RECOVERY      0x77665502

// v7: plain DEBUG output, never a pause. v3..v6 paused 5 s after every [M52] line so it could be photographed and relied
// on MDEPKG_NDEBUG to drop that in release builds, but this platform builds RELEASE without MDEPKG_NDEBUG: the pauses
// stayed in (5 s per line, the "slow boot" of v4..v6).
#define M52_LOG(x)  DEBUG (x)

#pragma pack(1)
typedef struct {
  CHAR16    DataBuffer[12];
  UINT8     Bdata;
} M52_RESET_DATA;
#pragma pack()

// v5f diagnostics (release): raw ARM generic timer ticks are kept in a small ACPI table "M52D" (RAM only, nothing is
// written to any disk). Windows reads it with m52diag3.exe (GetSystemFirmwareTable). v5e used a UEFI variable, but
// Windows on this platform only sees the variables it creates itself.
#pragma pack(1)
typedef struct {
  UINT64    Freq;           // ticks per second
  UINT64    Entry;
  UINT32    RtbCount;
  UINT32    InstallStatus;  // low bits of the InstallAcpiTable / lookup status (0 = ok)
  UINT64    RtbStart[8];
  UINT64    RtbEnd[8];
  UINT32    RtbVolumes[8];  // simple file systems seen
  UINT32    RtbProbed[8];   // volumes probed (ESP or no partition info)
  INT32     RtbFlag[8];     // last flag open status: 0 found, else EFI status low bits, -1 none probed
  UINT64    Ebs;            // ExitBootServices
} M52_DIAG;

typedef struct {
  EFI_ACPI_DESCRIPTION_HEADER    Header;
  M52_DIAG                       Diag;
} M52_DIAG_TABLE;
#pragma pack()

STATIC M52_DIAG        mDiag;
STATIC M52_DIAG_TABLE  *mTable;   // the copy owned by AcpiTableDxe (updated in place)
STATIC BOOLEAN         mTried;
STATIC UINT32          mProbed;
STATIC INT32           mFlagStatus;
STATIC BOOLEAN         mDone;      // v6: the ESP was checked once; later ReadyToBoot signals do nothing

STATIC UINT64
Ticks (VOID)
{
  return GetPerformanceCounter ();
}

STATIC VOID
DiagInstall (VOID)
{
  EFI_ACPI_TABLE_PROTOCOL      *AcpiTable;
  EFI_ACPI_SDT_PROTOCOL        *Sdt;
  M52_DIAG_TABLE               Tpl;
  EFI_STATUS                   Status;
  UINTN                        Key;
  UINTN                        Index;
  EFI_ACPI_SDT_HEADER          *Hdr;
  EFI_ACPI_TABLE_VERSION       Version;
  UINTN                        K2;

  mTried = TRUE;
  Status = gBS->LocateProtocol (&gEfiAcpiTableProtocolGuid, NULL, (VOID **)&AcpiTable);
  if (EFI_ERROR (Status)) {
    mDiag.InstallStatus = 0x1000 | (UINT32)(Status & 0xFFF);
    return;
  }

  ZeroMem (&Tpl, sizeof (Tpl));
  Tpl.Header.Signature       = SIGNATURE_32 ('M', '5', '2', 'D');
  Tpl.Header.Length          = sizeof (Tpl);
  Tpl.Header.Revision        = 1;
  CopyMem (Tpl.Header.OemId, "M52   ", 6);
  Tpl.Header.OemTableId      = SIGNATURE_64 ('M', '5', '2', 'D', 'I', 'A', 'G', ' ');
  Tpl.Header.OemRevision     = 1;
  Tpl.Header.CreatorId       = SIGNATURE_32 ('M', '5', '2', ' ');
  Tpl.Header.CreatorRevision = 1;
  Status = AcpiTable->InstallAcpiTable (AcpiTable, &Tpl, sizeof (Tpl), &Key);
  if (EFI_ERROR (Status)) {
    mDiag.InstallStatus = 0x2000 | (UINT32)(Status & 0xFFF);
    return;
  }

  Status = gBS->LocateProtocol (&gEfiAcpiSdtProtocolGuid, NULL, (VOID **)&Sdt);
  if (EFI_ERROR (Status)) {
    mDiag.InstallStatus = 0x3000 | (UINT32)(Status & 0xFFF);
    return;
  }

  for (Index = 0; !EFI_ERROR (Sdt->GetAcpiTable (Index, &Hdr, &Version, &K2)); Index++) {
    if (Hdr->Signature == Tpl.Header.Signature) {
      mTable = (M52_DIAG_TABLE *)Hdr;
      return;
    }
  }

  mDiag.InstallStatus = 0x4000;
}

STATIC VOID
DiagSave (VOID)
{
  UINT8   *P;
  UINT8   Sum;
  UINTN   I;

  if (mTable == NULL) {
    return;
  }

  CopyMem (&mTable->Diag, &mDiag, sizeof (mDiag));
  mTable->Header.Checksum = 0;
  for (P = (UINT8 *)mTable, Sum = 0, I = 0; I < sizeof (M52_DIAG_TABLE); I++) {
    Sum = (UINT8)(Sum + P[I]);
  }

  mTable->Header.Checksum = (UINT8)(0 - Sum);
}

STATIC VOID
EFIAPI
OnExitBootServices (IN EFI_EVENT Event, IN VOID *Context)
{
  mDiag.Ebs = Ticks ();
  DiagSave ();
}

STATIC CHAR16  mFlagPath[] = L"\\EFI\\m52\\twrp.flg";

STATIC BOOLEAN
TakeFlag (IN EFI_HANDLE Handle)
{
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
  EFI_FILE_PROTOCOL                *Root;
  EFI_FILE_PROTOCOL                *File;
  EFI_STATUS                       Status;

  EFI_PARTITION_INFO_PROTOCOL      *PartInfo;

  // v5: volumes that report partition info are skipped unless they are the EFI System Partition. A volume without
  // partition info (if the partition driver does not install it) is still probed, read-only.
  // v6: only the EFI System Partition is opened. Volumes without partition info are skipped too: on the M52 two such
  // volumes answer only after a 5 s timeout each (v5f measured 15 s per ReadyToBoot, 3 volumes probed).
  if (EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiPartitionInfoProtocolGuid, (VOID **)&PartInfo)) || (PartInfo->System != 1)) {
    return FALSE;
  }

  if (EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs))) {
    return FALSE;
  }

  mProbed++;
  if (EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
    return FALSE;
  }

  // v5: read-only probe first; the normal boot (no flag) never opens anything for writing.
  Status = Root->Open (Root, &File, mFlagPath, EFI_FILE_MODE_READ, 0);
  if (!EFI_ERROR (Status)) {
    File->Close (File);
    Status = Root->Open (Root, &File, mFlagPath, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
  }

  mFlagStatus = EFI_ERROR (Status) ? (INT32)(Status & 0xFFFF) : 0;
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
  UINT32          Slot;
  M52_RESET_DATA  Data = {
    { L'R', L'E', L'S', L'E', L'T', L'_', L'P', L'A', L'R', L'A', L'M', L'\0' }, M52_RECOVERY_MODE
  };

  M52_LOG ((DEBUG_ERROR, "[M52] ReadyToBoot: looking for twrp.flg\n"));
  // ReadyToBoot is signalled for every boot attempt (MsBootPolicy tries devices in turn); the first one comes before the
  // ESP is connected, so the event stays registered until the ESP has been checked (v6).
  Slot = mDiag.RtbCount < 8 ? mDiag.RtbCount : 7;

  mDiag.RtbStart[Slot] = Ticks ();
  if (!mTried) {
    DiagInstall ();
  }

  mDiag.RtbCount++;
  if (mDone) {
    mDiag.RtbEnd[Slot] = Ticks ();
    DiagSave ();
    return;
  }

  mDiag.RtbFlag[Slot]    = -1;
  mProbed                = 0;
  mFlagStatus            = -1;
  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &Handles))) {
    mDiag.RtbEnd[Slot] = Ticks ();
    DiagSave ();
    return;
  }

  mDiag.RtbVolumes[Slot] = (UINT32)Count;

  for (Index = 0; Index < Count; Index++) {
    if (TakeFlag (Handles[Index])) {
      gBS->FreePool (Handles);
      mDiag.RtbProbed[Slot] = mProbed;
      mDiag.RtbFlag[Slot]    = mFlagStatus;
      mDiag.RtbEnd[Slot]   = Ticks ();
      DiagSave ();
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
  // v6: ReadyToBoot is signalled for every boot attempt (6 times on the M52). Once the ESP has been checked there is
  // nothing more to do: stop listening.
  if (mProbed > 0) {
    mDone = TRUE;
    gBS->CloseEvent (Event);
  }

  mDiag.RtbProbed[Slot] = mProbed;
  mDiag.RtbFlag[Slot]    = mFlagStatus;
  mDiag.RtbEnd[Slot]   = Ticks ();
  DiagSave ();
}

EFI_STATUS
EFIAPI
M52RebootModeEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_EVENT  Event;
  EFI_EVENT  EbsEvent;

  mDiag.Freq  = GetPerformanceCounterProperties (NULL, NULL);
  mDiag.Entry = Ticks ();
  gBS->CreateEvent (EVT_SIGNAL_EXIT_BOOT_SERVICES, TPL_NOTIFY, OnExitBootServices, NULL, &EbsEvent);
  M52_LOG ((DEBUG_ERROR, "[M52] reboot-mode v7 loaded\n"));
  return EfiCreateEventReadyToBootEx (TPL_CALLBACK, OnReadyToBoot, NULL, &Event);
}
