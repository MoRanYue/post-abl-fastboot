#ifndef _SIM_ARM_LIB_H_
#define _SIM_ARM_LIB_H_

#include <Uefi.h>

BOOLEAN ArmGetInterruptState (VOID);
VOID    ArmDisableInterrupts (VOID);
VOID    ArmEnableInterrupts (VOID);

#endif /* _SIM_ARM_LIB_H_ */
