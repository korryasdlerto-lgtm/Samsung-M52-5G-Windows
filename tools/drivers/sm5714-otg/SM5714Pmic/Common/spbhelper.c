#include "spbhelper.h"

// The SM5714 registers are 8 bits wide. The original helpers transferred two bytes, so every update also rewrote the next
// register, and after a failed read update_reg() wrote back an uninitialised value.

NTSTATUS write_reg(PDEVICE_CONTEXT pDevice, unsigned long spbIndex, unsigned char reg, unsigned char data)
{
    unsigned char buf[2] = { reg, data };

    if (spbIndex >= pDevice->SpbContextCount)
        return STATUS_INVALID_DEVICE_STATE;
    return SpbWriteDataSynchronously(&pDevice->SpbContexts[spbIndex], buf, sizeof(buf));
}

NTSTATUS read_reg(PDEVICE_CONTEXT pDevice, unsigned long spbIndex, unsigned char reg, unsigned char* data)
{
    if (spbIndex >= pDevice->SpbContextCount)
        return STATUS_INVALID_DEVICE_STATE;
    return SpbWriteRead(&pDevice->SpbContexts[spbIndex], &reg, sizeof(reg), data, sizeof(*data), 0);
}

NTSTATUS update_reg(PDEVICE_CONTEXT pDevice, unsigned long spbIndex, unsigned char reg, unsigned char mask, unsigned char val)
{
    unsigned char current = 0;
    unsigned char updated;
    NTSTATUS status = read_reg(pDevice, spbIndex, reg, &current);

    if (!NT_SUCCESS(status))
        return status;
    updated = (unsigned char)((current & ~mask) | (val & mask));
    return current == updated ? STATUS_SUCCESS : write_reg(pDevice, spbIndex, reg, updated);
}
