#ifndef _SIM_MEMORY_MAP_HELPER_LIB_H_
#define _SIM_MEMORY_MAP_HELPER_LIB_H_

#include <Uefi.h>

typedef struct {
  CHAR8  Name[32];
  UINT64 Address;
  UINT64 Length;
} ARM_MEMORY_REGION_DESCRIPTOR_EX;

EFI_STATUS LocateMemoryMapAreaByName (
  IN  CONST CHAR8                     *MemoryMapAreaName,
  OUT ARM_MEMORY_REGION_DESCRIPTOR_EX *MemoryDescriptor
  );

#endif /* _SIM_MEMORY_MAP_HELPER_LIB_H_ */
