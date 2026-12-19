[PcdsFixedAtBuild.common]
  # Override Silicon/QC/Sm8450/QcomPkg/QcomPkg.dsc.inc colliding PcdPrePiStackBase (0x80C00000)
  # which overlaps Cape SoC no-map cdsp_secure_heap_region@80c00000..0x85200000.
  gEmbeddedTokenSpaceGuid.PcdPrePiStackBase|0xA760D000
  gEmbeddedTokenSpaceGuid.PcdPrePiStackSize|0x00040000

  gAndromedaPkgTokenSpaceGuid.PcdMipiFrameBufferWidth|1080
  gAndromedaPkgTokenSpaceGuid.PcdMipiFrameBufferHeight|2400

  # Display Caller
  gAndromedaPkgTokenSpaceGuid.PcdDisplayCallerExitDisableDisplay|FALSE
  gAndromedaPkgTokenSpaceGuid.PcdDisplayCallerStallBeforeEnable|1000

  # SM8475 QcomWDogDxe uses SCM/SMC IDs (not Gunyah 0x86000005..08)
  gAndromedaPkgTokenSpaceGuid.PcdBootHwWdogGuard|FALSE

  # Keep silent boot in production (disable PrePi/DXE verbose screen trace)
  gAndromedaPkgTokenSpaceGuid.PcdPablEarlyVerboseScreenLog|FALSE

  # Xiaomi 12S (mayfly) requires vbmeta_a; NO_AVB is unsupported and AVB2 Passthrough is locked ON
  gQcomTokenSpaceGuid.PcdPablNoAvbSupported|FALSE

  # Xiaomi 12S (mayfly) super has no system_dlkm partition
  gQcomTokenSpaceGuid.PcdPablSuperRequiredPartitions|"odm,product,system,system_ext,vendor,vendor_dlkm"

  # Smbios Info
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemBrand|"Xiaomi"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemModel|"Xiaomi 12S"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemRetailModel|"Xiaomi 12S"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemRetailSku|"2206123SC"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosBoardModel|"mayfly"

  gAndromedaPkgTokenSpaceGuid.PcdSmbiosProcessorModel|"Snapdragon (TM) 8+ Gen 1"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosProcessorRetailModel|"SM8475"

  gAndromedaPkgTokenSpaceGuid.PcdABLProduct|"mayfly"

[PcdsDynamicDefault.common]
  gEfiMdeModulePkgTokenSpaceGuid.PcdVideoHorizontalResolution|1080
  gEfiMdeModulePkgTokenSpaceGuid.PcdVideoVerticalResolution|2400
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupVideoHorizontalResolution|1080
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupVideoVerticalResolution|2400
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupConOutColumn|135  # = 1080 / EFI_GLYPH_WIDTH(8)
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupConOutRow|126     # = 2400 / EFI_GLYPH_HEIGHT(19)
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutColumn|135       # = 1080 / EFI_GLYPH_WIDTH(8)
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutRow|126          # = 2400 / EFI_GLYPH_HEIGHT(19)
