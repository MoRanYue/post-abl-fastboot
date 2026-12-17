[PcdsFixedAtBuild.common]
  gArmTokenSpaceGuid.PcdSystemMemorySize|0x400000000        # 16GB Size

  gAndromedaPkgTokenSpaceGuid.PcdMipiFrameBufferWidth|1216
  gAndromedaPkgTokenSpaceGuid.PcdMipiFrameBufferHeight|2688

  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemBrand|"Nubia"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemRetailSku|"RM10"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemRetailModel|"RedMagic 10 Pro"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemModel|"NX789S"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosBoardModel|"RM10"

  gAndromedaPkgTokenSpaceGuid.PcdABLProduct|"Pakala"
  gAndromedaPkgTokenSpaceGuid.PcdBootHwWdogGuard|FALSE

[PcdsDynamicDefault.common]
  gEfiMdeModulePkgTokenSpaceGuid.PcdVideoHorizontalResolution|1216
  gEfiMdeModulePkgTokenSpaceGuid.PcdVideoVerticalResolution|2688
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupVideoHorizontalResolution|1216
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupVideoVerticalResolution|2688
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupConOutColumn|152  # 1216 / 8
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupConOutRow|141     # 2688 / 19
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutColumn|152
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutRow|141
