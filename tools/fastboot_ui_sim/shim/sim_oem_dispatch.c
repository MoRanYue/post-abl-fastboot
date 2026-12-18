#include <Library/OemPlatformLib.h>
#include <sim_host.h>

#define DECL_OEM_SET(Prefix) \
  EFI_STATUS Prefix##_OemPlatformGetSerialNum (IN CONST OEM_BOOT_OPS *, OUT CHAR8 *, IN UINT32); \
  BOOLEAN    Prefix##_OemPlatformIsProtectedPartition (IN CONST CHAR16 *); \
  VOID       Prefix##_OemPlatformPublishFastbootVars (IN CONST OEM_FASTBOOT_OPS *); \
  VOID       Prefix##_OemPlatformRegisterFastbootCmds (IN CONST OEM_FASTBOOT_OPS *); \
  VOID       Prefix##_OemPlatformRefreshRpmbVars (IN CONST OEM_FASTBOOT_OPS *); \
  VOID       Prefix##_OemPlatformAppendRpmbInfo (IN CONST OEM_FASTBOOT_OPS *); \
  BOOLEAN    Prefix##_OemPlatformFormatBuildDisplayIdLine (IN CONST OEM_BOOT_OPS *, OUT CHAR8 *, IN UINTN); \
  VOID       Prefix##_OemPlatformFormatSerialLine (IN CONST CHAR8 *, OUT CHAR8 *, IN UINTN); \
  BOOLEAN    Prefix##_OemPlatformFormatSecondarySerialLine (IN CONST OEM_BOOT_OPS *, OUT CHAR8 *, IN UINTN); \
  BOOLEAN    Prefix##_OemPlatformFormatRegionLine (IN CONST OEM_BOOT_OPS *, OUT CHAR8 *, IN UINTN, OUT OEM_UI_COLOR *); \
  BOOLEAN    Prefix##_OemPlatformSupportsRpmbRegionToggle (VOID); \
  EFI_STATUS Prefix##_OemPlatformGetRpmbRegionTogglePlan (IN CONST OEM_BOOT_OPS *, OUT CHAR8 *, IN UINT32, OUT CHAR8 *, IN UINT32); \
  EFI_STATUS Prefix##_OemPlatformToggleRpmbRegion (IN CONST OEM_BOOT_OPS *, IN OEM_WRITE_DEVINFO_OEM_PAYLOAD_FN, OUT CHAR8 *, IN UINT32); \
  VOID       Prefix##_OemPlatformAppendBootParams (IN CONST OEM_BOOT_OPS *, IN OEM_BOOT_PARAM_EMITTER, IN VOID *); \
  UINT32     Prefix##_OemPlatformPatchFirstStageInit (IN OUT UINT8 *, IN UINTN); \
  UINT32     Prefix##_OemPlatformGetFastbootHotkey (VOID);

DECL_OEM_SET(Lenovo)
DECL_OEM_SET(Xiaomi)
DECL_OEM_SET(Null)

EFI_STATUS
OemPlatformGetSerialNum (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *SerialBuf,
  IN  UINT32              BufLen
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformGetSerialNum (Ops, SerialBuf, BufLen);
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformGetSerialNum (Ops, SerialBuf, BufLen);
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformGetSerialNum (Ops, SerialBuf, BufLen);
  }
}

BOOLEAN
OemPlatformIsProtectedPartition (
  IN CONST CHAR16 *PartitionName
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformIsProtectedPartition (PartitionName);
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformIsProtectedPartition (PartitionName);
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformIsProtectedPartition (PartitionName);
  }
}

VOID
OemPlatformPublishFastbootVars (
  IN CONST OEM_FASTBOOT_OPS *Ops
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    Lenovo_OemPlatformPublishFastbootVars (Ops);
    break;
  case SIM_OEM_XIAOMI:
    Xiaomi_OemPlatformPublishFastbootVars (Ops);
    break;
  case SIM_OEM_NULL:
  default:
    Null_OemPlatformPublishFastbootVars (Ops);
    break;
  }
}

VOID
OemPlatformRegisterFastbootCmds (
  IN CONST OEM_FASTBOOT_OPS *Ops
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    Lenovo_OemPlatformRegisterFastbootCmds (Ops);
    break;
  case SIM_OEM_XIAOMI:
    Xiaomi_OemPlatformRegisterFastbootCmds (Ops);
    break;
  case SIM_OEM_NULL:
  default:
    Null_OemPlatformRegisterFastbootCmds (Ops);
    break;
  }
}

VOID
OemPlatformRefreshRpmbVars (
  IN CONST OEM_FASTBOOT_OPS *Ops
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    Lenovo_OemPlatformRefreshRpmbVars (Ops);
    break;
  case SIM_OEM_XIAOMI:
    Xiaomi_OemPlatformRefreshRpmbVars (Ops);
    break;
  case SIM_OEM_NULL:
  default:
    Null_OemPlatformRefreshRpmbVars (Ops);
    break;
  }
}

VOID
OemPlatformAppendRpmbInfo (
  IN CONST OEM_FASTBOOT_OPS *Ops
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    Lenovo_OemPlatformAppendRpmbInfo (Ops);
    break;
  case SIM_OEM_XIAOMI:
    Xiaomi_OemPlatformAppendRpmbInfo (Ops);
    break;
  case SIM_OEM_NULL:
  default:
    Null_OemPlatformAppendRpmbInfo (Ops);
    break;
  }
}

BOOLEAN
OemPlatformFormatBuildDisplayIdLine (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *Msg,
  IN  UINTN               MsgSize
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformFormatBuildDisplayIdLine (Ops, Msg, MsgSize);
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformFormatBuildDisplayIdLine (Ops, Msg, MsgSize);
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformFormatBuildDisplayIdLine (Ops, Msg, MsgSize);
  }
}

VOID
OemPlatformFormatSerialLine (
  IN  CONST CHAR8 *SerialStr,
  OUT CHAR8       *Msg,
  IN  UINTN        MsgSize
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    Lenovo_OemPlatformFormatSerialLine (SerialStr, Msg, MsgSize);
    break;
  case SIM_OEM_XIAOMI:
    Xiaomi_OemPlatformFormatSerialLine (SerialStr, Msg, MsgSize);
    break;
  case SIM_OEM_NULL:
  default:
    Null_OemPlatformFormatSerialLine (SerialStr, Msg, MsgSize);
    break;
  }
}

BOOLEAN
OemPlatformFormatSecondarySerialLine (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *Msg,
  IN  UINTN               MsgSize
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformFormatSecondarySerialLine (Ops, Msg, MsgSize);
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformFormatSecondarySerialLine (Ops, Msg, MsgSize);
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformFormatSecondarySerialLine (Ops, Msg, MsgSize);
  }
}

BOOLEAN
OemPlatformFormatRegionLine (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *Msg,
  IN  UINTN               MsgSize,
  OUT OEM_UI_COLOR       *OutColor
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformFormatRegionLine (Ops, Msg, MsgSize, OutColor);
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformFormatRegionLine (Ops, Msg, MsgSize, OutColor);
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformFormatRegionLine (Ops, Msg, MsgSize, OutColor);
  }
}

BOOLEAN
OemPlatformSupportsRpmbRegionToggle (
  VOID
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformSupportsRpmbRegionToggle ();
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformSupportsRpmbRegionToggle ();
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformSupportsRpmbRegionToggle ();
  }
}

EFI_STATUS
OemPlatformGetRpmbRegionTogglePlan (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *CurrentRegion,
  IN  UINT32              CurrentRegionLen,
  OUT CHAR8              *TargetRegion,
  IN  UINT32              TargetRegionLen
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformGetRpmbRegionTogglePlan (Ops, CurrentRegion, CurrentRegionLen, TargetRegion, TargetRegionLen);
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformGetRpmbRegionTogglePlan (Ops, CurrentRegion, CurrentRegionLen, TargetRegion, TargetRegionLen);
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformGetRpmbRegionTogglePlan (Ops, CurrentRegion, CurrentRegionLen, TargetRegion, TargetRegionLen);
  }
}

EFI_STATUS
OemPlatformToggleRpmbRegion (
  IN  CONST OEM_BOOT_OPS              *Ops,
  IN  OEM_WRITE_DEVINFO_OEM_PAYLOAD_FN WriteDevInfoOemPayload,
  OUT CHAR8                           *NewRegion OPTIONAL,
  IN  UINT32                           NewRegionLen
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformToggleRpmbRegion (Ops, WriteDevInfoOemPayload, NewRegion, NewRegionLen);
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformToggleRpmbRegion (Ops, WriteDevInfoOemPayload, NewRegion, NewRegionLen);
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformToggleRpmbRegion (Ops, WriteDevInfoOemPayload, NewRegion, NewRegionLen);
  }
}

VOID
OemPlatformAppendBootParams (
  IN CONST OEM_BOOT_OPS     *Ops,
  IN OEM_BOOT_PARAM_EMITTER  Emit,
  IN VOID                   *Ctx
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    Lenovo_OemPlatformAppendBootParams (Ops, Emit, Ctx);
    break;
  case SIM_OEM_XIAOMI:
    Xiaomi_OemPlatformAppendBootParams (Ops, Emit, Ctx);
    break;
  case SIM_OEM_NULL:
  default:
    Null_OemPlatformAppendBootParams (Ops, Emit, Ctx);
    break;
  }
}

UINT32
OemPlatformPatchFirstStageInit (
  IN OUT UINT8  *InitBuf,
  IN     UINTN   InitSize
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformPatchFirstStageInit (InitBuf, InitSize);
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformPatchFirstStageInit (InitBuf, InitSize);
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformPatchFirstStageInit (InitBuf, InitSize);
  }
}

UINT32
OemPlatformGetFastbootHotkey (
  VOID
  )
{
  switch (SimGetOemLibrary ()) {
  case SIM_OEM_LENOVO:
    return Lenovo_OemPlatformGetFastbootHotkey ();
  case SIM_OEM_XIAOMI:
    return Xiaomi_OemPlatformGetFastbootHotkey ();
  case SIM_OEM_NULL:
  default:
    return Null_OemPlatformGetFastbootHotkey ();
  }
}
