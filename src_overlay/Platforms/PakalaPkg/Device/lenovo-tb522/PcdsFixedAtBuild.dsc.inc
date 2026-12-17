[PcdsFixedAtBuild.common]
  gArmTokenSpaceGuid.PcdSystemMemorySize|0x300000000        # 12GB Size (SM8750P_12+256_22)

  # BOE NT36536E 3840x2560 Dual-DSI Display
  gAndromedaPkgTokenSpaceGuid.PcdMipiFrameBufferWidth|3840
  gAndromedaPkgTokenSpaceGuid.PcdMipiFrameBufferHeight|2560

  # SMBIOS Info (Lenovo TB522FU / mojito)
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemBrand|"Lenovo"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemRetailSku|"TB522FU"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemRetailModel|"Lenovo Legion Tab (TB522)"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosSystemModel|"TB522FU"
  gAndromedaPkgTokenSpaceGuid.PcdSmbiosBoardModel|"mojito"

  gAndromedaPkgTokenSpaceGuid.PcdABLProduct|"mojito"

  # Lenovo OEM platform capabilities (TB522FU has oemowninfo + RPMB region + BoardIdDxe + UnlockSN + Wi-Fi-only)
  gQcomTokenSpaceGuid.PcdOemLenovoHasOemOwnInfo|TRUE
  gQcomTokenSpaceGuid.PcdOemLenovoHasRpmbRegion|TRUE
  gQcomTokenSpaceGuid.PcdOemLenovoHasBoardIdDxe|TRUE
  gQcomTokenSpaceGuid.PcdOemLenovoHasBlUnlockSn|TRUE
  gQcomTokenSpaceGuid.PcdOemReportWifiOnlyNoImei|TRUE
  gAndromedaPkgTokenSpaceGuid.PcdBootHwWdogGuard|FALSE

[PcdsDynamicDefault.common]
  gEfiMdeModulePkgTokenSpaceGuid.PcdVideoHorizontalResolution|3840
  gEfiMdeModulePkgTokenSpaceGuid.PcdVideoVerticalResolution|2560
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupVideoHorizontalResolution|3840
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupVideoVerticalResolution|2560
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupConOutColumn|480  # 3840 / 8
  gEfiMdeModulePkgTokenSpaceGuid.PcdSetupConOutRow|134     # 2560 / 19
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutColumn|480       # 3840 / 8
  gEfiMdeModulePkgTokenSpaceGuid.PcdConOutRow|134          # 2560 / 19
