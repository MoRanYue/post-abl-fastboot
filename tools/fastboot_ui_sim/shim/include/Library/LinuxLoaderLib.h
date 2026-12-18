#ifndef _SIM_LINUX_LOADER_LIB_H_
#define _SIM_LINUX_LOADER_LIB_H_

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/TimerLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/EFIVerifiedBoot.h>

#define BLK_IO_SEL_MEDIA_TYPE_NON_REMOVABLE  0x0002U
#define BLK_IO_SEL_PARTITIONED_GPT           0x0010U
#define BLK_IO_SEL_MATCH_PARTITION_TYPE_GUID 0x0040U
#define BLK_IO_SEL_MATCH_PARTITION_LABEL     0x0080U

typedef struct {
  CHAR16   *PartitionLabel;
  EFI_GUID *PartitionType;
} PartiSelectFilter;

typedef struct {
  EFI_BLOCK_IO_PROTOCOL *BlkIo;
} HandleInfo;

EFI_STATUS GetBlkIOHandles (
  IN  UINT32            SelectionAttrib,
  IN  PartiSelectFilter *FilterData,
  OUT HandleInfo        *HandleInfoList,
  IN OUT UINT32         *MaxHandles
  );

BOOLEAN IsSecureBootEnabled (VOID);
UINT64  GetTimerCountms (VOID);
EFI_STATUS WriteToPartition (EFI_GUID *Ptype, VOID *Msg, UINT32 MsgSize);
EFI_STATUS GetNandMiscPartiGuid (EFI_GUID *Ptype);
EFI_STATUS ReadWriteDeviceInfo (vb_device_state_op_t DeviceInfoOp, VOID *DevInfo, UINT32 Size);

#endif /* _SIM_LINUX_LOADER_LIB_H_ */
