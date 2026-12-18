#ifndef _SIM_BASE_MEMORY_LIB_H_
#define _SIM_BASE_MEMORY_LIB_H_

#include <Uefi.h>

VOID *ZeroMem (OUT VOID *Buffer, IN UINTN Length);
VOID *CopyMem (OUT VOID *DestinationBuffer, IN CONST VOID *SourceBuffer, IN UINTN Length);
INTN  CompareMem (IN CONST VOID *DestinationBuffer, IN CONST VOID *SourceBuffer, IN UINTN Length);
VOID *SetMem (OUT VOID *Buffer, IN UINTN Length, IN UINT8 Value);

#endif /* _SIM_BASE_MEMORY_LIB_H_ */
