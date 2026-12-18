#ifndef _SIM_BOOT_LINUX_H_
#define _SIM_BOOT_LINUX_H_

#include <Uefi.h>
#include <Library/Board.h>
#include <Library/DeviceInfo.h>
#include <Library/LinuxLoaderLib.h>
#include <Library/PartitionTableUpdate.h>
#include <Library/Recovery.h>
#include <Library/ShutdownServices.h>

#define NO_AVB_ROT_SRC_MAX_LEN 32
#define NO_AVB_MAX_OEM_PK_SIZE 2048

typedef struct {
  BOOLEAN FromOemPartition;
  BOOLEAN HasPublicKey;
  BOOLEAN IsUnlocked;
  BOOLEAN HasTrailingBootAvb;
  BOOLEAN TrailingBootPkMatchesOem;
  BOOLEAN FrsSeedPresent;
  UINT8   FdrFlag;
  CHAR8   SourceName[NO_AVB_ROT_SRC_MAX_LEN];
  UINT32  PublicKeyLen;
  UINT8   PublicKeySha256[32];
  UINT8   RotDigestSha256[32];
  UINT8   TrailingBootPkSha256[32];
  UINT32  TrailingBootPkLen;
  UINT32  SystemVersion;
  UINT32  SystemSecurityLevel;
  UINT32  FrsSecLen;
} NO_AVB_OEM_ROT_INFO;

BOOLEAN IsEnableDisplayMenuFlagSupported (VOID);
BOOLEAN IsDynamicPartitionSupport (VOID);

EFI_STATUS InspectNoAvbOemRot (
  IN  CONST VOID          *BootBuf OPTIONAL,
  IN  UINTN               BootSize,
  OUT NO_AVB_OEM_ROT_INFO *OutInfo
  );

#endif /* _SIM_BOOT_LINUX_H_ */
