#ifndef _SIM_MEMORY_ALLOCATION_LIB_H_
#define _SIM_MEMORY_ALLOCATION_LIB_H_

#include <Uefi.h>

VOID *AllocateZeroPool (IN UINTN AllocationSize);
VOID *AllocatePool (IN UINTN AllocationSize);
VOID  FreePool (IN VOID *Buffer);

#endif /* _SIM_MEMORY_ALLOCATION_LIB_H_ */
