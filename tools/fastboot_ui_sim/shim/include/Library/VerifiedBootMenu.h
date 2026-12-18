#ifndef _SIM_VERIFIED_BOOT_MENU_H_
#define _SIM_VERIFIED_BOOT_MENU_H_

#include <Library/DrawUI.h>

EFI_STATUS VerifiedBootMenuShowScreen (
  OPTION_MENU_INFO  *OptionMenuInfo,
  DISPLAY_MENU_TYPE Type
  );

EFI_STATUS VerifiedBootMenuUpdateShowScreen (
  OPTION_MENU_INFO *OptionMenuInfo
  );

#endif /* _SIM_VERIFIED_BOOT_MENU_H_ */
