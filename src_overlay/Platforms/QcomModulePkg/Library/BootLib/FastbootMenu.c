/* Copyright (c) 2016-2020, The Linux Foundation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "AutoGen.h"
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DeviceInfo.h>
#include <Library/DrawUI.h>
#include <Library/FastbootMenu.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MenuKeysDetection.h>
#include <Library/PartitionTableUpdate.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UpdateDeviceTree.h>
#include <Library/BootLinux.h>
#include <Protocol/EFIVerifiedBoot.h>
#include <Uefi.h>

STATIC OPTION_MENU_INFO gMenuInfo;

STATIC MENU_MSG_INFO mFastbootOptionTitle[] = {
    {{"START"},
     BIG_FACTOR,
     BGR_GREEN,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RESTART},
    {{"Boot to ESP"},
     BIG_FACTOR,
     BGR_CYAN,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     BOOT_ESP},
    {{"Toggle Primary Boot OS"},
     BIG_FACTOR,
     BGR_YELLOW,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     TOGGLE_PRIMARY_OS},
    {{"Reboot to Post-ABL Fastboot"},
     BIG_FACTOR,
     BGR_CYAN,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     REBOOT_POST_ABL_FASTBOOT},
    {{"Reboot to ABL"},
     BIG_FACTOR,
     BGR_RED,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     FASTBOOT},
    {{"Recovery mode"},
     BIG_FACTOR,
     BGR_RED,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RECOVER},
    {{"Power off"},
     BIG_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     POWEROFF},
    {{"Boot to Alternate Slot"},
     BIG_FACTOR,
     BGR_YELLOW,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     ALTERNATE_SLOT},
};

STATIC MENU_MSG_INFO mFastbootCommonMsgInfo[] = {
    {{"\nPress Volume Up or Down button to change selection\n"
      "Press Power button to select\n\n"},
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
    {{"Bootloader Version - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"Baseband Version - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"Serial Number - "},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"PSN - "},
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
     COMMON,
     0,
     NOACTION},
    {{"Primary Boot OS - "},
     COMMON_FACTOR,
     BGR_CYAN,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
};

EFI_STATUS
UpdateFastbootOptionItem (UINT32 OptionItem, UINT32 *pLocation)
{
  EFI_STATUS Status = EFI_SUCCESS;
  UINT32 Location = 0;
  UINT32 Height = 0;
  MENU_MSG_INFO *FastbootLineInfo = NULL;

  FastbootLineInfo = AllocateZeroPool (sizeof (MENU_MSG_INFO));
  if (FastbootLineInfo == NULL) {
    DEBUG ((EFI_D_ERROR, "Failed to allocate zero pool.\n"));
    return EFI_OUT_OF_RESOURCES;
  }

  SetMenuMsgInfo (FastbootLineInfo, "__________", COMMON_FACTOR,
                  mFastbootOptionTitle[OptionItem].FgColor,
                  mFastbootOptionTitle[OptionItem].BgColor, LINEATION, Location,
                  NOACTION);
  Status = DrawMenu (FastbootLineInfo, &Height);
  if (Status != EFI_SUCCESS)
    goto Exit;
  Location += Height;

  mFastbootOptionTitle[OptionItem].Location = Location;
  Status = DrawMenu (&mFastbootOptionTitle[OptionItem], &Height);
  if (Status != EFI_SUCCESS)
    goto Exit;
  Location += Height;

  FastbootLineInfo->Location = Location;
  Status = DrawMenu (FastbootLineInfo, &Height);
  if (Status != EFI_SUCCESS)
    goto Exit;
  Location += Height;

Exit:
  FreePool (FastbootLineInfo);
  FastbootLineInfo = NULL;

  if (pLocation != NULL)
    *pLocation = Location;

  return Status;
}

STATIC EFI_STATUS
FastbootMenuShowScreen (OPTION_MENU_INFO *OptionMenuInfo)
{
  EFI_STATUS Status = EFI_SUCCESS;
  UINT32 Location = 0;
  UINT32 OptionItem = 0;
  UINT32 Height = 0;
  UINT32 i = 0;
  CHAR8 StrTemp[MAX_RSP_SIZE] = "";
  CHAR8 StrTemp1[MAX_RSP_SIZE] = "";
  CHAR8 VersionTemp[MAX_VERSION_LEN] = "";
  CHAR8 SlotSuffix[MAX_GPT_NAME_SIZE] = "";

  ZeroMem (&OptionMenuInfo->Info, sizeof (MENU_OPTION_ITEM_INFO));

  OptionMenuInfo->Info.MsgInfo = mFastbootOptionTitle;
  for (i = 0; i < ARRAY_SIZE (mFastbootOptionTitle); i++) {
    OptionMenuInfo->Info.OptionItems[i] = i;
  }
  OptionItem =
      OptionMenuInfo->Info.OptionItems[OptionMenuInfo->Info.OptionIndex];
  Status = UpdateFastbootOptionItem (OptionItem, &Location);
  if (Status != EFI_SUCCESS)
    return Status;

  for (i = 0; i < ARRAY_SIZE (mFastbootCommonMsgInfo); i++) {
    switch (i) {
    case 0:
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
      ZeroMem (VersionTemp, sizeof (VersionTemp));
      GetBootloaderVersion (VersionTemp, sizeof (VersionTemp));
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Bootloader Version - %a", VersionTemp);
      break;
    case 5:
      ZeroMem (VersionTemp, sizeof (VersionTemp));
      GetRadioVersion (VersionTemp, sizeof (VersionTemp));
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Baseband Version - %a", VersionTemp);
      break;
    case 6:
      ZeroMem (StrTemp, sizeof (StrTemp));
      BoardSerialNum (StrTemp, MAX_RSP_SIZE);
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Serial Number - %a", StrTemp);
      break;
    case 7:
      ZeroMem (StrTemp, sizeof (StrTemp));
      if (EFI_ERROR (BoardReadLenovoPsn (StrTemp, sizeof (StrTemp))) ||
          (StrTemp[0] == '\0')) {
        AsciiStrCpyS (StrTemp, sizeof (StrTemp), "N/A");
      }
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "PSN - %a", StrTemp);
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
    case 10:
      UnicodeStrToAsciiStrS (GetCurrentSlotSuffix ().Suffix,
                             SlotSuffix, sizeof (SlotSuffix));
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Current Slot - %a",
                   SlotSuffix[0] != '\0' ? SlotSuffix : "non-AB");
      break;
    case 11:
      AsciiSPrint (mFastbootCommonMsgInfo[i].Msg,
                   sizeof (mFastbootCommonMsgInfo[i].Msg),
                   "Primary Boot OS - %a",
                   IsPrimaryBootEspEnabled () ? "UEFI ESP" : "Post-ABL Fastboot");
      break;
    }

    mFastbootCommonMsgInfo[i].Location = Location;
    Status = DrawMenu (&mFastbootCommonMsgInfo[i], &Height);
    if (Status != EFI_SUCCESS)
      return Status;
    Location += Height;
  }

  OptionMenuInfo->Info.MenuType = DISPLAY_MENU_FASTBOOT;
  OptionMenuInfo->Info.OptionNum = ARRAY_SIZE (mFastbootOptionTitle);

  return Status;
}

VOID DisplayFastbootMenu (VOID)
{
  EFI_STATUS Status;
  OPTION_MENU_INFO *OptionMenuInfo;

  if (IsEnableDisplayMenuFlagSupported ()) {
    OptionMenuInfo = &gMenuInfo;
    DrawMenuInit ();
    DEBUG ((EFI_D_WARN, "\v[Fastboot] Log output confined to bottom 1/3\n"));
    OptionMenuInfo->LastMenuType = OptionMenuInfo->Info.MenuType;

    Status = FastbootMenuShowScreen (OptionMenuInfo);
    if (Status != EFI_SUCCESS) {
      DEBUG ((EFI_D_ERROR, "Unable to show fastboot menu on screen: %r\n",
              Status));
      return;
    }

    MenuKeysDetectionInit (OptionMenuInfo);
    DEBUG ((EFI_D_VERBOSE, "Creating fastboot menu keys detect event\n"));
  }
}
