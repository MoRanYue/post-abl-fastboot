/* Copyright (c) 2016-2017, The Linux Foundation. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 * * Redistributions of source code must retain the above copyright
 *  notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following
 * disclaimer in the documentation and/or other materials provided
 *  with the distribution.
 *   * Neither the name of The Linux Foundation nor the names of its
 * contributors may be used to endorse or promote products derived
 * from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
 * OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
 * IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#ifndef _FASTBOOTMENU_H_
#define _FASTBOOTMENU_H_

#define POST_ABL_ONESHOT_NONE           0U
#define POST_ABL_ONESHOT_FASTBOOT_MENU  1U

#define POST_ABL_PRIMARY_BOOT_FASTBOOT  0U
#define POST_ABL_PRIMARY_BOOT_ESP       1U
#define POST_ABL_PRIMARY_BOOT_ANDROID   2U

VOID DisplayFastbootMenu (VOID);
VOID RefreshFastbootDeviceInfo (VOID);
EFI_STATUS
UpdateFastbootOptionItem (UINT32 OptionItem, UINT32 *pLocation);
BOOLEAN IsBootToEspRequested (VOID);
VOID RequestBootToEsp (VOID);
VOID ClearBootToEspRequest (VOID);
BOOLEAN IsBootToAndroidRequested (VOID);
VOID RequestBootToAndroid (VOID);
VOID ClearBootToAndroidRequest (VOID);
BOOLEAN IsBootToRecoveryRequested (VOID);
VOID RequestBootToRecovery (VOID);
VOID ClearBootToRecoveryRequest (VOID);
VOID ConsumePostAblOneShotAndInitCfg (OUT UINT8 *OutOneShotAction);
VOID ReloadPostAblMiscCfg (VOID);
UINT8 GetPrimaryBootTarget (VOID);
CONST CHAR8 *GetPrimaryBootTargetName (IN UINT8 Target);
BOOLEAN IsPrimaryBootEspEnabled (VOID);
BOOLEAN IsScreenLogDisplayEnabled (VOID);
EFI_STATUS SetScreenLogDisplayEnabled (IN BOOLEAN Enabled);
BOOLEAN IsRecordEarlyKlogEnabled (VOID);
EFI_STATUS SetRecordEarlyKlogEnabled (IN BOOLEAN Enabled);
EFI_STATUS RequestPostAblFastbootOneShot (VOID);
VOID RebootToPostAblFastboot (VOID);
#endif
