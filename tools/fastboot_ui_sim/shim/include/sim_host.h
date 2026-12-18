#ifndef _SIM_HOST_H_
#define _SIM_HOST_H_

#include <Uefi.h>

typedef enum {
  SIM_OEM_LENOVO = 0,
  SIM_OEM_XIAOMI,
  SIM_OEM_NULL,
} SIM_OEM_LIBRARY;

SIM_OEM_LIBRARY SimGetOemLibrary (VOID);

#endif /* _SIM_HOST_H_ */
