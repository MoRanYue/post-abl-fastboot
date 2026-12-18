#ifndef _SIM_BOARD_H_
#define _SIM_BOARD_H_

#include <Uefi.h>
#include <Library/OemPlatformLib.h>

typedef enum {
  EMMC = 0,
  UFS = 1,
  NAND = 2,
  NVME = 3,
  VBLK = 4,
  UNKNOWN,
} MemCardType;

EFI_STATUS BoardSerialNum (CHAR8 *StrSerialNum, UINT32 Len);
CONST OEM_BOOT_OPS *GetOemBootOps (VOID);
VOID GetRootDeviceType (CHAR8 *StrDeviceType, UINT32 Len);
MemCardType CheckRootDeviceType (VOID);
VOID BoardHwPlatformName (CHAR8 *StrHwPlatform, UINT32 Len);

#endif /* _SIM_BOARD_H_ */
