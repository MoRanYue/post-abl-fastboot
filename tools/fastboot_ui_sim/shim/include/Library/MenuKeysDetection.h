#ifndef _SIM_MENU_KEYS_DETECTION_H_
#define _SIM_MENU_KEYS_DETECTION_H_

#include <Uefi.h>

#define KEY_HOLD_TIME_MS 250U

EFI_STATUS EFIAPI MenuKeysDetectionInit (IN VOID *mMsgInfo);
VOID ExitMenuKeysDetection (VOID);
VOID WaitForExitKeysDetection (VOID);

#endif /* _SIM_MENU_KEYS_DETECTION_H_ */
