#ifndef _TYPEC_H_
#define _TYPEC_H_

#include "..\Common\driver.h"

NTSTATUS TypecCreate(_In_ PDEVICE_CONTEXT pDevice);
VOID TypecStart(_In_ PDEVICE_CONTEXT pDevice);
VOID TypecStop(_In_ PDEVICE_CONTEXT pDevice);

#endif // _TYPEC_H_
