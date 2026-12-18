#ifndef _SIM_SHUTDOWN_SERVICES_H_
#define _SIM_SHUTDOWN_SERVICES_H_

#include <Uefi.h>

typedef enum {
  NORMAL_MODE = 0x0,
  RECOVERY_MODE = 0x1,
  FASTBOOT_MODE = 0x2,
  EMERGENCY_DLOAD = 0xFF,
} RebootReasonType;

VOID RebootDevice (UINT8 RebootReason);
VOID ShutdownDevice (VOID);

#endif /* _SIM_SHUTDOWN_SERVICES_H_ */
