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
 * Copyright (c) 2022-2023 Qualcomm Innovation Center, Inc. All rights reserved.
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
#include "FastbootVersionInfo.h"
#ifndef PABL_FB_VERSION_STR
#define PABL_FB_VERSION_STR __DATE__
#endif
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/Debug.h>
#include <Library/DeviceInfo.h>
#include <Library/DrawUI.h>
#include <Library/FastbootMenu.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MenuKeysDetection.h>
#include <Library/PartitionTableUpdate.h>
#include <Library/PrintLib.h>
#include <Library/SuperPartition.h>
#include <Library/TrailingBoot.h>
#include <Library/LinuxLoaderLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UpdateDeviceTree.h>
#include <Library/BootLinux.h>
#include <Library/OemPlatformLib.h>
#include <Protocol/EFIChargerEx.h>
#include <Protocol/EFIPmicRtc.h>
#include <Protocol/EFIVerifiedBoot.h>
#include <Uefi.h>

#define FASTBOOT_CURRENT_SLOT_INDEX 10
#define FASTBOOT_PRIMARY_BOOT_INDEX 11
#define FASTBOOT_TRAILING_BOOT_INDEX 12
#define FASTBOOT_REGION_INFO_INDEX 13
#define FASTBOOT_SUPER_INFO_INDEX 14
#define FASTBOOT_BATTERY_INFO_INDEX 15
#define FASTBOOT_BATTERY_REFRESH_INTERVAL_MS 30000ULL

STATIC OPTION_MENU_INFO gMenuInfo;
STATIC CHAR8 mLastCurrentSlotRawMsg[MAX_MSG_SIZE];
STATIC CHAR8 mLastPrimaryBootRawMsg[MAX_MSG_SIZE];
STATIC CHAR8 mLastTrailingBootRawMsg[MAX_MSG_SIZE];
STATIC UINT32 mLastTrailingBootFgColor = BGR_WHITE;
STATIC BOOLEAN mTrailingBootRefreshInitialized;
STATIC CHAR8 mLastRegionRawMsg[MAX_MSG_SIZE];
STATIC UINT32 mLastRegionFgColor = BGR_WHITE;
STATIC BOOLEAN mRegionRefreshInitialized;
STATIC CHAR8 mLastSuperRawMsg[MAX_MSG_SIZE];
STATIC UINT32 mLastSuperFgColor = BGR_WHITE;
STATIC BOOLEAN mSuperRefreshInitialized;
STATIC CHAR8 mLastBatteryRawMsg[MAX_MSG_SIZE];
STATIC UINT32 mLastBatteryFgColor = BGR_WHITE;
STATIC UINT64 mLastBatteryRefreshMs;
STATIC BOOLEAN mBatteryRefreshInitialized;
STATIC MENU_MSG_INFO mFastbootLateNightMsgInfo = {
    {""},
    COMMON_FACTOR,
    BGR_LIGHTBLUE,
    BGR_BLACK,
    ALIGN_LEFT,
    0,
    NOACTION};
STATIC PABL_RTC_ANCHOR mRtcAnchor;
STATIC BOOLEAN mRtcAnchorLoaded;
STATIC BOOLEAN mRtcAnchorValid;
STATIC CHAR8 mLastLateNightRawMsg[MAX_MSG_SIZE];
STATIC BOOLEAN mLastLateNightShown;
STATIC BOOLEAN mLateNightRefreshInitialized;

#define FB_MENU_LABEL_START             "START"
#define FB_MENU_LABEL_REBOOT_SUBMENU    "Reboot >"
#define FB_MENU_LABEL_RPMB_SUBMENU      "RPMB Operations >"
#define FB_MENU_LABEL_TOGGLE_PRIMARY_OS "Toggle Primary Boot OS"

#define FB_MENU_LABEL_REBOOT_PABL_FB    "Reboot > PABL-FB"
#define FB_MENU_LABEL_REBOOT_BOOTLOADER "Reboot > Bootloader"
#define FB_MENU_LABEL_REBOOT_RECOVERY   "Reboot > Recovery"
#define FB_MENU_LABEL_REBOOT_FASTBOOTD  "Reboot > FastbootD"
#define FB_MENU_LABEL_REBOOT_ANDROID    "Reboot > Android"
#define FB_MENU_LABEL_REBOOT_ESP        "Reboot > ESP"
#define FB_MENU_LABEL_REBOOT_EDL        "Reboot > EDL"
#define FB_MENU_LABEL_REBOOT_POWEROFF   "Reboot > Power Off"
#define FB_MENU_LABEL_REBOOT_BACK       "Reboot > Back"

#define FB_MENU_LABEL_RPMB_RESET_ROLLBACK "RPMB > Reset Rollback"
#define FB_MENU_LABEL_RPMB_TOGGLE_REGION  "RPMB > Toggle Region"
#define FB_MENU_LABEL_RPMB_OEM_UNLOCK_OFF "RPMB > OEM Unlock: Off"
#define FB_MENU_LABEL_RPMB_OEM_UNLOCK_ON  "RPMB > OEM Unlock: On"
#define FB_MENU_LABEL_RPMB_UNLOCK_BL      "RPMB > Unlock BL"
#define FB_MENU_LABEL_RPMB_LOCK_BL        "RPMB > Lock BL"
#define FB_MENU_LABEL_RPMB_UNLOCK_CRIT    "RPMB > Unlock Critical"
#define FB_MENU_LABEL_RPMB_LOCK_CRIT      "RPMB > Lock Critical"
#define FB_MENU_LABEL_RPMB_BACK           "RPMB > Back"

STATIC_ASSERT ((sizeof (FB_MENU_LABEL_START) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Main menu START exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_SUBMENU) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Main menu Reboot > exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_SUBMENU) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Main menu RPMB Operations > exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_TOGGLE_PRIMARY_OS) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Main menu Toggle Primary Boot OS exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_PABL_FB) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Reboot submenu PABL-FB exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_BOOTLOADER) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Reboot submenu Bootloader exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_RECOVERY) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Reboot submenu Recovery exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_FASTBOOTD) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Reboot submenu FastbootD exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_ANDROID) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Reboot submenu Android exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_ESP) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Reboot submenu ESP exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_EDL) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Reboot submenu EDL exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_POWEROFF) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Reboot submenu Power Off exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_REBOOT_BACK) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "Reboot submenu Back exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_RESET_ROLLBACK) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "RPMB submenu Reset Rollback exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_TOGGLE_REGION) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "RPMB submenu Toggle Region exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_OEM_UNLOCK_OFF) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "RPMB submenu OEM Unlock Off exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_OEM_UNLOCK_ON) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "RPMB submenu OEM Unlock On exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_UNLOCK_BL) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "RPMB submenu Unlock BL exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_LOCK_BL) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "RPMB submenu Lock BL exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_UNLOCK_CRIT) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "RPMB submenu Unlock Critical exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_LOCK_CRIT) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "RPMB submenu Lock Critical exceeds single line width");
STATIC_ASSERT ((sizeof (FB_MENU_LABEL_RPMB_BACK) - 1U) <= FASTBOOT_MENU_MAX_SINGLE_LINE_CHARS,
               "RPMB submenu Back exceeds single line width");

STATIC MENU_MSG_INFO mFastbootMainOptions[] = {
    {{FB_MENU_LABEL_START},
     BIG_FACTOR,
     BGR_GREEN,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RESTART},
    {{FB_MENU_LABEL_REBOOT_SUBMENU},
     BIG_FACTOR,
     BGR_CYAN,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     FASTBOOT_SUBMENU_REBOOT},
    {{FB_MENU_LABEL_RPMB_SUBMENU},
     BIG_FACTOR,
     BGR_ORANGE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     FASTBOOT_SUBMENU_RPMB},
    {{FB_MENU_LABEL_TOGGLE_PRIMARY_OS},
     BIG_FACTOR,
     BGR_YELLOW,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     TOGGLE_PRIMARY_OS},
};

STATIC MENU_MSG_INFO mFastbootRebootOptions[] = {
    {{FB_MENU_LABEL_REBOOT_PABL_FB},
     BIG_FACTOR,
     BGR_CYAN,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     REBOOT_POST_ABL_FASTBOOT},
    {{FB_MENU_LABEL_REBOOT_BOOTLOADER},
     BIG_FACTOR,
     BGR_RED,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     FASTBOOT},
    {{FB_MENU_LABEL_REBOOT_RECOVERY},
     BIG_FACTOR,
     BGR_RED,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     REBOOT_RECOVERY},
    {{FB_MENU_LABEL_REBOOT_FASTBOOTD},
     BIG_FACTOR,
     BGR_RED,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     REBOOT_FASTBOOTD},
    {{FB_MENU_LABEL_REBOOT_ANDROID},
     BIG_FACTOR,
     BGR_GREEN,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     REBOOT_ANDROID},
    {{FB_MENU_LABEL_REBOOT_ESP},
     BIG_FACTOR,
     BGR_CYAN,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     REBOOT_ESP},
    {{FB_MENU_LABEL_REBOOT_EDL},
     BIG_FACTOR,
     BGR_RED,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     REBOOT_EDL},
    {{FB_MENU_LABEL_REBOOT_POWEROFF},
     BIG_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     POWEROFF},
    {{FB_MENU_LABEL_REBOOT_BACK},
     BIG_FACTOR,
     BGR_YELLOW,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     FASTBOOT_SUBMENU_BACK},
};

STATIC CONST MENU_MSG_INFO mFastbootRpmbItemResetRollback = {
    {FB_MENU_LABEL_RPMB_RESET_ROLLBACK},
    BIG_FACTOR,
    BGR_RED,
    BGR_BLACK,
    OPTION_ITEM,
    0,
    RPMB_RESET_ROLLBACK};

STATIC CONST MENU_MSG_INFO mFastbootRpmbItemToggleRegion = {
    {FB_MENU_LABEL_RPMB_TOGGLE_REGION},
    BIG_FACTOR,
    BGR_RED,
    BGR_BLACK,
    OPTION_ITEM,
    0,
    RPMB_TOGGLE_REGION};

STATIC CONST MENU_MSG_INFO mFastbootRpmbItemOemUnlockOff = {
    {FB_MENU_LABEL_RPMB_OEM_UNLOCK_OFF},
    BIG_FACTOR,
    BGR_YELLOW,
    BGR_BLACK,
    OPTION_ITEM,
    0,
    RPMB_TOGGLE_OEM_UNLOCK};

STATIC CONST MENU_MSG_INFO mFastbootRpmbItemOemUnlockOn = {
    {FB_MENU_LABEL_RPMB_OEM_UNLOCK_ON},
    BIG_FACTOR,
    BGR_GREEN,
    BGR_BLACK,
    OPTION_ITEM,
    0,
    RPMB_TOGGLE_OEM_UNLOCK};

STATIC CONST MENU_MSG_INFO mFastbootRpmbItemUnlockBl = {
    {FB_MENU_LABEL_RPMB_UNLOCK_BL},
    BIG_FACTOR,
    BGR_RED,
    BGR_BLACK,
    OPTION_ITEM,
    0,
    RPMB_UNLOCK_BOOTLOADER};

STATIC CONST MENU_MSG_INFO mFastbootRpmbItemLockBl = {
    {FB_MENU_LABEL_RPMB_LOCK_BL},
    BIG_FACTOR,
    BGR_RED,
    BGR_BLACK,
    OPTION_ITEM,
    0,
    RPMB_LOCK_BOOTLOADER};

STATIC CONST MENU_MSG_INFO mFastbootRpmbItemUnlockCrit = {
    {FB_MENU_LABEL_RPMB_UNLOCK_CRIT},
    BIG_FACTOR,
    BGR_RED,
    BGR_BLACK,
    OPTION_ITEM,
    0,
    RPMB_UNLOCK_CRITICAL};

STATIC CONST MENU_MSG_INFO mFastbootRpmbItemLockCrit = {
    {FB_MENU_LABEL_RPMB_LOCK_CRIT},
    BIG_FACTOR,
    BGR_RED,
    BGR_BLACK,
    OPTION_ITEM,
    0,
    RPMB_LOCK_CRITICAL};

STATIC CONST MENU_MSG_INFO mFastbootRpmbItemBack = {
    {FB_MENU_LABEL_RPMB_BACK},
    BIG_FACTOR,
    BGR_YELLOW,
    BGR_BLACK,
    OPTION_ITEM,
    0,
    FASTBOOT_SUBMENU_BACK};

STATIC MENU_MSG_INFO mFastbootRpmbOptions[6];

typedef struct {
  FASTBOOT_MENU_PAGE_ID PageId;
  FASTBOOT_MENU_PAGE_ID ParentPageId;
  MENU_MSG_INFO         *Options;
  UINT32                OptionCount;
  UINT32                SavedIndex;
} FASTBOOT_MENU_PAGE;

STATIC FASTBOOT_MENU_PAGE mFastbootMenuPages[FASTBOOT_MENU_PAGE_MAX] = {
    [FASTBOOT_MENU_PAGE_MAIN] = {
        FASTBOOT_MENU_PAGE_MAIN,
        FASTBOOT_MENU_PAGE_MAIN,
        mFastbootMainOptions,
        (UINT32)ARRAY_SIZE (mFastbootMainOptions),
        0U},
    [FASTBOOT_MENU_PAGE_REBOOT] = {
        FASTBOOT_MENU_PAGE_REBOOT,
        FASTBOOT_MENU_PAGE_MAIN,
        mFastbootRebootOptions,
        (UINT32)ARRAY_SIZE (mFastbootRebootOptions),
        0U},
    [FASTBOOT_MENU_PAGE_RPMB] = {
        FASTBOOT_MENU_PAGE_RPMB,
        FASTBOOT_MENU_PAGE_MAIN,
        mFastbootRpmbOptions,
        0U,
        0U},
};

STATIC FASTBOOT_MENU_PAGE_ID mActiveFastbootPage = FASTBOOT_MENU_PAGE_MAIN;
STATIC BOOLEAN mFastbootMenuVisible = FALSE;
STATIC FASTBOOT_MENU_PAGE_ID mReturnFastbootPage = FASTBOOT_MENU_PAGE_MAIN;

STATIC CONST MENU_COLOR_SPAN mFastbootPromptSpans[] = {
    {"Gemini", 0x4796E3U, 0x9177C7U},
    {"DeepSeek", 0x4D6BFEU, 0x4D6BFEU},
};

STATIC MENU_MSG_INFO mFastbootCommonMsgInfo[] = {
    {{""},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"Device Info"},
     COMMON_FACTOR,
     BGR_RED,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"Product Name - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"Variant - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"PABL-FB Version - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{""},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{""},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{""},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"Secure Boot - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"Device State - "},
     COMMON_FACTOR,
     BGR_RED,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"Current Slot - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     ALIGN_LEFT,
     0,
     NOACTION},
    {{"Primary Boot OS - "},
     COMMON_FACTOR,
     BGR_CYAN,
     BGR_BLACK,
     ALIGN_LEFT,
     0,
     NOACTION},
    {{"Trailing Boot - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     ALIGN_LEFT,
     0,
     NOACTION},
    {{""},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     ALIGN_LEFT,
     0,
     NOACTION},
    {{"Super Partition - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     ALIGN_LEFT,
     0,
     NOACTION},
    {{"Battery Voltage - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     ALIGN_LEFT,
     0,
     NOACTION},
};

STATIC VOID
FormatFastbootBatteryInfo (OUT CHAR8 *Msg,
                           IN UINTN MsgSize,
                           OUT UINT32 *FgColor)
{
  EFI_STATUS Status;
  EFI_CHARGER_EX_PROTOCOL *ChgDetectProtocol = NULL;
  EFI_CHARGER_EX_FLASH_INFO FlashInfo = {0};
  UINT32 BattVoltage = 0;

  AsciiSPrint (Msg, MsgSize, "Battery Voltage - unavailable");
  *FgColor = BGR_YELLOW;

  Status = gBS->LocateProtocol (&gChargerExProtocolGuid, NULL,
                                (VOID **)&ChgDetectProtocol);
  if (EFI_ERROR (Status) || (ChgDetectProtocol == NULL)) {
    return;
  }

  if (ChgDetectProtocol->Revision >= CHARGER_EX_REVISION) {
    Status = ChgDetectProtocol->IsPowerOk (
        EFI_CHARGER_EX_POWER_FLASH_BATTERY_VOLTAGE_TYPE, &FlashInfo);
    if (!EFI_ERROR (Status)) {
      BOOLEAN IsOk = FlashInfo.bCanFlash &&
                     (FlashInfo.BattCurrVoltage >= FlashInfo.BattRequiredVoltage);
      AsciiSPrint (
          Msg, MsgSize,
          "Battery Voltage - %u mV (Critical: %u mV, %a)",
          FlashInfo.BattCurrVoltage,
          FlashInfo.BattRequiredVoltage,
          IsOk ? "OK" : "LOW, use EDL or leave Stock Fastboot/PABL-FB mode immediately");
      *FgColor = IsOk ? BGR_GREEN : BGR_RED;
      return;
    }
  }

  Status = ChgDetectProtocol->GetBatteryVoltage (&BattVoltage);
  if (!EFI_ERROR (Status)) {
    AsciiSPrint (Msg, MsgSize, "Battery Voltage - %u mV", BattVoltage);
    *FgColor = BGR_WHITE;
  }
}

STATIC BOOLEAN
FormatFastbootLateNightTip (OUT CHAR8 *Msg, IN UINTN MsgSize)
{
  EFI_STATUS Status;
  EFI_QCOM_PMIC_RTC_PROTOCOL *PmicRtcProtocol = NULL;
  UINT32 CurRtcSec = 0U;
  UINT64 ElapsedRtcSec;
  INT64 CurLocalSec;
  UINT64 SecOfDay;
  UINT32 LocalHour;
  UINT32 LocalMin;

  if (Msg == NULL || MsgSize == 0) {
    return FALSE;
  }
  Msg[0] = '\0';

  if (!mRtcAnchorLoaded) {
    Status = ReadPostAblRtcAnchor (&mRtcAnchor);
    mRtcAnchorLoaded = TRUE;
    mRtcAnchorValid = !EFI_ERROR (Status);
  }
  if (!mRtcAnchorValid) {
    return FALSE;
  }

  Status = gBS->LocateProtocol (&gQcomPmicRtcProtocolGuid, NULL,
                                (VOID **)&PmicRtcProtocol);
  if (EFI_ERROR (Status) ||
      (PmicRtcProtocol == NULL) ||
      (PmicRtcProtocol->GetTimeValueRaw == NULL)) {
    return FALSE;
  }

  Status = PmicRtcProtocol->GetTimeValueRaw (0U, &CurRtcSec);
  if (EFI_ERROR (Status) ||
      (CurRtcSec == 0U) ||
      (CurRtcSec < mRtcAnchor.AnchorRtcRaw)) {
    return FALSE;
  }

  ElapsedRtcSec = (UINT64)(CurRtcSec - mRtcAnchor.AnchorRtcRaw);
  if (ElapsedRtcSec > (10ULL * 365ULL * 86400ULL)) {
    return FALSE;
  }

  CurLocalSec = mRtcAnchor.AnchorUtcSec +
                (INT64)ElapsedRtcSec +
                (INT64)mRtcAnchor.TzOffsetSec;
  if (CurLocalSec < 0) {
    return FALSE;
  }

  SecOfDay = ((UINT64)CurLocalSec) % 86400ULL;
  LocalHour = (UINT32)(SecOfDay / 3600ULL);
  LocalMin = (UINT32)((SecOfDay % 3600ULL) / 60ULL);
  if (LocalHour >= 6U) {
    return FALSE;
  }

  AsciiSPrint (
      Msg, MsgSize,
      "Late-night Tip (%02u:%02u) - Avoid flashing between 00:00 and 06:00!",
      LocalHour, LocalMin);
  return TRUE;
}

STATIC VOID
FormatFastbootTrailingBootInfo (OUT CHAR8 *Msg,
                                IN UINTN MsgSize,
                                OUT UINT32 *FgColor)
{
  typedef enum {
    TB_STATE_PRESENT = 0,
    TB_STATE_ABSENT,
    TB_STATE_CORRUPT,
    TB_STATE_UNAVAILABLE
  } TB_UI_STATE;

  EFI_STATUS Status;
  EFI_STATUS RotStatus;
  CHAR16 BootPartName[MAX_GPT_NAME_SIZE];
  PABL_TRAILING_BOOT_META Meta;
  NO_AVB_OEM_ROT_INFO RotInfo;
  TB_UI_STATE TbState = TB_STATE_UNAVAILABLE;
  CHAR8 SizeStr[32] = "";
  CONST CHAR8 *OemSrc = "unknown";
  BOOLEAN OemKeyOk = FALSE;

  ZeroMem (BootPartName, sizeof (BootPartName));
  ZeroMem (&Meta, sizeof (Meta));
  ZeroMem (&RotInfo, sizeof (RotInfo));

  Status = ResolveBootPartitionForSlot (NULL, BootPartName,
                                        ARRAY_SIZE (BootPartName));
  if (!EFI_ERROR (Status)) {
    Status = ReadTrailingBootMeta (BootPartName, &Meta);
    if (!EFI_ERROR (Status)) {
      TbState = TB_STATE_PRESENT;
      if (Meta.PayloadSize >= (1024ULL * 1024ULL)) {
        UINT64 MiB = Meta.PayloadSize / (1024ULL * 1024ULL);
        UINT64 Tenths = ((Meta.PayloadSize % (1024ULL * 1024ULL)) * 10ULL) /
                        (1024ULL * 1024ULL);
        AsciiSPrint (SizeStr, sizeof (SizeStr), "%lu.%lu MiB, v%u",
                     MiB, Tenths, Meta.HeaderVersion);
      } else {
        UINT64 KiB = (Meta.PayloadSize + 1023ULL) / 1024ULL;
        AsciiSPrint (SizeStr, sizeof (SizeStr), "%lu KiB, v%u",
                     KiB, Meta.HeaderVersion);
      }
    } else if (Status == EFI_NOT_FOUND) {
      TbState = TB_STATE_ABSENT;
    } else {
      TbState = TB_STATE_CORRUPT;
    }
  } else {
    TbState = TB_STATE_UNAVAILABLE;
  }

  RotStatus = InspectNoAvbOemRot (NULL, 0, &RotInfo);
  if (RotInfo.SourceName[0] != '\0') {
    OemSrc = RotInfo.SourceName;
  }
  OemKeyOk = (!EFI_ERROR (RotStatus) &&
              RotInfo.HasPublicKey &&
              RotInfo.FromOemPartition);

  switch (TbState) {
  case TB_STATE_PRESENT:
    if (!OemKeyOk) {
      if (EFI_ERROR (RotStatus) || !RotInfo.HasPublicKey) {
        AsciiSPrint (Msg, MsgSize,
                     "Trailing Boot - present (%a), OEM Key: error",
                     SizeStr);
      } else {
        AsciiSPrint (Msg, MsgSize,
                     "Trailing Boot - present (%a), OEM Key: fallback (%a)",
                     SizeStr, OemSrc);
      }
      *FgColor = BGR_RED;
    } else if (RotInfo.TrailingBootPkMatchesOem) {
      AsciiSPrint (Msg, MsgSize,
                   "Trailing Boot - present (%a), OEM Key: match (%a)",
                   SizeStr, OemSrc);
      *FgColor = BGR_GREEN;
    } else if (RotInfo.HasTrailingBootAvb && (RotInfo.TrailingBootPkLen > 0)) {
      AsciiSPrint (Msg, MsgSize,
                   "Trailing Boot - present (%a), OEM Key: mismatch (%a)",
                   SizeStr, OemSrc);
      *FgColor = BGR_RED;
    } else {
      AsciiSPrint (Msg, MsgSize,
                   "Trailing Boot - present (%a), OEM Key: no-avb (%a)",
                   SizeStr, OemSrc);
      *FgColor = BGR_RED;
    }
    break;
  case TB_STATE_ABSENT:
    if (!OemKeyOk) {
      if (EFI_ERROR (RotStatus) || !RotInfo.HasPublicKey) {
        AsciiSPrint (Msg, MsgSize,
                     "Trailing Boot - absent, OEM Key: error");
      } else {
        AsciiSPrint (Msg, MsgSize,
                     "Trailing Boot - absent, OEM Key: fallback (%a)",
                     OemSrc);
      }
      *FgColor = BGR_RED;
    } else {
      AsciiSPrint (Msg, MsgSize,
                   "Trailing Boot - absent, OEM Key: ready (%a)",
                   OemSrc);
      *FgColor = BGR_YELLOW;
    }
    break;
  case TB_STATE_CORRUPT:
    if (!OemKeyOk) {
      if (EFI_ERROR (RotStatus) || !RotInfo.HasPublicKey) {
        AsciiSPrint (Msg, MsgSize,
                     "Trailing Boot - corrupt, OEM Key: error");
      } else {
        AsciiSPrint (Msg, MsgSize,
                     "Trailing Boot - corrupt, OEM Key: fallback (%a)",
                     OemSrc);
      }
    } else {
      AsciiSPrint (Msg, MsgSize,
                   "Trailing Boot - corrupt, OEM Key: ready (%a)",
                   OemSrc);
    }
    *FgColor = BGR_RED;
    break;
  case TB_STATE_UNAVAILABLE:
  default:
    if (!OemKeyOk) {
      if (EFI_ERROR (RotStatus) || !RotInfo.HasPublicKey) {
        AsciiSPrint (Msg, MsgSize,
                     "Trailing Boot - unavailable, OEM Key: error");
      } else {
        AsciiSPrint (Msg, MsgSize,
                     "Trailing Boot - unavailable, OEM Key: fallback (%a)",
                     OemSrc);
      }
      *FgColor = BGR_RED;
    } else {
      AsciiSPrint (Msg, MsgSize,
                   "Trailing Boot - unavailable, OEM Key: ready (%a)",
                   OemSrc);
      *FgColor = BGR_YELLOW;
    }
    break;
  }
}

STATIC UINT32
MapOemUiColor (IN OEM_UI_COLOR Color)
{
  switch (Color) {
  case OEM_UI_COLOR_YELLOW:
    return BGR_YELLOW;
  case OEM_UI_COLOR_RED:
    return BGR_RED;
  case OEM_UI_COLOR_GREEN:
    return BGR_GREEN;
  case OEM_UI_COLOR_CYAN:
    return BGR_CYAN;
  case OEM_UI_COLOR_WHITE:
  default:
    return BGR_WHITE;
  }
}

STATIC VOID
FormatFastbootSuperInfo (OUT CHAR8 *Msg,
                         IN UINTN MsgSize,
                         OUT UINT32 *FgColor,
                         IN BOOLEAN ForceRefresh)
{
  EFI_STATUS                  Status;
  CONST SUPER_PARTITION_STATE *State = NULL;
  CONST CHAR8                 *SlotStr;
  CHAR8                       ShortReason[48];

  AsciiSPrint (Msg, MsgSize, "Super Partition - unavailable");
  *FgColor = BGR_YELLOW;

  Status = InspectSuperPartitionState (ForceRefresh, &State);
  if (EFI_ERROR (Status) || (State == NULL)) {
    return;
  }

  SlotStr = (State->ActiveSlotSuffix[0] != '\0')
                ? State->ActiveSlotSuffix
                : "non-AB";

  if (State->Healthy) {
    if (State->VabUnmergedCount > 0U) {
      AsciiSPrint (Msg, MsgSize,
                   "Super Partition - healthy (%a, %u parts, vab=%a)",
                   SlotStr, State->PartitionCount,
                   SuperSnapshotStatusToString (State->SnapshotMergeStatus));
      *FgColor = BGR_YELLOW;
    } else {
      AsciiSPrint (Msg, MsgSize,
                   "Super Partition - healthy (%a, %u parts)",
                   SlotStr, State->PartitionCount);
      *FgColor = BGR_GREEN;
    }
    return;
  }

  AsciiStrnCpyS (ShortReason, sizeof (ShortReason),
                 (State->SummaryReason[0] != '\0')
                     ? State->SummaryReason
                     : "unhealthy",
                 sizeof (ShortReason) - 1U);
  if (AsciiStrLen (State->SummaryReason) >= sizeof (ShortReason)) {
    AsciiStrCpyS (ShortReason + sizeof (ShortReason) - 4U, 4U, "...");
  }

  AsciiSPrint (Msg, MsgSize, "Super Partition - UNHEALTHY (%a)", ShortReason);
  *FgColor = BGR_RED;
}

EFI_STATUS
UpdateFastbootOptionItem (UINT32 OptionItem, UINT32 *pLocation)
{
  EFI_STATUS Status = EFI_SUCCESS;
  UINT32 Location = 0;
  UINT32 Height = 0;
  MENU_MSG_INFO *FastbootLineInfo = NULL;
  MENU_MSG_INFO *ItemCopy = NULL;
  CONST FASTBOOT_MENU_PAGE *Page = NULL;

  if (mActiveFastbootPage >= FASTBOOT_MENU_PAGE_MAX) {
    return EFI_INVALID_PARAMETER;
  }
  Page = &mFastbootMenuPages[mActiveFastbootPage];
  if ((Page->Options == NULL) || (OptionItem >= Page->OptionCount)) {
    return EFI_INVALID_PARAMETER;
  }

  FastbootLineInfo = AllocateZeroPool (sizeof (MENU_MSG_INFO));
  ItemCopy = AllocateZeroPool (sizeof (MENU_MSG_INFO));
  if ((FastbootLineInfo == NULL) || (ItemCopy == NULL)) {
    if (FastbootLineInfo != NULL) {
      FreePool (FastbootLineInfo);
    }
    if (ItemCopy != NULL) {
      FreePool (ItemCopy);
    }
    DEBUG ((EFI_D_ERROR, "Failed to allocate zero pool.\n"));
    return EFI_OUT_OF_RESOURCES;
  }

  CopyMem (ItemCopy, &Page->Options[OptionItem], sizeof (MENU_MSG_INFO));

  SetMenuMsgInfo (FastbootLineInfo, "__________", COMMON_FACTOR,
                  ItemCopy->FgColor,
                  ItemCopy->BgColor, LINEATION, Location,
                  NOACTION);
  Status = DrawMenu (FastbootLineInfo, &Height);
  if (Status != EFI_SUCCESS)
    goto Exit;
  Location += Height;

  ItemCopy->Location = Location;
  Status = DrawMenu (ItemCopy, &Height);
  if (Status != EFI_SUCCESS)
    goto Exit;
  Location += Height;

  FastbootLineInfo->Location = Location;
  Status = DrawMenu (FastbootLineInfo, &Height);
  if (Status != EFI_SUCCESS)
    goto Exit;
  Location += Height;

Exit:
  FreePool (ItemCopy);
  ItemCopy = NULL;
  FreePool (FastbootLineInfo);
  FastbootLineInfo = NULL;

  if (pLocation != NULL)
    *pLocation = Location;

  return Status;
}

STATIC VOID
AppendFastbootRpmbOption (IN OUT UINT32 *Count,
                          IN CONST MENU_MSG_INFO *Item)
{
  if ((*Count < ARRAY_SIZE (mFastbootRpmbOptions)) && (Item != NULL)) {
    CopyMem (&mFastbootRpmbOptions[*Count], Item, sizeof (MENU_MSG_INFO));
    (*Count)++;
  }
}

STATIC VOID
InitFastbootRpmbPage (VOID)
{
  UINT32 Count = 0U;
  UINT32 AllowUnlock = 0U;

  ZeroMem (mFastbootRpmbOptions, sizeof (mFastbootRpmbOptions));

  AppendFastbootRpmbOption (&Count, &mFastbootRpmbItemResetRollback);
  if (OemPlatformSupportsRpmbRegionToggle ()) {
    AppendFastbootRpmbOption (&Count, &mFastbootRpmbItemToggleRegion);
  }

  if (EFI_ERROR (ReadAllowUnlockFlag (&AllowUnlock))) {
    AllowUnlock = 0U;
  }
  AppendFastbootRpmbOption (
      &Count,
      (AllowUnlock != 0U) ? &mFastbootRpmbItemOemUnlockOn
                          : &mFastbootRpmbItemOemUnlockOff);

  AppendFastbootRpmbOption (
      &Count,
      IsUnlocked () ? &mFastbootRpmbItemLockBl
                    : &mFastbootRpmbItemUnlockBl);
  AppendFastbootRpmbOption (
      &Count,
      IsUnlockCritical () ? &mFastbootRpmbItemLockCrit
                          : &mFastbootRpmbItemUnlockCrit);
  AppendFastbootRpmbOption (&Count, &mFastbootRpmbItemBack);

  mFastbootMenuPages[FASTBOOT_MENU_PAGE_RPMB].OptionCount = Count;
}

STATIC EFI_STATUS
ApplyFastbootMenuPage (IN OPTION_MENU_INFO *OptionMenuInfo,
                       IN FASTBOOT_MENU_PAGE_ID PageId,
                       IN UINT32 InitialIndex,
                       OUT UINT32 *pLocation OPTIONAL)
{
  FASTBOOT_MENU_PAGE *Page = NULL;
  UINT32 i;
  UINT32 SelectedIndex;
  UINT32 OptionItem;

  if ((OptionMenuInfo == NULL) || (PageId >= FASTBOOT_MENU_PAGE_MAX)) {
    return EFI_INVALID_PARAMETER;
  }

  Page = &mFastbootMenuPages[PageId];
  if ((Page->Options == NULL) || (Page->OptionCount == 0U) ||
      (Page->OptionCount > OPTION_ACTION_MAX)) {
    return EFI_INVALID_PARAMETER;
  }

  mActiveFastbootPage = PageId;
  SelectedIndex = (InitialIndex < Page->OptionCount) ? InitialIndex : 0U;

  OptionMenuInfo->Info.MsgInfo = Page->Options;
  OptionMenuInfo->Info.OptionNum = Page->OptionCount;
  OptionMenuInfo->Info.OptionIndex = SelectedIndex;
  OptionMenuInfo->Info.MenuType = DISPLAY_MENU_FASTBOOT;
  for (i = 0; i < Page->OptionCount; i++) {
    OptionMenuInfo->Info.OptionItems[i] = i;
  }

  OptionItem = OptionMenuInfo->Info.OptionItems[SelectedIndex];
  return UpdateFastbootOptionItem (OptionItem, pLocation);
}

EFI_STATUS
EnterFastbootSubmenu (IN OPTION_MENU_INFO *OptionMenuInfo,
                      IN FASTBOOT_MENU_PAGE_ID PageId)
{
  if ((OptionMenuInfo == NULL) || (PageId >= FASTBOOT_MENU_PAGE_MAX) ||
      (mActiveFastbootPage >= FASTBOOT_MENU_PAGE_MAX)) {
    return EFI_INVALID_PARAMETER;
  }

  mFastbootMenuPages[mActiveFastbootPage].SavedIndex =
      OptionMenuInfo->Info.OptionIndex;
  if (PageId == FASTBOOT_MENU_PAGE_RPMB) {
    InitFastbootRpmbPage ();
  }
  return ApplyFastbootMenuPage (OptionMenuInfo, PageId, 0U, NULL);
}

EFI_STATUS
RefreshFastbootRpmbSubmenu (IN OPTION_MENU_INFO *OptionMenuInfo)
{
  InitFastbootRpmbPage ();
  if ((OptionMenuInfo != NULL) &&
      (mActiveFastbootPage == FASTBOOT_MENU_PAGE_RPMB)) {
    return ApplyFastbootMenuPage (OptionMenuInfo,
                                  FASTBOOT_MENU_PAGE_RPMB,
                                  OptionMenuInfo->Info.OptionIndex,
                                  NULL);
  }
  return EFI_SUCCESS;
}

EFI_STATUS
ExitFastbootSubmenu (IN OPTION_MENU_INFO *OptionMenuInfo)
{
  FASTBOOT_MENU_PAGE_ID ParentId;
  UINT32 SavedIndex;

  if ((OptionMenuInfo == NULL) ||
      (mActiveFastbootPage >= FASTBOOT_MENU_PAGE_MAX)) {
    return EFI_INVALID_PARAMETER;
  }

  ParentId = mFastbootMenuPages[mActiveFastbootPage].ParentPageId;
  if (ParentId >= FASTBOOT_MENU_PAGE_MAX) {
    ParentId = FASTBOOT_MENU_PAGE_MAIN;
  }
  SavedIndex = mFastbootMenuPages[ParentId].SavedIndex;
  return ApplyFastbootMenuPage (OptionMenuInfo, ParentId, SavedIndex, NULL);
}

STATIC EFI_STATUS
FastbootMenuShowScreen (OPTION_MENU_INFO *OptionMenuInfo,
                        FASTBOOT_MENU_PAGE_ID InitialPage,
                        UINT32 InitialIndex,
                        BOOLEAN ResetSavedIndices)
{
  EFI_STATUS Status = EFI_SUCCESS;
  UINT32 Location = 0;
  UINT32 Height = 0;
  UINT32 i = 0;
  CHAR8 StrTemp[MAX_RSP_SIZE] = "";
  CHAR8 StrTemp1[MAX_RSP_SIZE] = "";
  CHAR8 TrailingBootMsg[MAX_MSG_SIZE] = "";
  CHAR8 RegionMsg[MAX_MSG_SIZE] = "";
  CHAR8 SuperMsg[MAX_MSG_SIZE] = "";
  CHAR8 BatteryMsg[MAX_MSG_SIZE] = "";
  CHAR8 LateNightMsg[MAX_MSG_SIZE] = "";
  CHAR8 SlotSuffix[MAX_GPT_NAME_SIZE] = "";

  ZeroMem (&OptionMenuInfo->Info, sizeof (MENU_OPTION_ITEM_INFO));
  mRtcAnchorLoaded = FALSE;
  mRtcAnchorValid = FALSE;
  mLastLateNightRawMsg[0] = '\0';
  mLastLateNightShown = FALSE;
  mLateNightRefreshInitialized = FALSE;

  InitFastbootRpmbPage ();
  if (InitialPage >= FASTBOOT_MENU_PAGE_MAX) {
    InitialPage = FASTBOOT_MENU_PAGE_MAIN;
  }

  if (ResetSavedIndices) {
    for (i = 0; i < FASTBOOT_MENU_PAGE_MAX; i++) {
      mFastbootMenuPages[i].SavedIndex = 0U;
    }
  }

  Status = ApplyFastbootMenuPage (OptionMenuInfo, InitialPage, InitialIndex,
                                  &Location);
  if (Status != EFI_SUCCESS)
    return Status;

  for (i = 0; i < ARRAY_SIZE (mFastbootCommonMsgInfo); i++) {
    switch (i) {
    case 0:
      {
        CONST CHAR8 *BannerModel = (CONST CHAR8 *)FixedPcdGetPtr (PcdSmbiosSystemModel);
        CHAR8 FirstLine[MAX_MSG_SIZE];
        if ((BannerModel == NULL) || (BannerModel[0] == '\0')) {
          BannerModel = (CONST CHAR8 *)FixedPcdGetPtr (PcdABLProduct);
        }
        AsciiSPrint (FirstLine,
                     sizeof (FirstLine),
                     "Post-ABL Fastboot (PABL-FB) for %a by WASDDestroy (with Gemini 4 Series and DeepSeek v4.1 Flash)",
                     BannerModel);
        AsciiStrCpyS (mFastbootCommonMsgInfo[i].Msg,
                      sizeof (mFastbootCommonMsgInfo[i].Msg),
                      "\n");
        AsciiStrCatS (mFastbootCommonMsgInfo[i].Msg,
                      sizeof (mFastbootCommonMsgInfo[i].Msg),
                      FirstLine);
        AsciiStrCatS (mFastbootCommonMsgInfo[i].Msg,
                      sizeof (mFastbootCommonMsgInfo[i].Msg),
                      "\nVolume up/down to browse menu, Power to select\n\n");
      }
      break;
    case 1:
      break;
    case 2:
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Product Name - %a",
                   (CONST CHAR8 *)FixedPcdGetPtr (PcdABLProduct));
      break;
    case 3:
      ZeroMem (StrTemp, sizeof (StrTemp));
      ZeroMem (StrTemp1, sizeof (StrTemp1));
      BoardHwPlatformName (StrTemp, sizeof (StrTemp));
      GetRootDeviceType (StrTemp1, sizeof (StrTemp1));
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Variant - %a %a", StrTemp, StrTemp1);
      break;
    case 4:
      {
        CHAR8  UpdVerName[32] = "";
        UINT32 UpdVerCode = 0U;
        if (IsPostAblUpdateAvailable (UpdVerName, sizeof (UpdVerName), &UpdVerCode)) {
          AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                       sizeof (mFastbootCommonMsgInfo[i].Msg),
                       "PABL-FB Version - %a [Update: %a (#%u)]",
                       PABL_FB_VERSION_STR, UpdVerName, UpdVerCode);
          mFastbootCommonMsgInfo[i].FgColor = BGR_YELLOW;
        } else {
          AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                       sizeof (mFastbootCommonMsgInfo[i].Msg),
                       "PABL-FB Version - %a", PABL_FB_VERSION_STR);
          mFastbootCommonMsgInfo[i].FgColor = BGR_WHITE;
        }
      }
      break;
    case 5:
      if (!OemPlatformFormatBuildDisplayIdLine (GetOemBootOps (),
                                                mFastbootCommonMsgInfo[i].Msg,
                                                sizeof (mFastbootCommonMsgInfo[i].Msg))) {
        mFastbootCommonMsgInfo[i].Location = 0;
        continue;
      }
      break;
    case 6:
      ZeroMem (StrTemp, sizeof (StrTemp));
      BoardSerialNum (StrTemp, MAX_RSP_SIZE);
      OemPlatformFormatSerialLine (StrTemp,
                                   mFastbootCommonMsgInfo[i].Msg,
                                   sizeof (mFastbootCommonMsgInfo[i].Msg));
      break;
    case 7:
      if (!OemPlatformFormatSecondarySerialLine (GetOemBootOps (),
                                                 mFastbootCommonMsgInfo[i].Msg,
                                                 sizeof (mFastbootCommonMsgInfo[i].Msg))) {
        mFastbootCommonMsgInfo[i].Location = 0;
        continue;
      }
      break;
    case 8:
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Secure Boot - %a",
                   IsSecureBootEnabled () ? "yes" : "no");
      break;
    case 9:
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Device State - %a",
                   IsUnlocked () ? "unlocked" : "locked");
      break;
    case FASTBOOT_CURRENT_SLOT_INDEX:
      UnicodeStrToAsciiStrS (GetCurrentSlotSuffix ().Suffix,
                             SlotSuffix, sizeof (SlotSuffix));
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Current Slot - %a",
                   SlotSuffix[0] != '\0' ? SlotSuffix : "non-AB");
      AsciiStrCpyS (mLastCurrentSlotRawMsg, sizeof (mLastCurrentSlotRawMsg),
                    mFastbootCommonMsgInfo[i].Msg);
      break;
    case FASTBOOT_PRIMARY_BOOT_INDEX:
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Primary Boot OS - %a",
                   GetPrimaryBootTargetName (GetPrimaryBootTarget ()));
      AsciiStrCpyS (mLastPrimaryBootRawMsg, sizeof (mLastPrimaryBootRawMsg),
                    mFastbootCommonMsgInfo[i].Msg);
      break;
    case FASTBOOT_TRAILING_BOOT_INDEX:
      FormatFastbootTrailingBootInfo (TrailingBootMsg, sizeof (TrailingBootMsg),
                                      &mFastbootCommonMsgInfo[i].FgColor);
      AsciiStrCpyS (mFastbootCommonMsgInfo[i].Msg,
                    sizeof (mFastbootCommonMsgInfo[i].Msg), TrailingBootMsg);
      AsciiStrCpyS (mLastTrailingBootRawMsg, sizeof (mLastTrailingBootRawMsg),
                    TrailingBootMsg);
      mLastTrailingBootFgColor = mFastbootCommonMsgInfo[i].FgColor;
      mTrailingBootRefreshInitialized = TRUE;
      break;
    case FASTBOOT_REGION_INFO_INDEX:
      {
        OEM_UI_COLOR OemColor = OEM_UI_COLOR_WHITE;
        if (!OemPlatformFormatRegionLine (GetOemBootOps (),
                                          RegionMsg,
                                          sizeof (RegionMsg),
                                          &OemColor)) {
          mFastbootCommonMsgInfo[i].Location = 0;
          mRegionRefreshInitialized = FALSE;
          continue;
        }
        mFastbootCommonMsgInfo[i].FgColor = MapOemUiColor (OemColor);
        AsciiStrCpyS (mFastbootCommonMsgInfo[i].Msg,
                      sizeof (mFastbootCommonMsgInfo[i].Msg), RegionMsg);
        AsciiStrCpyS (mLastRegionRawMsg, sizeof (mLastRegionRawMsg), RegionMsg);
        mLastRegionFgColor = mFastbootCommonMsgInfo[i].FgColor;
        mRegionRefreshInitialized = TRUE;
      }
      break;
    case FASTBOOT_SUPER_INFO_INDEX:
      FormatFastbootSuperInfo (SuperMsg, sizeof (SuperMsg),
                               &mFastbootCommonMsgInfo[i].FgColor, FALSE);
      AsciiStrCpyS (mFastbootCommonMsgInfo[i].Msg,
                    sizeof (mFastbootCommonMsgInfo[i].Msg), SuperMsg);
      AsciiStrCpyS (mLastSuperRawMsg, sizeof (mLastSuperRawMsg), SuperMsg);
      mLastSuperFgColor = mFastbootCommonMsgInfo[i].FgColor;
      mSuperRefreshInitialized = TRUE;
      break;
    case FASTBOOT_BATTERY_INFO_INDEX:
      FormatFastbootBatteryInfo (BatteryMsg, sizeof (BatteryMsg),
                                 &mFastbootCommonMsgInfo[i].FgColor);
      AsciiStrCpyS (mFastbootCommonMsgInfo[i].Msg,
                    sizeof (mFastbootCommonMsgInfo[i].Msg), BatteryMsg);
      AsciiStrCpyS (mLastBatteryRawMsg, sizeof (mLastBatteryRawMsg), BatteryMsg);
      mLastBatteryFgColor = mFastbootCommonMsgInfo[i].FgColor;
      mLastBatteryRefreshMs = GetTimerCountms ();
      mBatteryRefreshInitialized = TRUE;
      break;
    }

    mFastbootCommonMsgInfo[i].Location = Location;
    if (i == 0) {
      Status = DrawMenuWithColorSpans (&mFastbootCommonMsgInfo[i],
                                       mFastbootPromptSpans,
                                       ARRAY_SIZE (mFastbootPromptSpans),
                                       &Height);
    } else {
      Status = DrawMenu (&mFastbootCommonMsgInfo[i], &Height);
    }
    if (Status != EFI_SUCCESS)
      return Status;
    Location += Height;
  }

  mFastbootLateNightMsgInfo.Location = Location;
  mFastbootLateNightMsgInfo.FgColor = BGR_LIGHTBLUE;
  mFastbootLateNightMsgInfo.BgColor = BGR_BLACK;
  mLateNightRefreshInitialized = TRUE;
  if (FormatFastbootLateNightTip (LateNightMsg, sizeof (LateNightMsg))) {
    AsciiStrCpyS (mFastbootLateNightMsgInfo.Msg,
                  sizeof (mFastbootLateNightMsgInfo.Msg), LateNightMsg);
    AsciiStrCpyS (mLastLateNightRawMsg, sizeof (mLastLateNightRawMsg),
                  LateNightMsg);
    mLastLateNightShown = TRUE;
    Status = DrawMenu (&mFastbootLateNightMsgInfo, &Height);
    if (Status != EFI_SUCCESS)
      return Status;
    Location += Height;
  }

  OptionMenuInfo->Info.MenuType = DISPLAY_MENU_FASTBOOT;
  OptionMenuInfo->Info.OptionNum =
      mFastbootMenuPages[InitialPage].OptionCount;
  mFastbootMenuVisible = TRUE;

  return Status;
}

VOID RefreshFastbootDeviceInfo (VOID)
{
  EFI_STATUS Status;
  UINT64 NowMs;
  UINT32 Height = 0;
  UINT32 FgColor = BGR_WHITE;
  CHAR8 RawMsg[MAX_MSG_SIZE] = "";
  CHAR8 LateNightRawMsg[MAX_MSG_SIZE] = "";
  BOOLEAN ShowLateNightNow = FALSE;

  if (!IsEnableDisplayMenuFlagSupported () ||
      !mFastbootMenuVisible ||
      !mBatteryRefreshInitialized ||
      (gMenuInfo.Info.MenuType != DISPLAY_MENU_FASTBOOT) ||
      (mFastbootCommonMsgInfo[FASTBOOT_BATTERY_INFO_INDEX].Location == 0)) {
    return;
  }

  NowMs = GetTimerCountms ();
  if ((NowMs >= mLastBatteryRefreshMs) &&
      ((NowMs - mLastBatteryRefreshMs) < FASTBOOT_BATTERY_REFRESH_INTERVAL_MS)) {
    return;
  }
  mLastBatteryRefreshMs = NowMs;

  FormatFastbootBatteryInfo (RawMsg, sizeof (RawMsg), &FgColor);
  if ((AsciiStrCmp (RawMsg, mLastBatteryRawMsg) != 0) ||
      (FgColor != mLastBatteryFgColor)) {
    AsciiStrCpyS (mFastbootCommonMsgInfo[FASTBOOT_BATTERY_INFO_INDEX].Msg,
                  sizeof (mFastbootCommonMsgInfo[FASTBOOT_BATTERY_INFO_INDEX].Msg),
                  RawMsg);
    mFastbootCommonMsgInfo[FASTBOOT_BATTERY_INFO_INDEX].FgColor = FgColor;
    Status = DrawMenu (&mFastbootCommonMsgInfo[FASTBOOT_BATTERY_INFO_INDEX], &Height);
    if (!EFI_ERROR (Status)) {
      AsciiStrCpyS (mLastBatteryRawMsg, sizeof (mLastBatteryRawMsg), RawMsg);
      mLastBatteryFgColor = FgColor;
    }
  }

  if (mLateNightRefreshInitialized && (mFastbootLateNightMsgInfo.Location != 0)) {
    ShowLateNightNow = FormatFastbootLateNightTip (LateNightRawMsg,
                                                   sizeof (LateNightRawMsg));
    if ((ShowLateNightNow != mLastLateNightShown) ||
        (ShowLateNightNow &&
         (AsciiStrCmp (LateNightRawMsg, mLastLateNightRawMsg) != 0))) {
      AsciiStrCpyS (mFastbootLateNightMsgInfo.Msg,
                    sizeof (mFastbootLateNightMsgInfo.Msg), LateNightRawMsg);
      Status = DrawMenu (&mFastbootLateNightMsgInfo, &Height);
      if (!EFI_ERROR (Status)) {
        mLastLateNightShown = ShowLateNightNow;
        AsciiStrCpyS (mLastLateNightRawMsg, sizeof (mLastLateNightRawMsg),
                      LateNightRawMsg);
      }
    }
  }
}

VOID RefreshFastbootTrailingBootInfo (VOID)
{
  EFI_STATUS Status;
  UINT32 Height = 0;
  UINT32 FgColor = BGR_WHITE;
  CHAR8 RawMsg[MAX_MSG_SIZE] = "";
  CHAR8 SlotSuffix[MAX_GPT_NAME_SIZE] = "";

  if (!IsEnableDisplayMenuFlagSupported () ||
      !mFastbootMenuVisible ||
      !mTrailingBootRefreshInitialized ||
      (gMenuInfo.Info.MenuType != DISPLAY_MENU_FASTBOOT)) {
    return;
  }

  if (mFastbootCommonMsgInfo[FASTBOOT_CURRENT_SLOT_INDEX].Location != 0) {
    UnicodeStrToAsciiStrS (GetCurrentSlotSuffix ().Suffix,
                           SlotSuffix, sizeof (SlotSuffix));
    AsciiSPrint (RawMsg, sizeof (RawMsg), "Current Slot - %a",
                 SlotSuffix[0] != '\0' ? SlotSuffix : "non-AB");
    if (AsciiStrCmp (RawMsg, mLastCurrentSlotRawMsg) != 0) {
      AsciiStrCpyS (mFastbootCommonMsgInfo[FASTBOOT_CURRENT_SLOT_INDEX].Msg,
                    sizeof (mFastbootCommonMsgInfo[FASTBOOT_CURRENT_SLOT_INDEX].Msg),
                    RawMsg);
      Status = DrawMenu (&mFastbootCommonMsgInfo[FASTBOOT_CURRENT_SLOT_INDEX],
                         &Height);
      if (!EFI_ERROR (Status)) {
        AsciiStrCpyS (mLastCurrentSlotRawMsg, sizeof (mLastCurrentSlotRawMsg),
                      RawMsg);
      }
    }
  }

  if (mFastbootCommonMsgInfo[FASTBOOT_PRIMARY_BOOT_INDEX].Location != 0) {
    AsciiSPrint (RawMsg, sizeof (RawMsg), "Primary Boot OS - %a",
                 GetPrimaryBootTargetName (GetPrimaryBootTarget ()));
    if (AsciiStrCmp (RawMsg, mLastPrimaryBootRawMsg) != 0) {
      AsciiStrCpyS (mFastbootCommonMsgInfo[FASTBOOT_PRIMARY_BOOT_INDEX].Msg,
                    sizeof (mFastbootCommonMsgInfo[FASTBOOT_PRIMARY_BOOT_INDEX].Msg),
                    RawMsg);
      Status = DrawMenu (&mFastbootCommonMsgInfo[FASTBOOT_PRIMARY_BOOT_INDEX],
                         &Height);
      if (!EFI_ERROR (Status)) {
        AsciiStrCpyS (mLastPrimaryBootRawMsg, sizeof (mLastPrimaryBootRawMsg),
                      RawMsg);
      }
    }
  }

  if (mFastbootCommonMsgInfo[FASTBOOT_TRAILING_BOOT_INDEX].Location != 0) {
    FormatFastbootTrailingBootInfo (RawMsg, sizeof (RawMsg), &FgColor);
    if ((AsciiStrCmp (RawMsg, mLastTrailingBootRawMsg) != 0) ||
        (FgColor != mLastTrailingBootFgColor)) {
      AsciiStrCpyS (mFastbootCommonMsgInfo[FASTBOOT_TRAILING_BOOT_INDEX].Msg,
                    sizeof (mFastbootCommonMsgInfo[FASTBOOT_TRAILING_BOOT_INDEX].Msg),
                    RawMsg);
      mFastbootCommonMsgInfo[FASTBOOT_TRAILING_BOOT_INDEX].FgColor = FgColor;
      Status = DrawMenu (&mFastbootCommonMsgInfo[FASTBOOT_TRAILING_BOOT_INDEX],
                         &Height);
      if (!EFI_ERROR (Status)) {
        AsciiStrCpyS (mLastTrailingBootRawMsg, sizeof (mLastTrailingBootRawMsg),
                      RawMsg);
        mLastTrailingBootFgColor = FgColor;
      }
    }
  }
}

VOID RefreshFastbootRegionInfo (VOID)
{
  EFI_STATUS Status;
  UINT32 Height = 0;
  UINT32 FgColor = BGR_WHITE;
  OEM_UI_COLOR OemColor = OEM_UI_COLOR_WHITE;
  CHAR8 RawMsg[MAX_MSG_SIZE] = "";

  if (!IsEnableDisplayMenuFlagSupported () ||
      !mFastbootMenuVisible ||
      !mRegionRefreshInitialized ||
      (gMenuInfo.Info.MenuType != DISPLAY_MENU_FASTBOOT) ||
      (mFastbootCommonMsgInfo[FASTBOOT_REGION_INFO_INDEX].Location == 0)) {
    return;
  }

  if (!OemPlatformFormatRegionLine (GetOemBootOps (),
                                    RawMsg,
                                    sizeof (RawMsg),
                                    &OemColor)) {
    return;
  }
  FgColor = MapOemUiColor (OemColor);
  if ((AsciiStrCmp (RawMsg, mLastRegionRawMsg) != 0) ||
      (FgColor != mLastRegionFgColor)) {
    AsciiStrCpyS (mFastbootCommonMsgInfo[FASTBOOT_REGION_INFO_INDEX].Msg,
                  sizeof (mFastbootCommonMsgInfo[FASTBOOT_REGION_INFO_INDEX].Msg),
                  RawMsg);
    mFastbootCommonMsgInfo[FASTBOOT_REGION_INFO_INDEX].FgColor = FgColor;
    Status = DrawMenu (&mFastbootCommonMsgInfo[FASTBOOT_REGION_INFO_INDEX],
                       &Height);
    if (!EFI_ERROR (Status)) {
      AsciiStrCpyS (mLastRegionRawMsg, sizeof (mLastRegionRawMsg), RawMsg);
      mLastRegionFgColor = FgColor;
    }
  }
}

VOID RefreshFastbootSuperInfo (VOID)
{
  EFI_STATUS Status;
  UINT32 Height = 0;
  UINT32 FgColor = BGR_WHITE;
  CHAR8 RawMsg[MAX_MSG_SIZE] = "";

  if (!IsEnableDisplayMenuFlagSupported () ||
      !mFastbootMenuVisible ||
      !mSuperRefreshInitialized ||
      (gMenuInfo.Info.MenuType != DISPLAY_MENU_FASTBOOT) ||
      (mFastbootCommonMsgInfo[FASTBOOT_SUPER_INFO_INDEX].Location == 0)) {
    return;
  }

  FormatFastbootSuperInfo (RawMsg, sizeof (RawMsg), &FgColor, TRUE);
  if ((AsciiStrCmp (RawMsg, mLastSuperRawMsg) != 0) ||
      (FgColor != mLastSuperFgColor)) {
    AsciiStrCpyS (mFastbootCommonMsgInfo[FASTBOOT_SUPER_INFO_INDEX].Msg,
                  sizeof (mFastbootCommonMsgInfo[FASTBOOT_SUPER_INFO_INDEX].Msg),
                  RawMsg);
    mFastbootCommonMsgInfo[FASTBOOT_SUPER_INFO_INDEX].FgColor = FgColor;
    Status = DrawMenu (&mFastbootCommonMsgInfo[FASTBOOT_SUPER_INFO_INDEX],
                       &Height);
    if (!EFI_ERROR (Status)) {
      AsciiStrCpyS (mLastSuperRawMsg, sizeof (mLastSuperRawMsg), RawMsg);
      mLastSuperFgColor = FgColor;
    }
  }
}

VOID SuspendFastbootMenuDisplay (VOID)
{
  mFastbootMenuVisible = FALSE;
  if (mActiveFastbootPage < FASTBOOT_MENU_PAGE_MAX) {
    mReturnFastbootPage = mActiveFastbootPage;
    mFastbootMenuPages[mActiveFastbootPage].SavedIndex =
        gMenuInfo.Info.OptionIndex;
  }
}

STATIC VOID
DisplayFastbootMenuInternal (IN FASTBOOT_MENU_PAGE_ID InitialPage,
                             IN UINT32 InitialIndex,
                             IN BOOLEAN ResetSavedIndices)
{
  EFI_STATUS Status;
  OPTION_MENU_INFO *OptionMenuInfo;

  if (IsEnableDisplayMenuFlagSupported ()) {
    OptionMenuInfo = &gMenuInfo;
    DrawMenuInit ();
    DEBUG ((EFI_D_WARN, "\v[Fastboot] Log output confined to bottom 1/3\n"));
    OptionMenuInfo->LastMenuType = OptionMenuInfo->Info.MenuType;

    Status = FastbootMenuShowScreen (OptionMenuInfo,
                                     InitialPage,
                                     InitialIndex,
                                     ResetSavedIndices);
    if (Status != EFI_SUCCESS) {
      DEBUG ((EFI_D_ERROR, "Unable to show fastboot menu on screen: %r\n",
              Status));
      return;
    }

    MenuKeysDetectionInit (OptionMenuInfo);
    DEBUG ((EFI_D_VERBOSE, "Creating fastboot menu keys detect event\n"));
  }
}

VOID DisplayFastbootMenu (VOID)
{
  mReturnFastbootPage = FASTBOOT_MENU_PAGE_MAIN;
  DisplayFastbootMenuInternal (FASTBOOT_MENU_PAGE_MAIN, 0U, TRUE);
}

VOID ResumeFastbootMenu (VOID)
{
  FASTBOOT_MENU_PAGE_ID Page = FASTBOOT_MENU_PAGE_MAIN;
  UINT32                Idx = 0U;

  if (mReturnFastbootPage < FASTBOOT_MENU_PAGE_MAX) {
    Page = mReturnFastbootPage;
    Idx = mFastbootMenuPages[Page].SavedIndex;
  }
  DisplayFastbootMenuInternal (Page, Idx, FALSE);
}
