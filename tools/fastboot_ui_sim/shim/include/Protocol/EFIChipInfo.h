#ifndef _SIM_EFI_CHIP_INFO_H_
#define _SIM_EFI_CHIP_INFO_H_

#include <Uefi.h>

typedef UINT32 EFIChipInfoVersionType;
typedef UINT32 EFIChipInfoFoundryIdType;
typedef UINT32 EFIChipInfoSerialNumType;

#define EFICHIPINFO_MAX_ID_LENGTH 16

typedef struct _EFI_CHIPINFO_PROTOCOL EFI_CHIPINFO_PROTOCOL;

typedef EFI_STATUS (EFIAPI *EFI_DALCHIPINFO_GET_SERIAL_NUMBER) (
  IN  EFI_CHIPINFO_PROTOCOL    *This,
  OUT EFIChipInfoSerialNumType *pnSerialNum
  );

struct _EFI_CHIPINFO_PROTOCOL {
  UINT64                           Revision;
  VOID                             *GetChipVersion;
  VOID                             *GetRawChipVersion;
  VOID                             *GetChipId;
  VOID                             *GetRawChipId;
  VOID                             *GetChipIdString;
  VOID                             *GetChipFamily;
  VOID                             *GetModemSupport;
  EFI_DALCHIPINFO_GET_SERIAL_NUMBER GetSerialNumber;
};

extern EFI_GUID gEfiChipInfoProtocolGuid;

#endif /* _SIM_EFI_CHIP_INFO_H_ */
