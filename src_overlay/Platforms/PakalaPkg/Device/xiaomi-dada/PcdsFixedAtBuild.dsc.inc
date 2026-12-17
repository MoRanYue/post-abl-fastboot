[PcdsFixedAtBuild.common]
  gArmTokenSpaceGuid.PcdSystemMemorySize|0x300000000        # 12GB baseline (RamPartitionDxe probes full RAM)

  # Xiaomi 15 (O3 / dada) 1200x2670 LTPO CMD-Mode OLED
  gAndromedaPkgTokenSpaceGuid.PcdMipiFrameBufferWidth|1200
  gAndromedaPkgTokenSpaceGuid.PcdMipiFrameBufferHeight|2670

  # SMBIOS Info (Xiaomi 15 / dada)
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemBrand|"Xiaomi"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemRetailSku|"24129PN74C"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemRetailModel|"Xiaomi 15"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemModel|"Xiaomi 15"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosBoardModel|"dada"

  gAndromedaPkgTokenSpaceGuid.PcdABLProduct|"dada"
  gAndromedaPkgTokenSpaceGuid.PcdBootHwWdogGuard|TRUE

[PcdsDynamicDefault.common]
  gEfiMdeModulePkgTokenSpaceGuid.PcdVideoHorizontalResolution|1200
  gEfiMdeModulePkgTokenSpaceGuid.PcdVideoVerticalResolution|2670
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupVideoHorizontalResolution|1200
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupVideoVerticalResolution|2670
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupConOutColumn|150  # 1200 / 8
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupConOutRow|140     # 2670 / 19
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutColumn|150       # 1200 / 8
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutRow|140          # 2670 / 19
