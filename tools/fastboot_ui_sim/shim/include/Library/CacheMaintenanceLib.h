#ifndef _SIM_CACHE_MAINTENANCE_LIB_H_
#define _SIM_CACHE_MAINTENANCE_LIB_H_

#include <Uefi.h>

VOID *WriteBackDataCacheRange (IN VOID *Address, IN UINTN Length);
VOID *WriteBackInvalidateDataCacheRange (IN VOID *Address, IN UINTN Length);

#endif /* _SIM_CACHE_MAINTENANCE_LIB_H_ */
