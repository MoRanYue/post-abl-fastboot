/* Copyright (c) 2016-2017, The Linux Foundation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
*/

#ifndef _FASTBOOTMENU_H_
#define _FASTBOOTMENU_H_

#define POST_ABL_ONESHOT_NONE           0U
#define POST_ABL_ONESHOT_FASTBOOT_MENU  1U

VOID DisplayFastbootMenu (VOID);
EFI_STATUS
UpdateFastbootOptionItem (UINT32 OptionItem, UINT32 *pLocation);
BOOLEAN IsBootToEspRequested (VOID);
VOID RequestBootToEsp (VOID);
VOID ClearBootToEspRequest (VOID);
VOID ConsumePostAblOneShotAndInitCfg (OUT UINT8 *OutOneShotAction);
BOOLEAN IsPrimaryBootEspEnabled (VOID);
EFI_STATUS RequestPostAblFastbootOneShot (VOID);
VOID RebootToPostAblFastboot (VOID);
#endif
