#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/OemPlatformLib.h>
#include <Library/PablI18n.h>
#include <Library/PcdLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/EFIChipInfo.h>
#include <Protocol/SimpleTextIn.h>

#define LENOVO_OEMOWNINFO_PARTITION_LABEL          L"oemowninfo"
#define LENOVO_OEMOWNINFO_GSN_OFFSET               0x0000
#define LENOVO_OEMOWNINFO_GSN_LEN                  0x0020
#define LENOVO_OEMOWNINFO_PSN_OFFSET               0x0021
#define LENOVO_OEMOWNINFO_PSN_LEN                  0x0020
#define LENOVO_OEMOWNINFO_SKUID_OFFSET             0x0042
#define LENOVO_OEMOWNINFO_SKUID_LEN                0x0020
#define LENOVO_OEMOWNINFO_FINGERPRINT_OFFSET       0x0063
#define LENOVO_OEMOWNINFO_FINGERPRINT_LEN          0x0080
#define LENOVO_OEMOWNINFO_COUNTRYCODE_OFFSET       0x00E4
#define LENOVO_OEMOWNINFO_COUNTRYCODE_LEN          0x0020
#define LENOVO_OEMOWNINFO_BTMAC_OFFSET             0x0105
#define LENOVO_OEMOWNINFO_BTMAC_LEN                0x0020
#define LENOVO_OEMOWNINFO_WIFIMAC_OFFSET           0x0126
#define LENOVO_OEMOWNINFO_WIFIMAC_LEN              0x0020
#define LENOVO_OEMOWNINFO_USBDEBUGFLAG_OFFSET      0x0147
#define LENOVO_OEMOWNINFO_USBDEBUGFLAG_LEN         0x0020
#define LENOVO_OEMOWNINFO_VIBCALIL_OFFSET          0x0168
#define LENOVO_OEMOWNINFO_VIBCALIL_LEN             0x0010
#define LENOVO_OEMOWNINFO_VIBCALIR_OFFSET          0x0179
#define LENOVO_OEMOWNINFO_VIBCALIR_LEN             0x0010
#define LENOVO_OEMOWNINFO_BUILD_DISPLAY_ID_OFFSET  0x018A
#define LENOVO_OEMOWNINFO_BUILD_DISPLAY_ID_LEN     0x0080
#define LENOVO_OEMOWNINFO_MODELNAME_OFFSET         0x020B
#define LENOVO_OEMOWNINFO_MODELNAME_LEN            0x0020
#define LENOVO_OEMOWNINFO_CHANNELID_OFFSET         0x022E
#define LENOVO_OEMOWNINFO_CHANNELID_LEN            0x0001
#define LENOVO_OEMOWNINFO_MAC_RAW_LEN              6
#define LENOVO_OEMOWNINFO_MAC_STR_LEN              18
#define LENOVO_BL_UNLOCK_SN_HALF_LEN               32

#define LENOVO_REGION_MAGIC1    "deadbeef"
#define LENOVO_REGION_MAGIC2    "beefdead"
#define LENOVO_REGION_MAGIC_LEN 8
#define LENOVO_REGION_STR_LEN   16
#define LENOVO_REGION_RSVD_LEN  40
#define LENOVO_REGION_MAX_VER   2
#define LENOVO_REGION_VERSION   1

#define LENOVO_VAR_BUF_SIZE     64
#define LENOVO_LINE_BUF_SIZE    256

#pragma pack(1)
typedef struct {
  CHAR8  Magic1[LENOVO_REGION_MAGIC_LEN];
  UINT32 Version;
  CHAR8  Region[LENOVO_REGION_STR_LEN];
  CHAR8  Magic2[LENOVO_REGION_MAGIC_LEN];
  UINT8  Reserved[LENOVO_REGION_RSVD_LEN];
} LENOVO_OEM_REGION_INFO;
#pragma pack()

STATIC_ASSERT (sizeof (LENOVO_OEM_REGION_INFO) == 76, "LENOVO_OEM_REGION_INFO size mismatch");

typedef struct {
  CONST CHAR8 *Name;
  UINT32 Offset;
  UINT32 Length;
} LENOVO_OEMOWNINFO_ITEM;

STATIC CONST LENOVO_OEMOWNINFO_ITEM mLenovoOemOwnInfoTable[] = {
    {"sn",           LENOVO_OEMOWNINFO_GSN_OFFSET,              LENOVO_OEMOWNINFO_GSN_LEN},
    {"psn",          LENOVO_OEMOWNINFO_PSN_OFFSET,              LENOVO_OEMOWNINFO_PSN_LEN},
    {"skuid",        LENOVO_OEMOWNINFO_SKUID_OFFSET,            LENOVO_OEMOWNINFO_SKUID_LEN},
    {"fingerprint",  LENOVO_OEMOWNINFO_FINGERPRINT_OFFSET,      LENOVO_OEMOWNINFO_FINGERPRINT_LEN},
    {"countrycode",  LENOVO_OEMOWNINFO_COUNTRYCODE_OFFSET,      LENOVO_OEMOWNINFO_COUNTRYCODE_LEN},
    {"btmac",        LENOVO_OEMOWNINFO_BTMAC_OFFSET,            LENOVO_OEMOWNINFO_BTMAC_LEN},
    {"wifimac",      LENOVO_OEMOWNINFO_WIFIMAC_OFFSET,          LENOVO_OEMOWNINFO_WIFIMAC_LEN},
    {"usbdebugflag", LENOVO_OEMOWNINFO_USBDEBUGFLAG_OFFSET,     LENOVO_OEMOWNINFO_USBDEBUGFLAG_LEN},
    {"vibcalil",     LENOVO_OEMOWNINFO_VIBCALIL_OFFSET,         LENOVO_OEMOWNINFO_VIBCALIL_LEN},
    {"vibcalir",     LENOVO_OEMOWNINFO_VIBCALIR_OFFSET,         LENOVO_OEMOWNINFO_VIBCALIR_LEN},
    {"displayid",    LENOVO_OEMOWNINFO_BUILD_DISPLAY_ID_OFFSET, LENOVO_OEMOWNINFO_BUILD_DISPLAY_ID_LEN},
    {"model",        LENOVO_OEMOWNINFO_MODELNAME_OFFSET,        LENOVO_OEMOWNINFO_MODELNAME_LEN},
    {"channelid",    LENOVO_OEMOWNINFO_CHANNELID_OFFSET,        LENOVO_OEMOWNINFO_CHANNELID_LEN},
};

STATIC CONST OEM_FASTBOOT_OPS *mFbOps = NULL;

/* Shallow-copied getvar backing storage */
STATIC CHAR8 mStrGsn[LENOVO_VAR_BUF_SIZE];
STATIC CHAR8 mStrPsn[LENOVO_VAR_BUF_SIZE];
STATIC CHAR8 mStrBlUnlockSn1[LENOVO_BL_UNLOCK_SN_HALF_LEN + 1];
STATIC CHAR8 mStrBlUnlockSn2[LENOVO_BL_UNLOCK_SN_HALF_LEN + 1];
STATIC CHAR8 mStrBuildDisplayId[LENOVO_OEMOWNINFO_BUILD_DISPLAY_ID_LEN + 1];
STATIC CHAR8 mStrHwBoardId[LENOVO_VAR_BUF_SIZE];
STATIC CHAR8 mStrModelName[LENOVO_OEMOWNINFO_MODELNAME_LEN + 1];
STATIC CHAR8 mStrRpmbRegion[LENOVO_VAR_BUF_SIZE];
STATIC CHAR8 mStrOemOwnInfoRegion[LENOVO_OEMOWNINFO_COUNTRYCODE_LEN + 1];

STATIC EFI_STATUS
ReadLenovoOemOwnInfoRaw (
  IN  CONST OEM_BOOT_OPS *Ops,
  IN  UINT32              Offset,
  IN  UINT32              FieldLen,
  OUT VOID               *OutBuf
  )
{
  if ((Ops == NULL) || (Ops->ReadPartitionRaw == NULL)) {
    return EFI_UNSUPPORTED;
  }
  return Ops->ReadPartitionRaw (LENOVO_OEMOWNINFO_PARTITION_LABEL,
                                Offset,
                                FieldLen,
                                OutBuf);
}

STATIC EFI_STATUS
ReadLenovoOemOwnInfoField (
  IN  CONST OEM_BOOT_OPS *Ops,
  IN  UINT32              Offset,
  IN  UINT32              FieldLen,
  OUT CHAR8              *OutBuf,
  IN  UINT32              OutBufLen
  )
{
  EFI_STATUS Status;
  UINT8 *RawBuf = NULL;
  UINT32 CopyLen;
  UINT32 OutLen = 0;
  UINT32 i;

  if ((OutBuf == NULL) || (OutBufLen == 0) || (FieldLen == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  OutBuf[0] = '\0';
  if (OutBufLen < 2) {
    return EFI_BUFFER_TOO_SMALL;
  }

  RawBuf = AllocateZeroPool (FieldLen);
  if (RawBuf == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = ReadLenovoOemOwnInfoRaw (Ops, Offset, FieldLen, RawBuf);
  if (EFI_ERROR (Status)) {
    FreePool (RawBuf);
    return Status;
  }

  {
    BOOLEAN AllZero = TRUE;
    BOOLEAN AllFf = TRUE;
    BOOLEAN AllBlank = TRUE;

    for (i = 0; i < FieldLen; i++) {
      UINT8 Byte = RawBuf[i];
      if (Byte != 0x00) {
        AllZero = FALSE;
      }
      if (Byte != 0xFF) {
        AllFf = FALSE;
      }
      if ((Byte != 0x00) && (Byte != 0xFF) &&
          (Byte != ' ') && (Byte != '\r') && (Byte != '\n')) {
        AllBlank = FALSE;
      }
    }

    if (AllZero || AllFf) {
      FreePool (RawBuf);
      return EFI_NOT_FOUND;
    }

    CopyLen = MIN (FieldLen, OutBufLen - 1);
    for (i = 0; i < CopyLen; i++) {
      UINT8 Byte = RawBuf[i];
      if ((Byte == '\0') || (Byte == 0xFF)) {
        break;
      }
      OutBuf[OutLen++] = (CHAR8)Byte;
    }
    OutBuf[OutLen] = '\0';

    while ((OutLen > 0) &&
           ((OutBuf[OutLen - 1] == ' ') ||
            (OutBuf[OutLen - 1] == '\r') ||
            (OutBuf[OutLen - 1] == '\n'))) {
      OutBuf[--OutLen] = '\0';
    }

    if (OutLen == 0) {
      FreePool (RawBuf);
      return AllBlank ? EFI_NOT_FOUND : EFI_COMPROMISED_DATA;
    }
  }

  for (i = 0; i < OutLen; i++) {
    UINT8 Byte = (UINT8)OutBuf[i];
    if ((Byte < 0x20) || (Byte > 0x7E)) {
      OutBuf[0] = '\0';
      FreePool (RawBuf);
      return EFI_COMPROMISED_DATA;
    }
  }

  FreePool (RawBuf);
  return EFI_SUCCESS;
}

STATIC EFI_STATUS
ReadLenovoGsn (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *StrGsn,
  IN  UINT32              Len
  )
{
  return ReadLenovoOemOwnInfoField (Ops,
                                    LENOVO_OEMOWNINFO_GSN_OFFSET,
                                    LENOVO_OEMOWNINFO_GSN_LEN,
                                    StrGsn,
                                    Len);
}

STATIC EFI_STATUS
ReadLenovoPsn (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *StrPsn,
  IN  UINT32              Len
  )
{
  return ReadLenovoOemOwnInfoField (Ops,
                                    LENOVO_OEMOWNINFO_PSN_OFFSET,
                                    LENOVO_OEMOWNINFO_PSN_LEN,
                                    StrPsn,
                                    Len);
}

STATIC EFI_STATUS
ReadLenovoBuildDisplayId (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *StrBuildDisplayId,
  IN  UINT32              Len
  )
{
  return ReadLenovoOemOwnInfoField (Ops,
                                    LENOVO_OEMOWNINFO_BUILD_DISPLAY_ID_OFFSET,
                                    LENOVO_OEMOWNINFO_BUILD_DISPLAY_ID_LEN,
                                    StrBuildDisplayId,
                                    Len);
}

STATIC EFI_STATUS
ReadLenovoModelName (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *StrModelName,
  IN  UINT32              Len
  )
{
  return ReadLenovoOemOwnInfoField (Ops,
                                    LENOVO_OEMOWNINFO_MODELNAME_OFFSET,
                                    LENOVO_OEMOWNINFO_MODELNAME_LEN,
                                    StrModelName,
                                    Len);
}

STATIC EFI_STATUS
ReadLenovoCountryCode (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *StrCountryCode,
  IN  UINT32              Len
  )
{
  return ReadLenovoOemOwnInfoField (Ops,
                                    LENOVO_OEMOWNINFO_COUNTRYCODE_OFFSET,
                                    LENOVO_OEMOWNINFO_COUNTRYCODE_LEN,
                                    StrCountryCode,
                                    Len);
}

STATIC EFI_STATUS
ReadLenovoWifiMac (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *StrWifiMac,
  IN  UINT32              Len
  )
{
  EFI_STATUS Status;
  UINT8 Raw[LENOVO_OEMOWNINFO_MAC_RAW_LEN];

  if ((StrWifiMac == NULL) || (Len == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  StrWifiMac[0] = '\0';
  if (Len < LENOVO_OEMOWNINFO_MAC_STR_LEN) {
    return EFI_BUFFER_TOO_SMALL;
  }

  Status = ReadLenovoOemOwnInfoRaw (Ops,
                                    LENOVO_OEMOWNINFO_WIFIMAC_OFFSET,
                                    sizeof (Raw),
                                    Raw);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AsciiSPrint (StrWifiMac, Len, "%02x:%02x:%02x:%02x:%02x:%02x",
               Raw[0], Raw[1], Raw[2], Raw[3], Raw[4], Raw[5]);
  return EFI_SUCCESS;
}

STATIC EFI_STATUS
ReadLenovoBtMac (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *StrBtMac,
  IN  UINT32              Len
  )
{
  EFI_STATUS Status;
  UINT8 Raw[LENOVO_OEMOWNINFO_MAC_RAW_LEN];

  if ((StrBtMac == NULL) || (Len == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  StrBtMac[0] = '\0';
  if (Len < LENOVO_OEMOWNINFO_MAC_STR_LEN) {
    return EFI_BUFFER_TOO_SMALL;
  }

  Status = ReadLenovoOemOwnInfoRaw (Ops,
                                    LENOVO_OEMOWNINFO_BTMAC_OFFSET,
                                    sizeof (Raw),
                                    Raw);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AsciiSPrint (StrBtMac, Len, "%02x:%02x:%02x:%02x:%02x:%02x",
               Raw[5], Raw[4], Raw[3], Raw[2], Raw[1], Raw[0]);
  return EFI_SUCCESS;
}

STATIC EFI_GUID mQcomBoardIdProtocolGuid = {
    0xb1289d2a, 0x80f5, 0x4034, {0x88, 0xf0, 0x57, 0x6d, 0x1f, 0x7d, 0xd2, 0xb2}
};

typedef EFI_STATUS (EFIAPI *EFI_QCOM_BOARDID_GET_STRING) (OUT CHAR8 *Buf);

typedef struct {
  UINT64 Revision;
  EFI_QCOM_BOARDID_GET_STRING GetProjectStage;
  EFI_QCOM_BOARDID_GET_STRING GetProjectHwID;
  EFI_QCOM_BOARDID_GET_STRING GetProjectConfig;
} EFI_QCOM_BOARDID_PROTOCOL;

STATIC EFI_STATUS
ReadLenovoHwBoardId (
  OUT CHAR8  *StrHwBoardId,
  IN  UINT32  Len
  )
{
  EFI_STATUS Status;
  EFI_QCOM_BOARDID_PROTOCOL *BoardIdProtocol = NULL;
  CHAR8 TmpBuf[64];
  UINT32 OutLen;
  UINT32 i;

  if ((StrHwBoardId == NULL) || (Len == 0)) {
    return EFI_INVALID_PARAMETER;
  }
  StrHwBoardId[0] = '\0';
  if (Len < 2) {
    return EFI_BUFFER_TOO_SMALL;
  }

  Status = gBS->LocateProtocol (&mQcomBoardIdProtocolGuid, NULL,
                                (VOID **)&BoardIdProtocol);
  if (EFI_ERROR (Status) || (BoardIdProtocol == NULL) ||
      (BoardIdProtocol->GetProjectHwID == NULL)) {
    return EFI_NOT_FOUND;
  }

  ZeroMem (TmpBuf, sizeof (TmpBuf));
  Status = BoardIdProtocol->GetProjectHwID (TmpBuf);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  TmpBuf[sizeof (TmpBuf) - 1] = '\0';
  OutLen = (UINT32)AsciiStrLen (TmpBuf);
  while ((OutLen > 0) &&
         ((TmpBuf[OutLen - 1] == ' ') ||
          (TmpBuf[OutLen - 1] == '\r') ||
          (TmpBuf[OutLen - 1] == '\n'))) {
    TmpBuf[--OutLen] = '\0';
  }

  if (OutLen == 0) {
    return EFI_NOT_FOUND;
  }

  for (i = 0; i < OutLen; i++) {
    UINT8 Byte = (UINT8)TmpBuf[i];
    if ((Byte < 0x20) || (Byte > 0x7E)) {
      return EFI_NOT_FOUND;
    }
  }

  AsciiStrnCpyS (StrHwBoardId, Len, TmpBuf, Len - 1);
  return EFI_SUCCESS;
}

#define SHA256_ROTR(x, n) (((x) >> (n)) | ((x) << (32U - (n))))

STATIC VOID
Sha256Transform (
  IN OUT UINT32       State[8],
  IN     CONST UINT8  Block[64]
  )
{
  STATIC CONST UINT32 K[64] = {
      0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U,
      0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
      0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
      0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
      0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
      0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
      0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
      0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
      0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
      0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
      0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U,
      0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
      0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U,
      0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
      0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
      0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
  };
  UINT32 W[64];
  UINT32 a, b, c, d, e, f, g, h;
  UINT32 i;

  for (i = 0; i < 16; i++) {
    W[i] = ((UINT32)Block[i * 4] << 24) |
           ((UINT32)Block[i * 4 + 1] << 16) |
           ((UINT32)Block[i * 4 + 2] << 8) |
           ((UINT32)Block[i * 4 + 3]);
  }
  for (i = 16; i < 64; i++) {
    UINT32 s0 = SHA256_ROTR (W[i - 15], 7) ^ SHA256_ROTR (W[i - 15], 18) ^ (W[i - 15] >> 3);
    UINT32 s1 = SHA256_ROTR (W[i - 2], 17) ^ SHA256_ROTR (W[i - 2], 19) ^ (W[i - 2] >> 10);
    W[i] = W[i - 16] + s0 + W[i - 7] + s1;
  }

  a = State[0];
  b = State[1];
  c = State[2];
  d = State[3];
  e = State[4];
  f = State[5];
  g = State[6];
  h = State[7];

  for (i = 0; i < 64; i++) {
    UINT32 S1 = SHA256_ROTR (e, 6) ^ SHA256_ROTR (e, 11) ^ SHA256_ROTR (e, 25);
    UINT32 ch = (e & f) ^ ((~e) & g);
    UINT32 temp1 = h + S1 + ch + K[i] + W[i];
    UINT32 S0 = SHA256_ROTR (a, 2) ^ SHA256_ROTR (a, 13) ^ SHA256_ROTR (a, 22);
    UINT32 maj = (a & b) ^ (a & c) ^ (b & c);
    UINT32 temp2 = S0 + maj;

    h = g;
    g = f;
    f = e;
    e = d + temp1;
    d = c;
    c = b;
    b = a;
    a = temp1 + temp2;
  }

  State[0] += a;
  State[1] += b;
  State[2] += c;
  State[3] += d;
  State[4] += e;
  State[5] += f;
  State[6] += g;
  State[7] += h;
}

STATIC VOID
Sha256Compute (
  IN  CONST UINT8 *Data,
  IN  UINTN        Len,
  OUT UINT8        Digest[32]
  )
{
  UINT32 State[8] = {
      0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
      0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
  };
  UINT8 Block[64];
  UINTN Offset = 0;
  UINTN Rem;
  UINT64 BitLen = (UINT64)Len * 8ULL;
  UINT32 i;

  while (Len - Offset >= 64) {
    Sha256Transform (State, Data + Offset);
    Offset += 64;
  }

  Rem = Len - Offset;
  ZeroMem (Block, sizeof (Block));
  if (Rem > 0) {
    CopyMem (Block, Data + Offset, Rem);
  }
  Block[Rem] = 0x80;

  if (Rem >= 56) {
    Sha256Transform (State, Block);
    ZeroMem (Block, sizeof (Block));
  }

  for (i = 0; i < 8; i++) {
    Block[56 + i] = (UINT8)((BitLen >> ((7 - i) * 8)) & 0xFF);
  }
  Sha256Transform (State, Block);

  for (i = 0; i < 8; i++) {
    Digest[i * 4]     = (UINT8)((State[i] >> 24) & 0xFF);
    Digest[i * 4 + 1] = (UINT8)((State[i] >> 16) & 0xFF);
    Digest[i * 4 + 2] = (UINT8)((State[i] >> 8) & 0xFF);
    Digest[i * 4 + 3] = (UINT8)(State[i] & 0xFF);
  }
}

STATIC EFI_STATUS
ReadLenovoUnlockSn (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *StrUnlockSn1,
  IN  UINT32              Sn1Len,
  OUT CHAR8              *StrUnlockSn2,
  IN  UINT32              Sn2Len
  )
{
  STATIC CONST CHAR8 HexUpper[] = "0123456789ABCDEF";
  EFI_STATUS Status;
  EFI_CHIPINFO_PROTOCOL *pChipInfoProtocol = NULL;
  EFIChipInfoSerialNumType ChipSerial = 0;
  CHAR8 BoardSn[256];
  UINT32 PrefixLen;
  UINT32 CardSerialLen = 0;
  UINT32 TotalLen;
  UINT8 Digest[32];
  UINT32 i;

  if ((Ops == NULL) || (Ops->GetRootCardSerial == NULL)) {
    return EFI_UNSUPPORTED;
  }

  if ((StrUnlockSn1 == NULL) || (StrUnlockSn2 == NULL) ||
      (Sn1Len == 0) || (Sn2Len == 0)) {
    return EFI_INVALID_PARAMETER;
  }
  StrUnlockSn1[0] = '\0';
  StrUnlockSn2[0] = '\0';
  if ((Sn1Len <= LENOVO_BL_UNLOCK_SN_HALF_LEN) ||
      (Sn2Len <= LENOVO_BL_UNLOCK_SN_HALF_LEN)) {
    return EFI_BUFFER_TOO_SMALL;
  }

  Status = gBS->LocateProtocol (&gEfiChipInfoProtocolGuid, NULL,
                                (VOID **)&pChipInfoProtocol);
  if (EFI_ERROR (Status) || (pChipInfoProtocol == NULL) ||
      (pChipInfoProtocol->GetSerialNumber == NULL)) {
    return EFI_ERROR (Status) ? Status : EFI_NOT_FOUND;
  }

  Status = pChipInfoProtocol->GetSerialNumber (pChipInfoProtocol, &ChipSerial);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  ZeroMem (BoardSn, sizeof (BoardSn));
  AsciiSPrint (BoardSn, sizeof (BoardSn), "%x-", ChipSerial);
  PrefixLen = (UINT32)AsciiStrLen (BoardSn);

  Status = Ops->GetRootCardSerial ((UINT8 *)(BoardSn + PrefixLen),
                                   (UINT32)(sizeof (BoardSn) - 1U) - PrefixLen,
                                   &CardSerialLen);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  TotalLen = PrefixLen + CardSerialLen;
  Sha256Compute ((CONST UINT8 *)BoardSn, TotalLen, Digest);

  for (i = 0; i < 16; i++) {
    StrUnlockSn1[i * 2]     = HexUpper[(Digest[i] >> 4) & 0x0F];
    StrUnlockSn1[i * 2 + 1] = HexUpper[Digest[i] & 0x0F];
    StrUnlockSn2[i * 2]     = HexUpper[(Digest[i + 16] >> 4) & 0x0F];
    StrUnlockSn2[i * 2 + 1] = HexUpper[Digest[i + 16] & 0x0F];
  }
  StrUnlockSn1[LENOVO_BL_UNLOCK_SN_HALF_LEN] = '\0';
  StrUnlockSn2[LENOVO_BL_UNLOCK_SN_HALF_LEN] = '\0';

  return EFI_SUCCESS;
}

STATIC EFI_STATUS
ReadLenovoRpmbRegion (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *RegionBuf,
  IN  UINT32              RegionBufLen,
  OUT UINT32             *OutVersion OPTIONAL
  )
{
  EFI_STATUS Status;
  LENOVO_OEM_REGION_INFO Info;
  BOOLEAN Magic1Ok;
  BOOLEAN Magic2Ok;
  UINT32 MaxCopy;
  UINT32 OutLen = 0;
  UINT32 i;

  if (OutVersion != NULL) {
    *OutVersion = 0;
  }

  if ((RegionBuf == NULL) || (RegionBufLen < LENOVO_REGION_STR_LEN)) {
    if ((RegionBuf != NULL) && (RegionBufLen > 0)) {
      RegionBuf[0] = '\0';
    }
    return EFI_INVALID_PARAMETER;
  }

  RegionBuf[0] = '\0';

  if ((Ops == NULL) || (Ops->ReadDevInfoOemPayload == NULL)) {
    AsciiStrCpyS (RegionBuf, RegionBufLen, "unavailable");
    return EFI_NOT_READY;
  }

  ZeroMem (&Info, sizeof (Info));
  Status = Ops->ReadDevInfoOemPayload (&Info, sizeof (Info));
  if (EFI_ERROR (Status)) {
    AsciiStrCpyS (RegionBuf, RegionBufLen, "unavailable");
    return Status;
  }

  Magic1Ok = (CompareMem (Info.Magic1,
                          LENOVO_REGION_MAGIC1,
                          LENOVO_REGION_MAGIC_LEN) == 0);
  Magic2Ok = (CompareMem (Info.Magic2,
                          LENOVO_REGION_MAGIC2,
                          LENOVO_REGION_MAGIC_LEN) == 0);

  if (!Magic1Ok && !Magic2Ok) {
    CONST UINT8 *Raw = (CONST UINT8 *)&Info;
    BOOLEAN AllZero = TRUE;
    BOOLEAN AllFf = TRUE;

    for (i = 0; i < sizeof (Info); i++) {
      if (Raw[i] != 0x00) {
        AllZero = FALSE;
      }
      if (Raw[i] != 0xFF) {
        AllFf = FALSE;
      }
    }

    if (AllZero || AllFf) {
      AsciiStrCpyS (RegionBuf, RegionBufLen, "unset");
      return EFI_NOT_FOUND;
    }

    AsciiStrCpyS (RegionBuf, RegionBufLen, "corrupt");
    return EFI_COMPROMISED_DATA;
  }

  if (!Magic1Ok || !Magic2Ok ||
      (Info.Version >= LENOVO_REGION_MAX_VER)) {
    AsciiStrCpyS (RegionBuf, RegionBufLen, "corrupt");
    return EFI_COMPROMISED_DATA;
  }

  if (OutVersion != NULL) {
    *OutVersion = Info.Version;
  }

  MaxCopy = MIN (LENOVO_REGION_STR_LEN, RegionBufLen - 1);
  for (i = 0; i < MaxCopy; i++) {
    CHAR8 Ch = Info.Region[i];
    if (Ch == '\0') {
      break;
    }
    if ((Ch < ' ') || (Ch >= 0x7F)) {
      AsciiStrCpyS (RegionBuf, RegionBufLen, "corrupt");
      return EFI_COMPROMISED_DATA;
    }
    RegionBuf[OutLen++] = Ch;
  }

  while ((OutLen > 0) &&
         ((RegionBuf[OutLen - 1] == ' ') || (RegionBuf[OutLen - 1] == '\t'))) {
    OutLen--;
  }
  RegionBuf[OutLen] = '\0';

  if (OutLen != 3) {
    AsciiStrCpyS (RegionBuf, RegionBufLen, "corrupt");
    return EFI_COMPROMISED_DATA;
  }

  return EFI_SUCCESS;
}

STATIC EFI_STATUS
WriteLenovoRpmbRegionPayload (
  IN OEM_WRITE_DEVINFO_OEM_PAYLOAD_FN WriteDevInfoOemPayload,
  IN CONST CHAR8                     *Region
  )
{
  LENOVO_OEM_REGION_INFO Info;
  UINTN RegionLen;

  if (WriteDevInfoOemPayload == NULL) {
    return EFI_UNSUPPORTED;
  }

  if (Region == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  RegionLen = AsciiStrLen (Region);
  if ((RegionLen == 0) || (RegionLen > LENOVO_REGION_STR_LEN)) {
    return EFI_INVALID_PARAMETER;
  }

  ZeroMem (&Info, sizeof (Info));
  CopyMem (Info.Magic1, LENOVO_REGION_MAGIC1, LENOVO_REGION_MAGIC_LEN);
  Info.Version = LENOVO_REGION_VERSION;
  AsciiStrnCpyS (Info.Region, sizeof (Info.Region), Region, RegionLen);
  CopyMem (Info.Magic2, LENOVO_REGION_MAGIC2, LENOVO_REGION_MAGIC_LEN);

  return WriteDevInfoOemPayload (&Info, sizeof (Info));
}

STATIC EFI_STATUS
WriteLenovoRpmbRegion (
  IN CONST OEM_FASTBOOT_OPS *Ops,
  IN CONST CHAR8            *Region
  )
{
  if (Ops == NULL) {
    return EFI_UNSUPPORTED;
  }
  return WriteLenovoRpmbRegionPayload (Ops->WriteDevInfoOemPayload, Region);
}

STATIC CONST CHAR8 *
TrimOemArg (
  IN  CONST CHAR8 *Arg,
  OUT CHAR8       *Buf,
  IN  UINTN        BufSize
  )
{
  UINTN Len;

  if ((Buf == NULL) || (BufSize == 0)) {
    return "";
  }

  Buf[0] = '\0';
  if (Arg == NULL) {
    return Buf;
  }

  while (*Arg == ' ') {
    Arg++;
  }

  Len = AsciiStrLen (Arg);
  while ((Len > 0) &&
         ((Arg[Len - 1] == ' ') || (Arg[Len - 1] == '\r') ||
          (Arg[Len - 1] == '\n') || (Arg[Len - 1] == '\t'))) {
    Len--;
  }

  if (Len >= BufSize) {
    Len = BufSize - 1;
  }

  AsciiStrnCpyS (Buf, BufSize, Arg, Len);
  return Buf;
}

STATIC VOID
CmdOemToggleRegion (
  CONST CHAR8 *Arg,
  VOID        *Data,
  UINT32       Size
  )
{
  CHAR8 ArgBuf[32];
  CHAR8 Region[LENOVO_REGION_STR_LEN + 1];
  CHAR8 Resp[LENOVO_VAR_BUF_SIZE];
  CONST CHAR8 *Ptr;
  UINTN i;
  EFI_STATUS Status;

  (VOID)Data;
  (VOID)Size;

  if (mFbOps == NULL) {
    return;
  }

  if ((mFbOps->IsRpmbOperationAllowed == NULL) ||
      !mFbOps->IsRpmbOperationAllowed ()) {
    mFbOps->Fail ("RPMB operations disabled, enable allow-rpmb-operations first");
    return;
  }

  Ptr = TrimOemArg (Arg, ArgBuf, sizeof (ArgBuf));
  if (AsciiStrLen (Ptr) != 3) {
    mFbOps->Fail ("Usage: fastboot oem toggle-region <PRC|ROW>");
    return;
  }

  for (i = 0; i < 3; i++) {
    CHAR8 Ch = Ptr[i];
    if ((Ch >= 'a') && (Ch <= 'z')) {
      Ch = (CHAR8)(Ch - 'a' + 'A');
    }
    Region[i] = Ch;
  }
  Region[3] = '\0';

  if (AsciiStrCmp (Region, "PRC") && AsciiStrCmp (Region, "ROW")) {
    mFbOps->Fail ("Usage: fastboot oem toggle-region <PRC|ROW>");
    return;
  }

  Status = WriteLenovoRpmbRegion (mFbOps, Region);
  if (Status == EFI_NOT_READY) {
    mFbOps->Fail ("RPMB DeviceInfo unavailable");
    return;
  }
  if (EFI_ERROR (Status)) {
    mFbOps->Fail ("Failed to write RPMB region lock");
    return;
  }

  if (mFbOps->RefreshRpmbUi != NULL) {
    mFbOps->RefreshRpmbUi ();
  }
  AsciiSPrint (Resp, sizeof (Resp), "RPMB region set to %a", Region);
  mFbOps->Okay (Resp);
}

STATIC VOID
CmdOemOwnInfoGet (
  CONST CHAR8 *Arg,
  VOID        *Data,
  UINT32       Size
  )
{
  CONST CHAR8 *Ptr;
  CHAR8 FieldName[64];
  UINTN Len;
  UINTN i;
  CONST LENOVO_OEMOWNINFO_ITEM *Item = NULL;
  CHAR8 ReadBuf[LENOVO_OEMOWNINFO_BUILD_DISPLAY_ID_LEN + 1];
  EFI_STATUS Status;

  (VOID)Data;
  (VOID)Size;

  if (mFbOps == NULL) {
    return;
  }

  if ((Arg != NULL) && (Arg[0] != '\0') && (Arg[0] != ' ')) {
    mFbOps->Fail ("Unknown command");
    return;
  }

  if ((Arg == NULL) || (Arg[0] == '\0')) {
    mFbOps->Fail ("No arg input,please check");
    return;
  }

  Ptr = Arg + 1;
  while (*Ptr == ' ') {
    Ptr++;
  }

  Len = AsciiStrLen (Ptr);
  while ((Len > 0) &&
         ((Ptr[Len - 1] == ' ') ||
          (Ptr[Len - 1] == '\r') ||
          (Ptr[Len - 1] == '\n'))) {
    Len--;
  }

  if (Len == 0) {
    mFbOps->Fail ("No arg input,please check");
    return;
  }

  if (Len >= sizeof (FieldName)) {
    mFbOps->SendInfoLine ("\tnull");
    mFbOps->Okay ("");
    return;
  }

  CopyMem (FieldName, Ptr, Len);
  FieldName[Len] = '\0';

  for (i = 0; i < ARRAY_SIZE (mLenovoOemOwnInfoTable); i++) {
    if (AsciiStrCmp (mLenovoOemOwnInfoTable[i].Name, FieldName) == 0) {
      Item = &mLenovoOemOwnInfoTable[i];
      break;
    }
  }

  if (Item == NULL) {
    mFbOps->SendInfoLine ("\tnull");
    mFbOps->Okay ("");
    return;
  }

  if (Item->Length >= sizeof (ReadBuf)) {
    mFbOps->Fail ("Error reading oemowninfo partition");
    return;
  }

  ZeroMem (ReadBuf, sizeof (ReadBuf));
  Status = ReadLenovoOemOwnInfoRaw (&mFbOps->BootOps,
                                    Item->Offset,
                                    Item->Length,
                                    ReadBuf);
  if (EFI_ERROR (Status)) {
    mFbOps->Fail ("Error reading oemowninfo partition");
    return;
  }

  ReadBuf[Item->Length] = '\0';
  mFbOps->SendInfoLine (ReadBuf);
  mFbOps->Okay ("");
}

EFI_STATUS
OemPlatformGetSerialNum (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *SerialBuf,
  IN  UINT32              BufLen
  )
{
  EFI_STATUS Status;

  if ((SerialBuf != NULL) && (BufLen > 0)) {
    SerialBuf[0] = '\0';
  }

  if (!FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    return EFI_UNSUPPORTED;
  }

  Status = ReadLenovoGsn (Ops, SerialBuf, BufLen);
  if (!EFI_ERROR (Status) && (SerialBuf != NULL) && (SerialBuf[0] != '\0')) {
    return EFI_SUCCESS;
  }

  return EFI_UNSUPPORTED;
}

BOOLEAN
OemPlatformIsProtectedPartition (
  IN CONST CHAR16 *PartitionName
  )
{
  if (!FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo) || (PartitionName == NULL)) {
    return FALSE;
  }

  return (StrnCmp (PartitionName,
                   LENOVO_OEMOWNINFO_PARTITION_LABEL,
                   StrLen (LENOVO_OEMOWNINFO_PARTITION_LABEL)) == 0);
}

VOID
OemPlatformPublishFastbootVars (
  IN CONST OEM_FASTBOOT_OPS *Ops
  )
{
  EFI_STATUS Status;

  if ((Ops == NULL) || (Ops->PublishVar == NULL)) {
    return;
  }

  if (FixedPcdGetBool (PcdOemLenovoHasBlUnlockSn)) {
    ZeroMem (mStrBlUnlockSn1, sizeof (mStrBlUnlockSn1));
    ZeroMem (mStrBlUnlockSn2, sizeof (mStrBlUnlockSn2));
    if (!EFI_ERROR (ReadLenovoUnlockSn (&Ops->BootOps,
                                        mStrBlUnlockSn1,
                                        sizeof (mStrBlUnlockSn1),
                                        mStrBlUnlockSn2,
                                        sizeof (mStrBlUnlockSn2))) &&
        (mStrBlUnlockSn1[0] != '\0') && (mStrBlUnlockSn2[0] != '\0')) {
      Ops->PublishVar ("BL_UNLOCK_SN2", mStrBlUnlockSn2);
      Ops->PublishVar ("BL_UNLOCK_SN1", mStrBlUnlockSn1);
    }
  }

  if (FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    ZeroMem (mStrPsn, sizeof (mStrPsn));
    Status = ReadLenovoPsn (&Ops->BootOps, mStrPsn, sizeof (mStrPsn));
    if (!EFI_ERROR (Status) && (mStrPsn[0] != '\0')) {
      Ops->PublishVar ("pserialno", mStrPsn);
    }

    ZeroMem (mStrGsn, sizeof (mStrGsn));
    Status = ReadLenovoGsn (&Ops->BootOps, mStrGsn, sizeof (mStrGsn));
    if (!EFI_ERROR (Status) && (mStrGsn[0] != '\0')) {
      Ops->PublishVar ("gserialno", mStrGsn);
    }

    ZeroMem (mStrBuildDisplayId, sizeof (mStrBuildDisplayId));
    Status = ReadLenovoBuildDisplayId (&Ops->BootOps,
                                       mStrBuildDisplayId,
                                       sizeof (mStrBuildDisplayId));
    if (!EFI_ERROR (Status) && (mStrBuildDisplayId[0] != '\0')) {
      Ops->PublishVar ("build.display.id", mStrBuildDisplayId);
    }
  }

  if (FixedPcdGetBool (PcdOemLenovoHasBoardIdDxe)) {
    ZeroMem (mStrHwBoardId, sizeof (mStrHwBoardId));
    Status = ReadLenovoHwBoardId (mStrHwBoardId, sizeof (mStrHwBoardId));
    if (!EFI_ERROR (Status) && (mStrHwBoardId[0] != '\0')) {
      Ops->PublishVar ("hwboardid", mStrHwBoardId);
    }
  }

  if (FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    ZeroMem (mStrModelName, sizeof (mStrModelName));
    Status = ReadLenovoModelName (&Ops->BootOps,
                                  mStrModelName,
                                  sizeof (mStrModelName));
    if (!EFI_ERROR (Status) && (mStrModelName[0] != '\0')) {
      Ops->PublishVar ("modelname", mStrModelName);
    }
  }

  if (FixedPcdGetBool (PcdOemLenovoHasRpmbRegion)) {
    ZeroMem (mStrRpmbRegion, sizeof (mStrRpmbRegion));
    Status = ReadLenovoRpmbRegion (&Ops->BootOps,
                                   mStrRpmbRegion,
                                   sizeof (mStrRpmbRegion),
                                   NULL);
    if (Status == EFI_NOT_FOUND) {
      DEBUG ((EFI_D_ERROR,
              "No region lock info detected in RPMB, this is abnormal!\n"));
    }
    Ops->PublishVar ("rpmb-region", mStrRpmbRegion);
  }

  if (FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    ZeroMem (mStrOemOwnInfoRegion, sizeof (mStrOemOwnInfoRegion));
    Status = ReadLenovoCountryCode (&Ops->BootOps,
                                    mStrOemOwnInfoRegion,
                                    sizeof (mStrOemOwnInfoRegion));
    if (!EFI_ERROR (Status) && (mStrOemOwnInfoRegion[0] != '\0')) {
      Ops->PublishVar ("oemowninfo-region", mStrOemOwnInfoRegion);
    }
  }
}

VOID
OemPlatformRegisterFastbootCmds (
  IN CONST OEM_FASTBOOT_OPS *Ops
  )
{
  mFbOps = Ops;
  if ((Ops == NULL) || (Ops->RegisterCmd == NULL)) {
    return;
  }

  if (FixedPcdGetBool (PcdOemLenovoHasRpmbRegion)) {
    Ops->RegisterCmd ("oem toggle-region", CmdOemToggleRegion);
  }
  if (FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    Ops->RegisterCmd ("oem oemowninfo-get", CmdOemOwnInfoGet);
  }
}

VOID
OemPlatformRefreshRpmbVars (
  IN CONST OEM_FASTBOOT_OPS *Ops
  )
{
  if ((Ops == NULL) || !FixedPcdGetBool (PcdOemLenovoHasRpmbRegion)) {
    return;
  }
  ReadLenovoRpmbRegion (&Ops->BootOps,
                        mStrRpmbRegion,
                        sizeof (mStrRpmbRegion),
                        NULL);
}

VOID
OemPlatformAppendRpmbInfo (
  IN CONST OEM_FASTBOOT_OPS *Ops
  )
{
  CHAR8 Line[LENOVO_LINE_BUF_SIZE];
  CHAR8 RpmbRegion[LENOVO_VAR_BUF_SIZE];
  CHAR8 CountryCode[LENOVO_OEMOWNINFO_COUNTRYCODE_LEN + 1];
  UINT32 Version = 0;
  EFI_STATUS Status;

  if ((Ops == NULL) || (Ops->SendInfoLine == NULL)) {
    return;
  }

  if (FixedPcdGetBool (PcdOemLenovoHasRpmbRegion)) {
    ZeroMem (RpmbRegion, sizeof (RpmbRegion));
    Status = ReadLenovoRpmbRegion (&Ops->BootOps,
                                   RpmbRegion,
                                   sizeof (RpmbRegion),
                                   &Version);
    if (Status == EFI_SUCCESS) {
      AsciiSPrint (Line, sizeof (Line), "rpmb_region: %a (ver=%u)",
                   RpmbRegion, Version);
    } else {
      AsciiSPrint (Line, sizeof (Line), "rpmb_region: %a", RpmbRegion);
    }
    Ops->SendInfoLine (Line);
  }

  if (FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    ZeroMem (CountryCode, sizeof (CountryCode));
    Status = ReadLenovoCountryCode (&Ops->BootOps,
                                    CountryCode,
                                    sizeof (CountryCode));
    if (!EFI_ERROR (Status) && (CountryCode[0] != '\0')) {
      AsciiSPrint (Line, sizeof (Line), "oemowninfo_region: %a", CountryCode);
    } else if (Status == EFI_NOT_FOUND) {
      AsciiSPrint (Line, sizeof (Line), "oemowninfo_region: unset");
    } else {
      AsciiSPrint (Line, sizeof (Line), "oemowninfo_region: unavailable");
    }
    Ops->SendInfoLine (Line);
  }
}

BOOLEAN
OemPlatformFormatBuildDisplayIdLine (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *Msg,
  IN  UINTN               MsgSize
  )
{
  CHAR8 BuildDisplayId[LENOVO_OEMOWNINFO_BUILD_DISPLAY_ID_LEN + 1];

  if ((Msg == NULL) || (MsgSize == 0)) {
    return FALSE;
  }
  Msg[0] = '\0';

  if (!FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    return FALSE;
  }

  ZeroMem (BuildDisplayId, sizeof (BuildDisplayId));
  if (EFI_ERROR (ReadLenovoBuildDisplayId (Ops,
                                           BuildDisplayId,
                                           sizeof (BuildDisplayId))) ||
      (BuildDisplayId[0] == '\0')) {
    AsciiStrCpyS (BuildDisplayId, sizeof (BuildDisplayId), "N/A");
  }
  AsciiSPrint (Msg, MsgSize, PablStr (STR_OEM_BUILD_DISPLAY_ID_FMT), BuildDisplayId);
  return TRUE;
}

VOID
OemPlatformFormatSerialLine (
  IN  CONST CHAR8 *SerialStr,
  OUT CHAR8       *Msg,
  IN  UINTN        MsgSize
  )
{
  if ((Msg == NULL) || (MsgSize == 0)) {
    return;
  }

  if (FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    AsciiSPrint (Msg, MsgSize, PablStr (STR_OEM_GSERIALNO_FMT),
                 (SerialStr != NULL) ? SerialStr : "");
  } else {
    AsciiSPrint (Msg, MsgSize, PablStr (STR_OEM_SERIALNO_FMT),
                 (SerialStr != NULL) ? SerialStr : "");
  }
}

BOOLEAN
OemPlatformFormatSecondarySerialLine (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *Msg,
  IN  UINTN               MsgSize
  )
{
  CHAR8 Psn[LENOVO_VAR_BUF_SIZE];

  if ((Msg == NULL) || (MsgSize == 0)) {
    return FALSE;
  }
  Msg[0] = '\0';

  if (!FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    return FALSE;
  }

  ZeroMem (Psn, sizeof (Psn));
  if (EFI_ERROR (ReadLenovoPsn (Ops, Psn, sizeof (Psn))) || (Psn[0] == '\0')) {
    AsciiStrCpyS (Psn, sizeof (Psn), "N/A");
  }
  AsciiSPrint (Msg, MsgSize, PablStr (STR_OEM_PSERIALNO_FMT), Psn);
  return TRUE;
}

BOOLEAN
OemPlatformFormatRegionLine (
  IN  CONST OEM_BOOT_OPS *Ops,
  OUT CHAR8              *Msg,
  IN  UINTN               MsgSize,
  OUT OEM_UI_COLOR       *OutColor
  )
{
  BOOLEAN HasRpmb = FixedPcdGetBool (PcdOemLenovoHasRpmbRegion);
  BOOLEAN HasOwnInfo = FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo);
  EFI_STATUS RpmbStatus = EFI_UNSUPPORTED;
  EFI_STATUS CountryStatus = EFI_UNSUPPORTED;
  CHAR8 RpmbStr[LENOVO_VAR_BUF_SIZE];
  CHAR8 CountryStr[LENOVO_OEMOWNINFO_COUNTRYCODE_LEN + 1];
  BOOLEAN IsRpmbPrc = FALSE;
  BOOLEAN IsRpmbRow = FALSE;
  BOOLEAN HasCountry = FALSE;
  BOOLEAN IsCountryCnxx = FALSE;

  if ((Msg == NULL) || (MsgSize == 0)) {
    return FALSE;
  }
  Msg[0] = '\0';
  if (OutColor != NULL) {
    *OutColor = OEM_UI_COLOR_WHITE;
  }

  if (!HasRpmb && !HasOwnInfo) {
    return FALSE;
  }

  if (HasRpmb) {
    ZeroMem (RpmbStr, sizeof (RpmbStr));
    RpmbStatus = ReadLenovoRpmbRegion (Ops, RpmbStr, sizeof (RpmbStr), NULL);
    if (RpmbStatus == EFI_NOT_FOUND) {
      AsciiStrCpyS (RpmbStr, sizeof (RpmbStr), PablStr (STR_OEM_VAL_UNSET));
    } else if (RpmbStatus == EFI_COMPROMISED_DATA) {
      AsciiStrCpyS (RpmbStr, sizeof (RpmbStr), PablStr (STR_OEM_VAL_CORRUPT));
    } else if (EFI_ERROR (RpmbStatus) || (RpmbStr[0] == '\0')) {
      AsciiStrCpyS (RpmbStr, sizeof (RpmbStr), PablStr (STR_OEM_VAL_UNAVAIL));
    } else {
      IsRpmbPrc = (AsciiStriCmp (RpmbStr, "PRC") == 0);
      IsRpmbRow = (AsciiStriCmp (RpmbStr, "ROW") == 0);
    }
  }

  if (HasOwnInfo) {
    ZeroMem (CountryStr, sizeof (CountryStr));
    CountryStatus = ReadLenovoCountryCode (Ops, CountryStr, sizeof (CountryStr));
    if (!EFI_ERROR (CountryStatus) && (CountryStr[0] != '\0')) {
      HasCountry = TRUE;
      IsCountryCnxx = (AsciiStriCmp (CountryStr, "CNXX") == 0);
    } else if (CountryStatus == EFI_NOT_FOUND) {
      AsciiStrCpyS (CountryStr, sizeof (CountryStr), PablStr (STR_OEM_VAL_UNSET));
    } else if (CountryStatus == EFI_COMPROMISED_DATA) {
      AsciiStrCpyS (CountryStr, sizeof (CountryStr), PablStr (STR_OEM_VAL_CORRUPT));
    } else {
      AsciiStrCpyS (CountryStr, sizeof (CountryStr), PablStr (STR_OEM_VAL_UNAVAIL));
    }
  }

  if (HasRpmb && HasOwnInfo) {
    if ((RpmbStatus == EFI_NOT_FOUND) ||
        (RpmbStatus == EFI_COMPROMISED_DATA) ||
        (CountryStatus == EFI_COMPROMISED_DATA)) {
      AsciiSPrint (Msg, MsgSize,
                   PablStr (STR_OEM_REGION_BOTH_ABNORMAL_FMT),
                   RpmbStr, CountryStr);
      if (OutColor != NULL) {
        *OutColor = OEM_UI_COLOR_RED;
      }
    } else if ((RpmbStatus == EFI_SUCCESS) && !IsRpmbPrc && !IsRpmbRow) {
      AsciiSPrint (Msg, MsgSize,
                   PablStr (STR_OEM_REGION_BOTH_INVALID_FMT),
                   RpmbStr, CountryStr);
      if (OutColor != NULL) {
        *OutColor = OEM_UI_COLOR_RED;
      }
    } else if ((IsRpmbPrc && IsCountryCnxx) ||
               (IsRpmbRow && HasCountry && !IsCountryCnxx)) {
      AsciiSPrint (Msg, MsgSize,
                   PablStr (STR_OEM_REGION_BOTH_FMT),
                   RpmbStr, CountryStr);
      if (OutColor != NULL) {
        *OutColor = OEM_UI_COLOR_WHITE;
      }
    } else if ((IsRpmbPrc && !IsCountryCnxx) ||
               (IsRpmbRow && IsCountryCnxx) ||
               (IsRpmbRow && !HasCountry)) {
      AsciiSPrint (Msg, MsgSize,
                   PablStr (STR_OEM_REGION_BOTH_MISMATCH_FMT),
                   RpmbStr, CountryStr);
      if (OutColor != NULL) {
        *OutColor = OEM_UI_COLOR_RED;
      }
    } else {
      AsciiSPrint (Msg, MsgSize,
                   PablStr (STR_OEM_REGION_BOTH_FMT),
                   RpmbStr, CountryStr);
      if (OutColor != NULL) {
        *OutColor = OEM_UI_COLOR_YELLOW;
      }
    }
  } else if (HasRpmb) {
    if ((RpmbStatus == EFI_NOT_FOUND) || (RpmbStatus == EFI_COMPROMISED_DATA)) {
      AsciiSPrint (Msg, MsgSize, PablStr (STR_OEM_REGION_RPMB_ABNORMAL_FMT), RpmbStr);
      if (OutColor != NULL) {
        *OutColor = OEM_UI_COLOR_RED;
      }
    } else if ((RpmbStatus == EFI_SUCCESS) && !IsRpmbPrc && !IsRpmbRow) {
      AsciiSPrint (Msg, MsgSize, PablStr (STR_OEM_REGION_RPMB_INVALID_FMT), RpmbStr);
      if (OutColor != NULL) {
        *OutColor = OEM_UI_COLOR_RED;
      }
    } else if (RpmbStatus == EFI_SUCCESS) {
      AsciiSPrint (Msg, MsgSize, PablStr (STR_OEM_REGION_RPMB_FMT), RpmbStr);
      if (OutColor != NULL) {
        *OutColor = OEM_UI_COLOR_WHITE;
      }
    } else {
      AsciiSPrint (Msg, MsgSize, PablStr (STR_OEM_REGION_RPMB_FMT), RpmbStr);
      if (OutColor != NULL) {
        *OutColor = OEM_UI_COLOR_YELLOW;
      }
    }
  } else {
    AsciiSPrint (Msg, MsgSize, PablStr (STR_OEM_REGION_OWNINFO_FMT), CountryStr);
    if (OutColor != NULL) {
      if (CountryStatus == EFI_COMPROMISED_DATA) {
        *OutColor = OEM_UI_COLOR_RED;
      } else if (HasCountry) {
        *OutColor = OEM_UI_COLOR_WHITE;
      } else {
        *OutColor = OEM_UI_COLOR_YELLOW;
      }
    }
  }

  return TRUE;
}

BOOLEAN
OemPlatformSupportsRpmbRegionToggle (
  VOID
  )
{
  return FixedPcdGetBool (PcdOemLenovoHasRpmbRegion);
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
  EFI_STATUS Status;
  CHAR8      RegionBuf[LENOVO_VAR_BUF_SIZE];

  if ((CurrentRegion == NULL) || (TargetRegion == NULL) ||
      (CurrentRegionLen < 4U) || (TargetRegionLen < 4U)) {
    return EFI_INVALID_PARAMETER;
  }

  CurrentRegion[0] = '\0';
  TargetRegion[0] = '\0';

  if (!FixedPcdGetBool (PcdOemLenovoHasRpmbRegion)) {
    return EFI_UNSUPPORTED;
  }

  ZeroMem (RegionBuf, sizeof (RegionBuf));
  Status = ReadLenovoRpmbRegion (Ops, RegionBuf, sizeof (RegionBuf), NULL);
  if (RegionBuf[0] != '\0') {
    AsciiStrnCpyS (CurrentRegion, CurrentRegionLen, RegionBuf,
                   CurrentRegionLen - 1U);
  }
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (AsciiStriCmp (RegionBuf, "PRC") == 0) {
    AsciiStrCpyS (CurrentRegion, CurrentRegionLen, "PRC");
    AsciiStrCpyS (TargetRegion, TargetRegionLen, "ROW");
    return EFI_SUCCESS;
  }
  if (AsciiStriCmp (RegionBuf, "ROW") == 0) {
    AsciiStrCpyS (CurrentRegion, CurrentRegionLen, "ROW");
    AsciiStrCpyS (TargetRegion, TargetRegionLen, "PRC");
    return EFI_SUCCESS;
  }

  return EFI_COMPROMISED_DATA;
}

EFI_STATUS
OemPlatformToggleRpmbRegion (
  IN  CONST OEM_BOOT_OPS              *Ops,
  IN  OEM_WRITE_DEVINFO_OEM_PAYLOAD_FN WriteDevInfoOemPayload,
  OUT CHAR8                           *NewRegion OPTIONAL,
  IN  UINT32                           NewRegionLen
  )
{
  EFI_STATUS Status;
  CHAR8      CurrentRegion[LENOVO_VAR_BUF_SIZE];
  CHAR8      TargetRegion[LENOVO_VAR_BUF_SIZE];

  if ((NewRegion != NULL) && (NewRegionLen > 0U)) {
    NewRegion[0] = '\0';
  }

  if (!FixedPcdGetBool (PcdOemLenovoHasRpmbRegion) ||
      (Ops == NULL) || (WriteDevInfoOemPayload == NULL)) {
    return EFI_UNSUPPORTED;
  }

  ZeroMem (CurrentRegion, sizeof (CurrentRegion));
  ZeroMem (TargetRegion, sizeof (TargetRegion));
  Status = OemPlatformGetRpmbRegionTogglePlan (Ops,
                                               CurrentRegion,
                                               sizeof (CurrentRegion),
                                               TargetRegion,
                                               sizeof (TargetRegion));
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = WriteLenovoRpmbRegionPayload (WriteDevInfoOemPayload, TargetRegion);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AsciiStrCpyS (mStrRpmbRegion, sizeof (mStrRpmbRegion), TargetRegion);
  if ((NewRegion != NULL) && (NewRegionLen > AsciiStrLen (TargetRegion))) {
    AsciiStrCpyS (NewRegion, NewRegionLen, TargetRegion);
  }
  return EFI_SUCCESS;
}

VOID
OemPlatformAppendBootParams (
  IN CONST OEM_BOOT_OPS     *Ops,
  IN OEM_BOOT_PARAM_EMITTER  Emit,
  IN VOID                   *Ctx
  )
{
  typedef EFI_STATUS (*LENOVO_FIELD_READER) (
    IN  CONST OEM_BOOT_OPS *Ops,
    OUT CHAR8              *Buf,
    IN  UINT32              Len
    );
  typedef struct {
    CONST CHAR8         *Key;
    LENOVO_FIELD_READER  Reader;
  } LENOVO_BOOT_PARAM_SPEC;
  STATIC CONST LENOVO_BOOT_PARAM_SPEC Specs[] = {
      {" androidboot.lenovo.psn=",      ReadLenovoPsn},
      {" androidboot.lenovo.gsn=",      ReadLenovoGsn},
      {" androidboot.lenovo.wifiaddr=", ReadLenovoWifiMac},
      {" androidboot.lenovo.btaddr=",   ReadLenovoBtMac},
      {" androidboot.countrycode=",     ReadLenovoCountryCode},
  };
  CHAR8 ValBuf[LENOVO_VAR_BUF_SIZE];
  UINTN i;

  if ((Emit == NULL) || !FixedPcdGetBool (PcdOemLenovoHasOemOwnInfo)) {
    return;
  }

  for (i = 0; i < ARRAY_SIZE (Specs); i++) {
    ZeroMem (ValBuf, sizeof (ValBuf));
    if (!EFI_ERROR (Specs[i].Reader (Ops, ValBuf, sizeof (ValBuf))) &&
        (ValBuf[0] != '\0')) {
      Emit (Specs[i].Key, ValBuf, Ctx);
    }
  }
}

UINT32
OemPlatformPatchFirstStageInit (
  IN OUT UINT8  *InitBuf,
  IN     UINTN   InitSize
  )
{
  (VOID)InitBuf;
  (VOID)InitSize;
  return 0;
}

UINT32
OemPlatformGetFastbootHotkey (
  VOID
  )
{
  return SCAN_DOWN;
}
