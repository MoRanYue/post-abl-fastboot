/** @file
 *
 *  Copyright (c) 2011-2015, ARM Limited. All rights reserved.
 *
 *  This program and the accompanying materials
 *  are licensed and made available under the terms and conditions of the BSD
 *License
 *  which accompanies this distribution.  The full text of the license may be
 *found at
 *  http://opensource.org/licenses/bsd-license.php
 *
 *  THE PROGRAM IS DISTRIBUTED UNDER THE BSD LICENSE ON AN "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR REPRESENTATIONS OF ANY KIND, EITHER EXPRESS OR
 *IMPLIED.
 *
 **/

#include "ShutdownServices.h"

#include <FastbootLib/FastbootCmds.h>
#include <Guid/ArmMpCoreInfo.h>
#include <Guid/FileInfo.h>
#include <Guid/GlobalVariable.h>
#include <Library/ArmLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/HobLib.h>
#include <Library/LinuxLoaderLib.h>
#include <Library/PrintLib.h>
#include <Library/SerialPortLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>

#define PMK8550_PON_SOFT_SPARE_BUS_ID    0U
#define PMK8550_PON_SOFT_SPARE_SLAVE_ID  0U
#define PMK8550_SDAM2_RESTART_REG        0x7148U
#define PMK8550_PON_SOFT_SPARE_MASK      0xFEU

typedef struct _EFI_QCOM_SPMI_PROTOCOL EFI_QCOM_SPMI_PROTOCOL;

typedef
UINT32
(EFIAPI *EFI_SPMI_READ_LONG) (
  IN EFI_QCOM_SPMI_PROTOCOL *This,
  IN UINT32                  BusId,
  IN UINT32                  SlaveId,
  IN UINT32                  Priority,
  IN UINT32                  RegAddr,
  OUT UINT8                 *Data,
  IN UINT32                  DataLen,
  OUT UINT32                *TotalBytesRead OPTIONAL
  );

typedef
UINT32
(EFIAPI *EFI_SPMI_WRITE_LONG) (
  IN EFI_QCOM_SPMI_PROTOCOL *This,
  IN UINT32                  BusId,
  IN UINT32                  SlaveId,
  IN UINT32                  Priority,
  IN UINT32                  RegAddr,
  IN UINT8                  *Data,
  IN UINT32                  DataLen
  );

struct _EFI_QCOM_SPMI_PROTOCOL {
  UINT64              Revision;
  EFI_SPMI_READ_LONG  ReadLong;
  EFI_SPMI_WRITE_LONG WriteLong;
};

STATIC EFI_GUID mQcomSpmiProtocolGuid = {
  0xfa5f306b,
  0xf47d,
  0x4ac4,
  { 0xa4, 0x7d, 0x88, 0x2f, 0x82, 0x04, 0xec, 0x30 }
};

STATIC VOID
SyncPmicSoftSpareRebootReason (
  IN UINT8 RebootReason
  )
{
  EFI_STATUS             Status;
  EFI_QCOM_SPMI_PROTOCOL *Spmi = NULL;
  UINT8                  OldVal = 0;
  UINT8                  NewVal = 0;
  UINT32                 BytesRead = 0;
  UINT32                 SpmiRes;

  Status = gBS->LocateProtocol (&mQcomSpmiProtocolGuid, NULL, (VOID **)&Spmi);
  if (EFI_ERROR (Status) || Spmi == NULL ||
      Spmi->ReadLong == NULL || Spmi->WriteLong == NULL) {
    DEBUG ((EFI_D_ERROR,
            "PM_PON_SOFT_SPARE(0x7148): LocateProtocol(SPMI) failed: %r\n",
            Status));
    return;
  }

  SpmiRes = Spmi->ReadLong (Spmi,
                            PMK8550_PON_SOFT_SPARE_BUS_ID,
                            PMK8550_PON_SOFT_SPARE_SLAVE_ID,
                            0,
                            PMK8550_SDAM2_RESTART_REG,
                            &OldVal,
                            1,
                            &BytesRead);
  if (SpmiRes != 0) {
    DEBUG ((EFI_D_ERROR,
            "PM_PON_SOFT_SPARE(0x7148): ReadLong failed: res=0x%x\n",
            SpmiRes));
    return;
  }

  NewVal = (UINT8)((OldVal & 0x01U) |
                   (((UINT32)RebootReason << 1) & PMK8550_PON_SOFT_SPARE_MASK));
  if (NewVal != OldVal) {
    SpmiRes = Spmi->WriteLong (Spmi,
                               PMK8550_PON_SOFT_SPARE_BUS_ID,
                               PMK8550_PON_SOFT_SPARE_SLAVE_ID,
                               0,
                               PMK8550_SDAM2_RESTART_REG,
                               &NewVal,
                               1);
    if (SpmiRes != 0) {
      DEBUG ((EFI_D_ERROR,
              "PM_PON_SOFT_SPARE(0x7148): WriteLong(0x%02x) failed: res=0x%x\n",
              NewVal,
              SpmiRes));
      return;
    }
  }

  DEBUG ((EFI_D_WARN,
          "PM_PON_SOFT_SPARE(0x7148): 0x%02x -> 0x%02x (reason=%u)\n",
          OldVal,
          NewVal,
          RebootReason));
}

EFI_STATUS ShutdownUefiBootServices (VOID)
{
  EFI_STATUS Status;
  UINTN MemoryMapSize;
  EFI_MEMORY_DESCRIPTOR *MemoryMap;
  UINTN MapKey;
  UINTN DescriptorSize;
  UINT32 DescriptorVersion;
  UINTN Pages;

  WaitForFlashFinished ();

  MemoryMap = NULL;
  MemoryMapSize = 0;
  Pages = 0;

  do {
    Status = gBS->GetMemoryMap (&MemoryMapSize, MemoryMap, &MapKey,
                                &DescriptorSize, &DescriptorVersion);
    if (Status == EFI_BUFFER_TOO_SMALL) {

      Pages = EFI_SIZE_TO_PAGES (MemoryMapSize) + 1;
      MemoryMap = AllocatePages (Pages);
      if (!MemoryMap) {
        DEBUG ((EFI_D_ERROR, "Failed to allocate pages for memory map\n"));
        return EFI_OUT_OF_RESOURCES;
      }

      //
      // Get System MemoryMap
      //
      Status = gBS->GetMemoryMap (&MemoryMapSize, MemoryMap, &MapKey,
                                  &DescriptorSize, &DescriptorVersion);
    }

    // Don't do anything between the GetMemoryMap() and ExitBootServices()
    if (!EFI_ERROR (Status)) {
      Status = gBS->ExitBootServices (gImageHandle, MapKey);
      if (EFI_ERROR (Status)) {
        FreePages (MemoryMap, Pages);
        MemoryMap = NULL;
        MemoryMapSize = 0;
      }
    }
  } while (EFI_ERROR (Status));

  return Status;
}

EFI_STATUS PreparePlatformHardware (VOID)
{
  ArmDisableBranchPrediction ();

  /* ArmDisableAllExceptions */
  ArmDisableInterrupts ();
  ArmDisableAsynchronousAbort ();

  // Clean, invalidate, disable data cache
  WriteBackInvalidateDataCache ();
  InvalidateInstructionCache ();

  ArmDisableDataCache ();
  ArmDisableInstructionCache ();
  ArmDisableMmu ();
  ArmInvalidateTlb ();
  return EFI_SUCCESS;
}

VOID
RebootDevice (UINT8 RebootReason)
{
  ResetDataType ResetData;
  EFI_STATUS Status = EFI_INVALID_PARAMETER;

  WaitForFlashFinished ();

  if (RebootReason != EMERGENCY_DLOAD) {
    SyncPmicSoftSpareRebootReason (RebootReason);
  }

  StrnCpyS (ResetData.DataBuffer, ARRAY_SIZE (ResetData.DataBuffer),
            (CONST CHAR16 *)STR_RESET_PARAM, ARRAY_SIZE (STR_RESET_PARAM) - 1);
  ResetData.Bdata = RebootReason;
  if (RebootReason == NORMAL_MODE)
    Status = EFI_SUCCESS;

  if (RebootReason == EMERGENCY_DLOAD)
    gRT->ResetSystem (EfiResetPlatformSpecific, EFI_SUCCESS,
                      StrSize ((CONST CHAR16 *)STR_RESET_PLAT_SPECIFIC_EDL),
                      STR_RESET_PLAT_SPECIFIC_EDL);

  gRT->ResetSystem (EfiResetCold, Status, sizeof (ResetDataType),
                    (VOID *)&ResetData);
}

VOID ShutdownDevice (VOID)
{
  EFI_STATUS Status = EFI_INVALID_PARAMETER;

  WaitForFlashFinished ();

  gRT->ResetSystem (EfiResetShutdown, Status, 0, NULL);

  /* Flow never comes here and is fatal if it comes here.*/
  ASSERT (0);
}
