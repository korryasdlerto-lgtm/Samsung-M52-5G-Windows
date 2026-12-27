// Shared by SM5714Pmic (v7) and m52flash: the camera flash goes through the charger driver, the one owner of the SM5714.
#pragma once
// Device interface of SM5714Pmic for kernel callers: {fb749caf-2c21-48cf-a9c9-f3a03c2644aa}
DEFINE_GUID(GUID_M52_SM5714_FLASH, 0xfb749caf, 0x2c21, 0x48cf, 0xa9, 0xc9, 0xf3, 0xa0, 0x3c, 0x26, 0x44, 0xaa);
// Internal device control only (kernel callers). Input: ULONG level (0 off, 1 low = torch current, 2 high = flash current).
// Output (optional): ULONG level really set (high becomes low with a 9 V charger or a USB device on the port).
// Low/high go off by themselves if not sent again within M52FLASH_REFRESH_MS; high in any case after M52FLASH_HIGH_MAX_MS.
#define IOCTL_M52_SM5714_FLASH CTL_CODE(FILE_DEVICE_UNKNOWN, 0x8A1, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define M52FLASH_REFRESH_MS   5000
#define M52FLASH_HIGH_MAX_MS  1000
