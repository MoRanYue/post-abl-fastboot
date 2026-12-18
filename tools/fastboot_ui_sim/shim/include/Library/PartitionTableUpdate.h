#ifndef _SIM_PARTITION_TABLE_UPDATE_H_
#define _SIM_PARTITION_TABLE_UPDATE_H_

#include <Uefi.h>
#include <Protocol/BlockIo.h>

#define MAX_GPT_NAME_SIZE   72
#define MAX_SLOT_SUFFIX_SZ  3

typedef struct {
  CHAR16 Suffix[MAX_SLOT_SUFFIX_SZ];
} Slot;

Slot GetCurrentSlotSuffix (VOID);
EFI_STATUS SetActiveSlot (Slot *NewSlot, BOOLEAN ResetSuccessBit);
EFI_STATUS HandleActiveSlotUnbootable (BOOLEAN Reset);

#endif /* _SIM_PARTITION_TABLE_UPDATE_H_ */
