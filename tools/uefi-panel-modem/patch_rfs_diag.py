#!/usr/bin/env python3
"""M52: keep the answer of the hypervisor call that opens MPSS_EFS to the modem (it was ignored) in a small RAM-only ACPI
table "M52E" (read in Windows with m52rfs.exe). usage: patch_rfs_diag.py <RFSProtectionLib.c> <RFSProtectionLib.inf>"""
import sys
c, inf = sys.argv[1:3]
s = open(c, encoding='utf-8', newline='').read(); i = open(inf, encoding='utf-8', newline='').read()
assert 'M52E' not in s and '\r' not in s + i
def rep(t, a, b):
    assert t.count(a) == 1, (t.count(a), a)
    return t.replace(a, b)
s = rep(s, '#include <Library/RFSProtectionLib.h>\n', '''#include <Library/RFSProtectionLib.h>

#include <IndustryStandard/Acpi.h>
#include <Protocol/AcpiTable.h>
''')
s = rep(s, '#define MAX_DESTINATION_VMS 3\n', '''#define MAX_DESTINATION_VMS 3

// M52: answer of HYP_MEM_PROTECT_ASSIGN for Windows (RAM only, nothing is written to disk)
#pragma pack(1)
typedef struct {
  EFI_ACPI_DESCRIPTION_HEADER Header;
  UINT64                      Address;
  UINT64                      Length;
  UINT32                      Called;   // 1 = the hypervisor call was made
  UINT32                      Reserved;
  UINT64                      Status;   // EFI_STATUS of the whole function
  UINT64                      Results[SCM_MAX_NUM_RESULTS];
} M52_RFS_TABLE;
#pragma pack()

STATIC M52_RFS_TABLE mM52Rfs;

STATIC VOID M52RfsPublish(UINT64 Address, UINT64 Length, EFI_STATUS RfsStatus)
{
  EFI_ACPI_TABLE_PROTOCOL *AcpiTable;
  UINTN                    Key;

  if (EFI_ERROR(gBS->LocateProtocol(&gEfiAcpiTableProtocolGuid, NULL, (VOID **)&AcpiTable))) {
    return;
  }

  mM52Rfs.Header.Signature       = SIGNATURE_32('M', '5', '2', 'E');
  mM52Rfs.Header.Length          = sizeof(mM52Rfs);
  mM52Rfs.Header.Revision        = 1;
  CopyMem(mM52Rfs.Header.OemId, "M52   ", 6);
  mM52Rfs.Header.OemTableId      = SIGNATURE_64('M', '5', '2', 'R', 'F', 'S', ' ', ' ');
  mM52Rfs.Header.OemRevision     = 1;
  mM52Rfs.Header.CreatorId       = SIGNATURE_32('M', '5', '2', ' ');
  mM52Rfs.Header.CreatorRevision = 1;
  mM52Rfs.Address                = Address;
  mM52Rfs.Length                 = Length;
  mM52Rfs.Status                 = RfsStatus;
  AcpiTable->InstallAcpiTable(AcpiTable, &mM52Rfs, sizeof(mM52Rfs), &Key);
}
''')
s = rep(s, '''      parameterArray, 
      results
  );
''', '''      parameterArray, 
      results
  );
  mM52Rfs.Called = 1;
  CopyMem(mM52Rfs.Results, results, sizeof(results));
''')
s = rep(s, '''      return RFSProtectSharedArea(MpssEfs.Address, MpssEfs.Length);
''', '''      EFI_STATUS Status = RFSProtectSharedArea(MpssEfs.Address, MpssEfs.Length);
      M52RfsPublish(MpssEfs.Address, MpssEfs.Length, Status);
      return Status;
''')
i = rep(i, '  gQcomScmProtocolGuid', '  gQcomScmProtocolGuid\n  gEfiAcpiTableProtocolGuid')
i = rep(i, '  MemoryMapHelperLib', '  MemoryMapHelperLib\n  BaseMemoryLib')
open(c, 'w', encoding='utf-8', newline='').write(s); open(inf, 'w', encoding='utf-8', newline='').write(i)
print('RFS_DIAG_OK')
