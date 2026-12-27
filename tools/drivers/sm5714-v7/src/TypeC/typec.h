#ifndef _TYPEC_H_
#define _TYPEC_H_

#include "..\Common\driver.h"

NTSTATUS TypecCreate(_In_ PDEVICE_CONTEXT pDevice);
VOID TypecStart(_In_ PDEVICE_CONTEXT pDevice);
VOID TypecStop(_In_ PDEVICE_CONTEXT pDevice);
NTSTATUS TypecFlashRequest(_In_ PDEVICE_CONTEXT pDevice, _In_ ULONG Level, _Out_ ULONG* Actual);

#endif // _TYPEC_H_
