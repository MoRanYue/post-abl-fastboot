#ifndef _SIM_RECOVERY_H_
#define _SIM_RECOVERY_H_

#include <Uefi.h>

#define FFBM_MODE_BUF_SIZE 8

#define RECOVERY_BOOT_RECOVERY "boot-recovery"
#define RECOVERY_BOOT_FASTBOOT "boot-fastboot"

typedef enum {
  NONE_MERGE_STATUS = 0,
  UNKNOWN_MERGE_STATUS,
  SNAPSHOTTED,
  MERGING,
  CANCELLED
} VirtualAbMergeStatus;

EFI_STATUS WriteRecoveryMessage (CHAR8 *Command);

#endif /* _SIM_RECOVERY_H_ */
