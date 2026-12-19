/* Copyright (c) 2016-2020, The Linux Foundation. All rights reserved.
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

/*
 * Changes from Qualcomm Innovation Center are provided under the following license:
 *
 * Copyright (c) 2022, 2025 Qualcomm Innovation Center, Inc. All rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted (subject to the limitations in the
 *  disclaimer below) provided that the following conditions are met:
 *
 *      * Redistributions of source code must retain the above copyright
 *        notice, this list of conditions and the following disclaimer.
 *
 *      * Redistributions in binary form must reproduce the above
 *        copyright notice, this list of conditions and the following
 *        disclaimer in the documentation and/or other materials provided
 *        with the distribution.
 *
 *      * Neither the name of Qualcomm Innovation Center, Inc. nor the names of its
 *        contributors may be used to endorse or promote products derived
 *        from this software without specific prior written permission.
 *
 *  NO EXPRESS OR IMPLIED LICENSES TO ANY PARTY'S PATENT RIGHTS ARE
 *  GRANTED BY THIS LICENSE. THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT
 *  HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED
 *   WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 *  MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 *  IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
 *  ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 *  DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
 *  GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER
 *  IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 *  OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
 *  IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "AutoGen.h"
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/Debug.h>
#include <Library/DeviceInfo.h>
#include <Library/DrawUI.h>
#include <Library/FastbootMenu.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MenuKeysDetection.h>
#include <Library/PablI18n.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UnlockMenu.h>
#include <Library/UpdateDeviceTree.h>
#include <Library/BootLinux.h>
#include <Uefi.h>

#define UNLOCK_OPTION_NUM 2

STATIC OPTION_MENU_INFO gMenuInfo;

STATIC UNLOCK_INFO mUnlockInfo[] = {
        [DISPLAY_MENU_LOCK] = {UNLOCK, FALSE},
        [DISPLAY_MENU_UNLOCK] = {UNLOCK, TRUE},
        [DISPLAY_MENU_LOCK_CRITICAL] = {UNLOCK_CRITICAL, FALSE},
        [DISPLAY_MENU_UNLOCK_CRITICAL] = {UNLOCK_CRITICAL, TRUE},
};

#ifdef WEAR_OS
STATIC MENU_MSG_INFO mUnlockMenuMsgInfo[] = {
    {{"<!>"}, BIG_FACTOR, BGR_RED, BGR_BLACK, COMMON, 0, NOACTION},
    {{"\nBy unlocking the bootloader, you will be able to install "
      "custom operating system on this phone. "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"To prevent unauthorized access to your personal data, "
      "unlocking the bootloader will also delete all personal "
      "data on your phone."},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"\nPress the Volume keys to select whether to unlock the bootloader, "
      "then the Power Button to continue."},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"DO NOT UNLOCK THE BOOTLOADER"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RESTART},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"UNLOCK THE BOOTLOADER"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RECOVER},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
};
STATIC MENU_MSG_INFO mLockMenuMsgInfo[] = {
    {{"<!>"}, BIG_FACTOR, BGR_RED, BGR_BLACK, COMMON, 0, NOACTION},
    {{"If you lock the bootloader, you will not be able to install "
      "custom operating system on this phone.\n"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"To prevent unauthorized access to your personal data,"
      "locking the bootloader will also delete all personal "
      "data on your phone."},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"\nPress the Volume keys to select whether to "
      "lock the bootloader, then the power button to continue."},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"DO NOT LOCK THE BOOTLOADER"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RESTART},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"LOCK THE BOOTLOADER"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RECOVER},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
};

#else
STATIC MENU_MSG_INFO mUnlockMenuMsgInfo[] = {
    {{"<!>"}, BIG_FACTOR, BGR_RED, BGR_BLACK, COMMON, 0, NOACTION},
    {{"\n\nBy unlocking the bootloader, you will be able to install "
      "custom operating system on this phone. "
      "A custom OS is not subject to the same level of testing "
      "as the original OS, and can cause your phone "
      "and installed applications to stop working properly.\n"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"\nSoftware integrity cannot be guaranteed with a custom OS, "
      "so any data stored on the phone while the bootloader "
      "is unlocked may be at risk. "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"To prevent unauthorized access to your personal data, "
      "unlocking the bootloader will also delete all personal "
      "data on your phone.\n"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"\nPress the Volume keys to select whether to unlock the bootloader, "
      "then the Power Button to continue.\n\n"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"DO NOT UNLOCK THE BOOTLOADER"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RESTART},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"UNLOCK THE BOOTLOADER"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RECOVER},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
};

STATIC MENU_MSG_INFO mLockMenuMsgInfo[] = {
    {{"<!>"}, BIG_FACTOR, BGR_RED, BGR_BLACK, COMMON, 0, NOACTION},
    {{"\n\nIf you lock the bootloader, you will not be able to install "
      "custom operating system on this phone.\n"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"\nTo prevent unauthorized access to your personal data, "
      "locking the bootloader will also delete all personal "
      "data on your phone.\n"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"\nPress the Volume keys to select whether to "
      "lock the bootloader, then the power button to continue.\n\n"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"DO NOT LOCK THE BOOTLOADER"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RESTART},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"LOCK THE BOOTLOADER"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RECOVER},
    {{"__________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
};
#endif
/**
  Reset device unlock status
  @param[in] Type    The type of the unlock.
                     [DISPLAY_MENU_UNLOCK]: unlock the device
                     [DISPLAY_MENU_UNLOCK_CRITICAL]: critical unlock the device
                     [DISPLAY_MENU_LOCK]: lock the device
                     [DISPLAY_MENU_LOCK_CRITICAL]: critical lock the device
 **/
VOID
ResetDeviceUnlockStatus (INTN Type)
{
  EFI_STATUS Result;
  DeviceInfo *DevInfo = NULL;

  if ((Type != DISPLAY_MENU_UNLOCK) &&
      (Type != DISPLAY_MENU_UNLOCK_CRITICAL) &&
      (Type != DISPLAY_MENU_LOCK) &&
      (Type != DISPLAY_MENU_LOCK_CRITICAL)) {
    DEBUG ((EFI_D_ERROR, "Invalid unlock menu type: %d\n", Type));
    return;
  }

  /* Read Device Info */
  DevInfo = AllocateZeroPool (sizeof (DeviceInfo));
  if (DevInfo == NULL) {
    DEBUG ((EFI_D_ERROR, "Failed to allocate zero pool for device info.\n"));
    goto Exit;
  }

  Result = ReadWriteDeviceInfo (READ_CONFIG, DevInfo, sizeof (DeviceInfo));
  if (Result != EFI_SUCCESS) {
    DEBUG ((EFI_D_ERROR, "Unable to Read Device Info: %r\n", Result));
    goto Exit;
  }

  Result = SetDeviceUnlockValue (mUnlockInfo[Type].UnlockType,
                                 mUnlockInfo[Type].UnlockValue);
  if (Result != EFI_SUCCESS)
    DEBUG ((EFI_D_ERROR, "Failed to update the unlock status: %r\n", Result));

Exit:
  if (DevInfo) {
    FreePool (DevInfo);
    DevInfo = NULL;
  }
}

#define RPMB_CONFIRM_LINE_COUNT 9U

STATIC MENU_MSG_INFO mRpmbConfirmMsgInfo[RPMB_CONFIRM_LINE_COUNT];

STATIC EFI_STATUS
RenderTwoOptionConfirmScreen (OPTION_MENU_INFO *OptionMenuInfo,
                              MENU_MSG_INFO *MsgInfo,
                              UINT32 MaxLine,
                              DISPLAY_MENU_TYPE MenuType)
{
  EFI_STATUS Status = EFI_SUCCESS;
  UINT32 Location = 0;
  UINT32 Height = 0;
  UINT32 i = 0;
  UINT32 j = 0;

  if ((OptionMenuInfo == NULL) || (MsgInfo == NULL) || (MaxLine == 0U)) {
    return EFI_INVALID_PARAMETER;
  }

  ZeroMem (&OptionMenuInfo->Info, sizeof (MENU_OPTION_ITEM_INFO));
  OptionMenuInfo->Info.MsgInfo = MsgInfo;

  for (i = 0; i < MaxLine; i++) {
    if (OptionMenuInfo->Info.MsgInfo[i].Attribute == OPTION_ITEM) {
      if (j < UNLOCK_OPTION_NUM) {
        OptionMenuInfo->Info.OptionItems[j] = i;
        j++;
      }
    }
    OptionMenuInfo->Info.MsgInfo[i].Location = Location;
    Status = DrawMenu (&OptionMenuInfo->Info.MsgInfo[i], &Height);
    if (Status != EFI_SUCCESS) {
      return Status;
    }
    Location += Height;
  }

  OptionMenuInfo->Info.MenuType = MenuType;
  OptionMenuInfo->Info.OptionNum = UNLOCK_OPTION_NUM;
  OptionMenuInfo->Info.OptionIndex = UNLOCK_OPTION_NUM;

  return Status;
}

STATIC VOID
SetMenuLineFromId (IN OUT MENU_MSG_INFO *Item, IN PABL_STR_ID Id)
{
  if (Item != NULL) {
    AsciiStrnCpyS (Item->Msg, sizeof (Item->Msg),
                   PablStr (Id), sizeof (Item->Msg) - 1U);
  }
}

STATIC VOID
PopulateUnlockLockMenuStrings (IN BOOLEAN IsUnlock)
{
#ifdef WEAR_OS
  if (IsUnlock) {
    SetMenuLineFromId (&mUnlockMenuMsgInfo[1], STR_UNLOCK_WEAR_P1);
    SetMenuLineFromId (&mUnlockMenuMsgInfo[2], STR_UNLOCK_WEAR_P2);
    SetMenuLineFromId (&mUnlockMenuMsgInfo[3], STR_UNLOCK_WEAR_P3);
    SetMenuLineFromId (&mUnlockMenuMsgInfo[5], STR_UNLOCK_OPT_NO);
    SetMenuLineFromId (&mUnlockMenuMsgInfo[7], STR_UNLOCK_OPT_YES);
  } else {
    SetMenuLineFromId (&mLockMenuMsgInfo[1], STR_LOCK_WEAR_P1);
    SetMenuLineFromId (&mLockMenuMsgInfo[2], STR_LOCK_WEAR_P2);
    SetMenuLineFromId (&mLockMenuMsgInfo[3], STR_LOCK_WEAR_P3);
    SetMenuLineFromId (&mLockMenuMsgInfo[5], STR_LOCK_OPT_NO);
    SetMenuLineFromId (&mLockMenuMsgInfo[7], STR_LOCK_OPT_YES);
  }
#else
  if (IsUnlock) {
    SetMenuLineFromId (&mUnlockMenuMsgInfo[1], STR_UNLOCK_P1);
    SetMenuLineFromId (&mUnlockMenuMsgInfo[2], STR_UNLOCK_P2);
    SetMenuLineFromId (&mUnlockMenuMsgInfo[3], STR_UNLOCK_P3);
    SetMenuLineFromId (&mUnlockMenuMsgInfo[4], STR_UNLOCK_P4);
    SetMenuLineFromId (&mUnlockMenuMsgInfo[6], STR_UNLOCK_OPT_NO);
    SetMenuLineFromId (&mUnlockMenuMsgInfo[8], STR_UNLOCK_OPT_YES);
  } else {
    SetMenuLineFromId (&mLockMenuMsgInfo[1], STR_LOCK_P1);
    SetMenuLineFromId (&mLockMenuMsgInfo[2], STR_LOCK_P2);
    SetMenuLineFromId (&mLockMenuMsgInfo[3], STR_LOCK_P3);
    SetMenuLineFromId (&mLockMenuMsgInfo[5], STR_LOCK_OPT_NO);
    SetMenuLineFromId (&mLockMenuMsgInfo[7], STR_LOCK_OPT_YES);
  }
#endif
}

/**
  Draw the unlock menu
  @param[in] type               Unlock menu type
  @param[out] OptionMenuInfo    Unlock option info
  @retval     EFI_SUCCESS       The entry point is executed successfully.
  @retval     other	        Some error occurs when executing this entry point.
 **/
STATIC EFI_STATUS
UnlockMenuShowScreen (OPTION_MENU_INFO *OptionMenuInfo,
                      INTN Type,
                      BOOLEAN Value)
{
  MENU_MSG_INFO *MsgInfo = NULL;
  UINT32 MaxLine = 0;
  DISPLAY_MENU_TYPE MenuType = DISPLAY_MENU_UNLOCK;

  PopulateUnlockLockMenuStrings (Value);
  if (Value) {
    MsgInfo = mUnlockMenuMsgInfo;
    MaxLine = ARRAY_SIZE (mUnlockMenuMsgInfo);
  } else {
    MsgInfo = mLockMenuMsgInfo;
    MaxLine = ARRAY_SIZE (mLockMenuMsgInfo);
  }

  if (Type == UNLOCK) {
    MenuType = Value ? DISPLAY_MENU_UNLOCK : DISPLAY_MENU_LOCK;
  } else if (Type == UNLOCK_CRITICAL) {
    MenuType = Value ? DISPLAY_MENU_UNLOCK_CRITICAL : DISPLAY_MENU_LOCK_CRITICAL;
  }

  return RenderTwoOptionConfirmScreen (OptionMenuInfo, MsgInfo, MaxLine, MenuType);
}

/**
  Draw the unlock menu and start to detect the key's status
  @param[in] Type       The type of the unlock menu
                        [UNLOCK]: The normal unlock menu
                        [UNLOCK_CRITICAL]: The ctitical unlock menu
             Value      [TRUE]: Unlock menu
                        [FALSE]: Lock menu
  @retval EFI_SUCCESS   The entry point is executed successfully.
  @retval other         Some error occurs when executing this entry point.
**/
EFI_STATUS
DisplayUnlockMenu (INTN Type, BOOLEAN Value)
{
  EFI_STATUS Status = EFI_SUCCESS;
  OPTION_MENU_INFO *OptionMenuInfo;

  if (IsEnableDisplayMenuFlagSupported ()) {
    OptionMenuInfo = &gMenuInfo;
    SuspendFastbootMenuDisplay ();
    DrawMenuInit ();

    /* Initialize the last menu type */
    OptionMenuInfo->LastMenuType = OptionMenuInfo->Info.MenuType;

    Status = UnlockMenuShowScreen (OptionMenuInfo, Type, Value);
    if (Status != EFI_SUCCESS) {
      DEBUG ((EFI_D_ERROR, "Unable to show %a menu on screen: %r\n",
              Value ? "Unlock" : "Lock", Status));
      return Status;
    }

    MenuKeysDetectionInit (OptionMenuInfo);
    DEBUG ((EFI_D_VERBOSE, "Creating unlock keys detect event\n"));
  } else {
    DEBUG ((EFI_D_INFO, "Display menu is not enabled!\n"));
    Status = EFI_NOT_STARTED;
  }

  return Status;
}

EFI_STATUS
DisplayRpmbConfirmMenu (IN DISPLAY_MENU_TYPE MenuType,
                        IN CONST CHAR8 *CurrentRegion OPTIONAL,
                        IN CONST CHAR8 *TargetRegion OPTIONAL)
{
  EFI_STATUS Status = EFI_SUCCESS;
  OPTION_MENU_INFO *OptionMenuInfo;
  UINT32 i;

  if ((MenuType != DISPLAY_MENU_RPMB_RESET_ROLLBACK) &&
      (MenuType != DISPLAY_MENU_RPMB_TOGGLE_REGION)) {
    return EFI_INVALID_PARAMETER;
  }

  if (MenuType == DISPLAY_MENU_RPMB_TOGGLE_REGION) {
    if ((CurrentRegion == NULL) || (CurrentRegion[0] == '\0') ||
        (TargetRegion == NULL) || (TargetRegion[0] == '\0')) {
      return EFI_INVALID_PARAMETER;
    }
  }

  if (!IsEnableDisplayMenuFlagSupported ()) {
    DEBUG ((EFI_D_INFO, "Display menu is not enabled!\n"));
    return EFI_NOT_STARTED;
  }

  ZeroMem (mRpmbConfirmMsgInfo, sizeof (mRpmbConfirmMsgInfo));
  for (i = 0; i < RPMB_CONFIRM_LINE_COUNT; i++) {
    mRpmbConfirmMsgInfo[i].ScaleFactorType = COMMON_FACTOR;
    mRpmbConfirmMsgInfo[i].FgColor = BGR_WHITE;
    mRpmbConfirmMsgInfo[i].BgColor = BGR_BLACK;
    mRpmbConfirmMsgInfo[i].Attribute = COMMON;
    mRpmbConfirmMsgInfo[i].Location = 0;
    mRpmbConfirmMsgInfo[i].Action = NOACTION;
  }

  AsciiStrCpyS (mRpmbConfirmMsgInfo[0].Msg, sizeof (mRpmbConfirmMsgInfo[0].Msg), "<!>");
  mRpmbConfirmMsgInfo[0].ScaleFactorType = BIG_FACTOR;
  mRpmbConfirmMsgInfo[0].FgColor = BGR_RED;

  if (MenuType == DISPLAY_MENU_RPMB_RESET_ROLLBACK) {
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[1], STR_RPMB_RESET_P1);
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[2], STR_RPMB_RESET_P2);
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[3], STR_RPMB_RESET_P3);
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[5], STR_RPMB_RESET_NO);
    mRpmbConfirmMsgInfo[5].Attribute = OPTION_ITEM;
    mRpmbConfirmMsgInfo[5].Action = RPMB_CONFIRM_CANCEL;
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[7], STR_RPMB_RESET_YES);
    mRpmbConfirmMsgInfo[7].Attribute = OPTION_ITEM;
    mRpmbConfirmMsgInfo[7].Action = RPMB_CONFIRM_RESET_ROLLBACK;
  } else {
    AsciiSPrint (
        mRpmbConfirmMsgInfo[1].Msg, sizeof (mRpmbConfirmMsgInfo[1].Msg),
        PablStr (STR_RPMB_REGION_P1_FMT),
        CurrentRegion, TargetRegion);
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[2], STR_RPMB_REGION_P2);
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[3], STR_RPMB_REGION_P3);
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[5], STR_RPMB_REGION_NO);
    mRpmbConfirmMsgInfo[5].Attribute = OPTION_ITEM;
    mRpmbConfirmMsgInfo[5].Action = RPMB_CONFIRM_CANCEL;
    AsciiSPrint (mRpmbConfirmMsgInfo[7].Msg, sizeof (mRpmbConfirmMsgInfo[7].Msg),
                 PablStr (STR_RPMB_REGION_YES_FMT), TargetRegion);
    mRpmbConfirmMsgInfo[7].Attribute = OPTION_ITEM;
    mRpmbConfirmMsgInfo[7].Action = RPMB_CONFIRM_TOGGLE_REGION;
  }

  for (i = 4; i <= 8; i += 2) {
    AsciiStrCpyS (mRpmbConfirmMsgInfo[i].Msg, sizeof (mRpmbConfirmMsgInfo[i].Msg),
                  "__________");
    mRpmbConfirmMsgInfo[i].Attribute = LINEATION;
  }

  OptionMenuInfo = &gMenuInfo;
  SuspendFastbootMenuDisplay ();
  DrawMenuInit ();

  OptionMenuInfo->LastMenuType = OptionMenuInfo->Info.MenuType;
  Status = RenderTwoOptionConfirmScreen (OptionMenuInfo,
                                         mRpmbConfirmMsgInfo,
                                         RPMB_CONFIRM_LINE_COUNT,
                                         MenuType);
  if (Status != EFI_SUCCESS) {
    DEBUG ((EFI_D_ERROR, "Unable to show RPMB confirm menu on screen: %r\n", Status));
    return Status;
  }

  MenuKeysDetectionInit (OptionMenuInfo);
  DEBUG ((EFI_D_VERBOSE, "Creating RPMB confirm keys detect event\n"));
  return Status;
}

STATIC BOOLEAN mPendingVbModeTargetEnable = FALSE;

BOOLEAN
GetPendingVbModeConfirmTarget (VOID)
{
  return mPendingVbModeTargetEnable;
}

EFI_STATUS
DisplayVbModeConfirmMenu (IN DISPLAY_MENU_TYPE MenuType,
                          IN BOOLEAN TargetEnable)
{
  EFI_STATUS Status = EFI_SUCCESS;
  OPTION_MENU_INFO *OptionMenuInfo;
  UINT32 i;

  if ((MenuType != DISPLAY_MENU_CONFIRM_AVB2_PASSTHROUGH) &&
      (MenuType != DISPLAY_MENU_CONFIRM_NOAVB_ORANGE)) {
    return EFI_INVALID_PARAMETER;
  }

  if (!IsEnableDisplayMenuFlagSupported ()) {
    DEBUG ((EFI_D_INFO, "Display menu is not enabled!\n"));
    return EFI_NOT_STARTED;
  }

  mPendingVbModeTargetEnable = TargetEnable;

  ZeroMem (mRpmbConfirmMsgInfo, sizeof (mRpmbConfirmMsgInfo));
  for (i = 0; i < RPMB_CONFIRM_LINE_COUNT; i++) {
    mRpmbConfirmMsgInfo[i].ScaleFactorType = COMMON_FACTOR;
    mRpmbConfirmMsgInfo[i].FgColor = BGR_WHITE;
    mRpmbConfirmMsgInfo[i].BgColor = BGR_BLACK;
    mRpmbConfirmMsgInfo[i].Attribute = COMMON;
    mRpmbConfirmMsgInfo[i].Location = 0;
    mRpmbConfirmMsgInfo[i].Action = NOACTION;
  }

  AsciiStrCpyS (mRpmbConfirmMsgInfo[0].Msg, sizeof (mRpmbConfirmMsgInfo[0].Msg), "<!>");
  mRpmbConfirmMsgInfo[0].ScaleFactorType = BIG_FACTOR;
  mRpmbConfirmMsgInfo[0].FgColor = BGR_RED;

  if (MenuType == DISPLAY_MENU_CONFIRM_AVB2_PASSTHROUGH) {
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[1],
                       TargetEnable ? STR_VBMODE_AVB2_EN_P1
                                    : STR_VBMODE_AVB2_DIS_P1);
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[7],
                       TargetEnable ? STR_VBMODE_AVB2_YES_ON
                                    : STR_VBMODE_AVB2_YES_OFF);
  } else {
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[1],
                       TargetEnable ? STR_VBMODE_NOAVB_ORANGE_EN_P1
                                    : STR_VBMODE_NOAVB_ORANGE_DIS_P1);
    SetMenuLineFromId (&mRpmbConfirmMsgInfo[7],
                       TargetEnable ? STR_VBMODE_NOAVB_ORANGE_YES_ON
                                    : STR_VBMODE_NOAVB_ORANGE_YES_OFF);
  }

  SetMenuLineFromId (&mRpmbConfirmMsgInfo[2], STR_VBMODE_DATA_WARN_P2);
  SetMenuLineFromId (&mRpmbConfirmMsgInfo[3], STR_VBMODE_CONFIRM_P3);

  SetMenuLineFromId (&mRpmbConfirmMsgInfo[5], STR_VBMODE_CONFIRM_NO);
  mRpmbConfirmMsgInfo[5].Attribute = OPTION_ITEM;
  mRpmbConfirmMsgInfo[5].Action = VB_MODE_CONFIRM_CANCEL;

  mRpmbConfirmMsgInfo[7].Attribute = OPTION_ITEM;
  mRpmbConfirmMsgInfo[7].Action = VB_MODE_CONFIRM_APPLY;

  for (i = 4; i <= 8; i += 2) {
    AsciiStrCpyS (mRpmbConfirmMsgInfo[i].Msg, sizeof (mRpmbConfirmMsgInfo[i].Msg),
                  "__________");
    mRpmbConfirmMsgInfo[i].Attribute = LINEATION;
  }

  OptionMenuInfo = &gMenuInfo;
  SuspendFastbootMenuDisplay ();
  DrawMenuInit ();

  OptionMenuInfo->LastMenuType = OptionMenuInfo->Info.MenuType;
  Status = RenderTwoOptionConfirmScreen (OptionMenuInfo,
                                         mRpmbConfirmMsgInfo,
                                         RPMB_CONFIRM_LINE_COUNT,
                                         MenuType);
  if (Status != EFI_SUCCESS) {
    DEBUG ((EFI_D_ERROR, "Unable to show VB mode confirm menu on screen: %r\n", Status));
    return Status;
  }

  MenuKeysDetectionInit (OptionMenuInfo);
  DEBUG ((EFI_D_VERBOSE, "Creating VB mode confirm keys detect event\n"));
  return Status;
}
