/* Copyright (c) 2016-2017, The Linux Foundation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
*/

#ifndef _FASTBOOTMENU_H_
#define _FASTBOOTMENU_H_

VOID DisplayFastbootMenu (VOID);
EFI_STATUS
UpdateFastbootOptionItem (UINT32 OptionItem, UINT32 *pLocation);
BOOLEAN IsBootToEspRequested (VOID);
VOID RequestBootToEsp (VOID);
VOID ClearBootToEspRequest (VOID);
BOOLEAN IsPrimaryBootEspEnabled (VOID);
#endif
