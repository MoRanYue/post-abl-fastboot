/*
 * Copyright (c) 2026 WASDDestroy and PABL-FB Contributors.
 * SPDX-License-Identifier: LicenseRef-PABL-FB-NonCommercial
 * See LICENSE in the repository root for full terms.
 */

#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/LinuxLoaderLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PartitionTableUpdate.h>
#include <Library/PcdLib.h>
#include <Library/PrintLib.h>
#include <Library/Recovery.h>
#include <Library/SuperPartition.h>
#include <Library/UefiBootServicesTableLib.h>

#include "libavb/libavb.h"

#define SUPER_LP_HEADER_MIN_SIZE    128U
#define SUPER_LP_HEADER_FLAGS_OFF   128U
#define SUPER_LP_MAX_METADATA_SIZE  (4U * 1024U * 1024U)
#define SUPER_LP_MAX_SLOTS          8U

#define SUPER_PROBE_BYTES           4096U
#define SUPER_AVB_FOOTER_SIZE       64U
#define SUPER_AVB_FOOTER_MAGIC      0x66425641U /* "AVBf" LE */

#define SUPER_EROFS_MAGIC_OFF       0x400U
#define SUPER_EROFS_MAGIC           0xE0F5E1E2U
#define SUPER_EXT_MAGIC_OFF         0x438U
#define SUPER_EXT_MAGIC             0xEF53U
#define SUPER_F2FS_MAGIC_OFF        0x400U
#define SUPER_F2FS_MAGIC            0xF2F52010U
#define SUPER_SQUASHFS_MAGIC_OFF    0x0U
#define SUPER_SQUASHFS_MAGIC        0x73717368U /* "hsqs" LE */
#define SUPER_COW_MAGIC_OFF         0x0U
#define SUPER_COW_MAGIC             0x436F7743U /* "CowC" LE */

#pragma pack(1)
typedef struct {
  UINT32 Magic;
  UINT32 StructSize;
  UINT8  Checksum[32];
  UINT32 MetadataMaxSize;
  UINT32 MetadataSlotCount;
  UINT32 LogicalBlockSize;
} LP_METADATA_GEOMETRY;

typedef struct {
  UINT32 Offset;
  UINT32 NumEntries;
  UINT32 EntrySize;
} LP_METADATA_TABLE_DESCRIPTOR;

typedef struct {
  UINT32                       Magic;
  UINT16                       MajorVersion;
  UINT16                       MinorVersion;
  UINT32                       HeaderSize;
  UINT8                        HeaderChecksum[32];
  UINT32                       TablesSize;
  UINT8                        TablesChecksum[32];
  LP_METADATA_TABLE_DESCRIPTOR Partitions;
  LP_METADATA_TABLE_DESCRIPTOR Extents;
  LP_METADATA_TABLE_DESCRIPTOR Groups;
  LP_METADATA_TABLE_DESCRIPTOR BlockDevices;
} LP_METADATA_HEADER_V1_0;

typedef struct {
  CHAR8  Name[36];
  UINT32 Attributes;
  UINT32 FirstExtentIndex;
  UINT32 NumExtents;
  UINT32 GroupIndex;
} LP_METADATA_PARTITION;

typedef struct {
  UINT64 NumSectors;
  UINT32 TargetType;
  UINT64 TargetData;
  UINT32 TargetSource;
} LP_METADATA_EXTENT;

typedef struct {
  CHAR8  Name[36];
  UINT32 Flags;
  UINT64 MaximumSize;
} LP_METADATA_PARTITION_GROUP;

typedef struct {
  UINT64 FirstLogicalSector;
  UINT32 Alignment;
  UINT32 AlignmentOffset;
  UINT64 Size;
  CHAR8  PartitionName[36];
  UINT32 Flags;
} LP_METADATA_BLOCK_DEVICE;
#pragma pack()

STATIC_ASSERT (sizeof (LP_METADATA_GEOMETRY) == 52, "LP_METADATA_GEOMETRY size mismatch");
STATIC_ASSERT (sizeof (LP_METADATA_TABLE_DESCRIPTOR) == 12, "LP_METADATA_TABLE_DESCRIPTOR size mismatch");
STATIC_ASSERT (sizeof (LP_METADATA_HEADER_V1_0) == 128, "LP_METADATA_HEADER_V1_0 size mismatch");
STATIC_ASSERT (sizeof (LP_METADATA_PARTITION) == 52, "LP_METADATA_PARTITION size mismatch");
STATIC_ASSERT (sizeof (LP_METADATA_EXTENT) == 24, "LP_METADATA_EXTENT size mismatch");
STATIC_ASSERT (sizeof (LP_METADATA_PARTITION_GROUP) == 48, "LP_METADATA_PARTITION_GROUP size mismatch");
STATIC_ASSERT (sizeof (LP_METADATA_BLOCK_DEVICE) == 64, "LP_METADATA_BLOCK_DEVICE size mismatch");

STATIC CONST CHAR8 mDefaultSuperRequiredPartitionsCsv[] =
    "odm,product,system,system_ext,system_dlkm,vendor,vendor_dlkm";

STATIC SUPER_PARTITION_STATE mCachedSuperState;

STATIC UINT16
ReadLe16 (
  IN CONST UINT8 *Ptr
  )
{
  return (UINT16)Ptr[0] | ((UINT16)Ptr[1] << 8);
}

STATIC UINT32
ReadLe32 (
  IN CONST UINT8 *Ptr
  )
{
  return (UINT32)Ptr[0] |
         ((UINT32)Ptr[1] << 8) |
         ((UINT32)Ptr[2] << 16) |
         ((UINT32)Ptr[3] << 24);
}

STATIC BOOLEAN
EndsWithAscii (
  IN CONST CHAR8 *Str,
  IN CONST CHAR8 *Suffix
  )
{
  UINTN StrLen;
  UINTN SufLen;

  if ((Str == NULL) || (Suffix == NULL)) {
    return FALSE;
  }

  StrLen = AsciiStrLen (Str);
  SufLen = AsciiStrLen (Suffix);
  if (SufLen > StrLen) {
    return FALSE;
  }

  return (AsciiStrCmp (Str + (StrLen - SufLen), Suffix) == 0);
}

STATIC VOID
CopyLpName (
  OUT CHAR8       *Dst,
  IN  UINTN       DstSize,
  IN  CONST CHAR8 *Src,
  IN  UINTN       SrcMaxLen
  )
{
  UINTN Idx;

  if ((Dst == NULL) || (DstSize == 0)) {
    return;
  }

  for (Idx = 0; (Idx < SrcMaxLen) && (Idx + 1U < DstSize); Idx++) {
    if (Src[Idx] == '\0') {
      break;
    }
    Dst[Idx] = Src[Idx];
  }
  Dst[Idx] = '\0';
}

STATIC VOID
ComputeSha256ZeroedRange (
  IN  CONST UINT8 *Data,
  IN  UINTN       Len,
  IN  UINTN       ZeroOff,
  IN  UINTN       ZeroLen,
  OUT UINT8       OutDigest[32]
  )
{
  AvbSHA256Ctx Ctx;
  UINT8        Zeros[32];
  UINTN        ClampedZero;
  UINTN        Rem;
  UINTN        TailOff;

  avb_sha256_init (&Ctx);

  if ((ZeroLen == 0U) || (ZeroOff >= Len)) {
    if (Len > 0U) {
      avb_sha256_update (&Ctx, Data, (uint32_t)Len);
    }
  } else {
    if (ZeroOff > 0U) {
      avb_sha256_update (&Ctx, Data, (uint32_t)ZeroOff);
    }

    ClampedZero = ZeroLen;
    if (ClampedZero > (Len - ZeroOff)) {
      ClampedZero = Len - ZeroOff;
    }

    ZeroMem (Zeros, sizeof (Zeros));
    Rem = ClampedZero;
    while (Rem > 0U) {
      UINTN Chunk = (Rem > sizeof (Zeros)) ? sizeof (Zeros) : Rem;
      avb_sha256_update (&Ctx, Zeros, (uint32_t)Chunk);
      Rem -= Chunk;
    }

    TailOff = ZeroOff + ClampedZero;
    if (TailOff < Len) {
      avb_sha256_update (&Ctx, Data + TailOff, (uint32_t)(Len - TailOff));
    }
  }

  CopyMem (OutDigest, avb_sha256_final (&Ctx), 32);
}

STATIC EFI_STATUS
OpenSuperPartitionBlkIo (
  OUT EFI_BLOCK_IO_PROTOCOL **OutBlkIo,
  OUT UINT64                *OutSizeBytes
  )
{
  EFI_STATUS        Status;
  PartiSelectFilter HandleFilter;
  HandleInfo        HandleInfoList[2];
  UINT32            MaxHandles;
  UINT32            BlkIOAttrib;
  UINT64            SizeBytes;

  if ((OutBlkIo == NULL) || (OutSizeBytes == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *OutBlkIo = NULL;
  *OutSizeBytes = 0;

  BlkIOAttrib = BLK_IO_SEL_MEDIA_TYPE_NON_REMOVABLE |
                BLK_IO_SEL_PARTITIONED_GPT |
                BLK_IO_SEL_MATCH_PARTITION_LABEL;
  ZeroMem (&HandleFilter, sizeof (HandleFilter));
  HandleFilter.PartitionLabel = L"super";
  MaxHandles = ARRAY_SIZE (HandleInfoList);

  Status = GetBlkIOHandles (BlkIOAttrib, &HandleFilter, HandleInfoList, &MaxHandles);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (MaxHandles == 0) {
    return EFI_NOT_FOUND;
  }
  if (MaxHandles != 1) {
    return EFI_LOAD_ERROR;
  }
  if ((HandleInfoList[0].BlkIo == NULL) ||
      (HandleInfoList[0].BlkIo->Media == NULL) ||
      (HandleInfoList[0].BlkIo->Media->BlockSize == 0)) {
    return EFI_VOLUME_CORRUPTED;
  }

  SizeBytes = GetPartitionSize (HandleInfoList[0].BlkIo);
  if (SizeBytes == 0) {
    return EFI_VOLUME_CORRUPTED;
  }

  *OutBlkIo = HandleInfoList[0].BlkIo;
  *OutSizeBytes = SizeBytes;
  return EFI_SUCCESS;
}

STATIC EFI_STATUS
ReadSuperBytes (
  IN  EFI_BLOCK_IO_PROTOCOL *BlkIo,
  IN  UINT64                SuperSizeBytes,
  IN  UINT64                ByteOffset,
  IN  UINTN                 ByteLen,
  OUT VOID                  *OutBuf
  )
{
  EFI_STATUS Status;
  UINT32     BlockSize;
  EFI_LBA    StartLba;
  UINTN      IntraOff;
  UINTN      AlignedBytes;
  UINT8      *TmpBuf;

  if ((BlkIo == NULL) || (BlkIo->Media == NULL) || (OutBuf == NULL)) {
    return EFI_INVALID_PARAMETER;
  }
  if (ByteLen == 0) {
    return EFI_SUCCESS;
  }
  if ((ByteOffset > SuperSizeBytes) ||
      ((UINT64)ByteLen > (SuperSizeBytes - ByteOffset))) {
    return EFI_END_OF_MEDIA;
  }

  BlockSize = BlkIo->Media->BlockSize;
  if (BlockSize == 0) {
    return EFI_VOLUME_CORRUPTED;
  }

  StartLba = ByteOffset / BlockSize;
  IntraOff = (UINTN)(ByteOffset % BlockSize);
  AlignedBytes = ALIGN_VALUE (IntraOff + ByteLen, BlockSize);

  TmpBuf = AllocatePool (AlignedBytes);
  if (TmpBuf == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = BlkIo->ReadBlocks (BlkIo, BlkIo->Media->MediaId, StartLba,
                              AlignedBytes, TmpBuf);
  if (!EFI_ERROR (Status)) {
    CopyMem (OutBuf, TmpBuf + IntraOff, ByteLen);
  }

  FreePool (TmpBuf);
  return Status;
}

STATIC BOOLEAN
ValidateLpGeometry (
  IN  CONST UINT8          *RawBuf,
  IN  UINTN                BufSize,
  OUT LP_METADATA_GEOMETRY *OutGeo
  )
{
  LP_METADATA_GEOMETRY Geo;
  UINT8                Digest[32];

  if ((RawBuf == NULL) || (OutGeo == NULL) ||
      (BufSize < sizeof (LP_METADATA_GEOMETRY))) {
    return FALSE;
  }

  CopyMem (&Geo, RawBuf, sizeof (Geo));
  if (Geo.Magic != SUPER_LP_GEOMETRY_MAGIC) {
    return FALSE;
  }
  if ((Geo.StructSize < sizeof (LP_METADATA_GEOMETRY)) ||
      (Geo.StructSize > BufSize)) {
    return FALSE;
  }
  if ((Geo.MetadataMaxSize < 512U) ||
      (Geo.MetadataMaxSize > SUPER_LP_MAX_METADATA_SIZE) ||
      ((Geo.MetadataMaxSize % 512U) != 0U)) {
    return FALSE;
  }
  if ((Geo.MetadataSlotCount == 0U) ||
      (Geo.MetadataSlotCount > SUPER_LP_MAX_SLOTS)) {
    return FALSE;
  }
  if ((Geo.LogicalBlockSize < 512U) ||
      ((Geo.LogicalBlockSize % 512U) != 0U)) {
    return FALSE;
  }

  ComputeSha256ZeroedRange (
      RawBuf, Geo.StructSize,
      OFFSET_OF (LP_METADATA_GEOMETRY, Checksum),
      sizeof (Geo.Checksum),
      Digest);
  if (CompareMem (Digest, Geo.Checksum, sizeof (Digest)) != 0) {
    return FALSE;
  }

  CopyMem (OutGeo, &Geo, sizeof (Geo));
  return TRUE;
}

STATIC BOOLEAN
ValidateTableDescriptor (
  IN CONST LP_METADATA_TABLE_DESCRIPTOR *Desc,
  IN UINT32                             MinEntrySize,
  IN UINT32                             TablesSize
  )
{
  UINT64 End;

  if ((Desc == NULL) || (Desc->EntrySize < MinEntrySize)) {
    return FALSE;
  }
  if (Desc->NumEntries == 0U) {
    return (Desc->Offset <= TablesSize);
  }
  if (Desc->NumEntries > (TablesSize / Desc->EntrySize)) {
    return FALSE;
  }
  End = (UINT64)Desc->Offset + ((UINT64)Desc->NumEntries * (UINT64)Desc->EntrySize);
  return (End <= (UINT64)TablesSize);
}

STATIC BOOLEAN
ValidateLpMetadataBlob (
  IN  CONST UINT8             *Buf,
  IN  UINT32                  MaxSize,
  OUT LP_METADATA_HEADER_V1_0 *OutHdr,
  OUT UINT32                  *OutHeaderFlags
  )
{
  LP_METADATA_HEADER_V1_0 Hdr;
  UINT8                   Digest[32];
  UINT32                  Flags = 0U;

  if ((Buf == NULL) || (OutHdr == NULL) || (MaxSize < SUPER_LP_HEADER_MIN_SIZE)) {
    return FALSE;
  }

  CopyMem (&Hdr, Buf, sizeof (Hdr));
  if ((Hdr.Magic != SUPER_LP_HEADER_MAGIC) ||
      (Hdr.MajorVersion != SUPER_LP_MAJOR_VERSION)) {
    return FALSE;
  }
  if ((Hdr.HeaderSize < SUPER_LP_HEADER_MIN_SIZE) ||
      (Hdr.HeaderSize > MaxSize)) {
    return FALSE;
  }
  if (Hdr.TablesSize > (MaxSize - Hdr.HeaderSize)) {
    return FALSE;
  }

  ComputeSha256ZeroedRange (
      Buf, Hdr.HeaderSize,
      OFFSET_OF (LP_METADATA_HEADER_V1_0, HeaderChecksum),
      sizeof (Hdr.HeaderChecksum),
      Digest);
  if (CompareMem (Digest, Hdr.HeaderChecksum, sizeof (Digest)) != 0) {
    return FALSE;
  }

  ComputeSha256ZeroedRange (Buf + Hdr.HeaderSize, Hdr.TablesSize, 0, 0, Digest);
  if (CompareMem (Digest, Hdr.TablesChecksum, sizeof (Digest)) != 0) {
    return FALSE;
  }

  if (!ValidateTableDescriptor (&Hdr.Partitions, sizeof (LP_METADATA_PARTITION),
                                Hdr.TablesSize) ||
      !ValidateTableDescriptor (&Hdr.Extents, sizeof (LP_METADATA_EXTENT),
                                Hdr.TablesSize) ||
      !ValidateTableDescriptor (&Hdr.Groups, sizeof (LP_METADATA_PARTITION_GROUP),
                                Hdr.TablesSize) ||
      !ValidateTableDescriptor (&Hdr.BlockDevices, sizeof (LP_METADATA_BLOCK_DEVICE),
                                Hdr.TablesSize)) {
    return FALSE;
  }

  if (Hdr.HeaderSize >= (SUPER_LP_HEADER_FLAGS_OFF + sizeof (UINT32))) {
    Flags = ReadLe32 (Buf + SUPER_LP_HEADER_FLAGS_OFF);
  }

  CopyMem (OutHdr, &Hdr, sizeof (Hdr));
  if (OutHeaderFlags != NULL) {
    *OutHeaderFlags = Flags;
  }
  return TRUE;
}

STATIC EFI_STATUS
ReadSuperLogicalRange (
  IN  EFI_BLOCK_IO_PROTOCOL         *BlkIo,
  IN  UINT64                        SuperSizeBytes,
  IN  CONST SUPER_PARTITION_STATE   *State,
  IN  CONST SUPER_LOGICAL_PART_INFO *Part,
  IN  UINT64                        LogicalOffset,
  IN  UINTN                         ReadLen,
  OUT UINT8                         *OutBuf
  )
{
  UINTN Done = 0U;

  if ((BlkIo == NULL) || (State == NULL) || (Part == NULL) || (OutBuf == NULL)) {
    return EFI_INVALID_PARAMETER;
  }
  if ((LogicalOffset > Part->SizeBytes) ||
      ((UINT64)ReadLen > (Part->SizeBytes - LogicalOffset))) {
    return EFI_END_OF_MEDIA;
  }

  while (Done < ReadLen) {
    EFI_STATUS Status;
    UINT32     TargetType = 0U;
    UINT64     SuperPhysOff = 0ULL;
    UINT64     ExtentAvail = 0ULL;
    UINTN      ChunkLen;

    Status = SuperMapLogicalOffset (State, Part, LogicalOffset + Done,
                                    &TargetType, &SuperPhysOff, &ExtentAvail);
    if (EFI_ERROR (Status) || (ExtentAvail == 0ULL)) {
      return EFI_ERROR (Status) ? Status : EFI_VOLUME_CORRUPTED;
    }

    ChunkLen = ReadLen - Done;
    if ((UINT64)ChunkLen > ExtentAvail) {
      ChunkLen = (UINTN)ExtentAvail;
    }

    if (TargetType == SUPER_LP_TARGET_TYPE_ZERO) {
      ZeroMem (OutBuf + Done, ChunkLen);
    } else if (TargetType == SUPER_LP_TARGET_TYPE_LINEAR) {
      Status = ReadSuperBytes (BlkIo, SuperSizeBytes, SuperPhysOff,
                               ChunkLen, OutBuf + Done);
      if (EFI_ERROR (Status)) {
        return Status;
      }
    } else {
      return EFI_UNSUPPORTED;
    }

    Done += ChunkLen;
  }

  return EFI_SUCCESS;
}

STATIC BOOLEAN
IsBufferAllZero (
  IN CONST UINT8 *Buf,
  IN UINTN       Len
  )
{
  UINTN Idx;

  for (Idx = 0U; Idx < Len; Idx++) {
    if (Buf[Idx] != 0U) {
      return FALSE;
    }
  }
  return TRUE;
}

STATIC VOID
AppendSummaryReason (
  IN OUT CHAR8       *Buf,
  IN     UINTN       BufSize,
  IN     CONST CHAR8 *Item
  )
{
  if ((Buf == NULL) || (BufSize == 0U) || (Item == NULL) || (Item[0] == '\0')) {
    return;
  }
  if (Buf[0] != '\0') {
    AsciiStrnCatS (Buf, BufSize, "; ", 2U);
  }
  AsciiStrnCatS (Buf, BufSize, Item, BufSize - 1U);
}

STATIC VOID
EvaluateSuperHealth (
  IN     EFI_BLOCK_IO_PROTOCOL *BlkIo,
  IN OUT SUPER_PARTITION_STATE *State
  )
{
  UINT32   Idx;
  UINT32   ExtIdx;
  UINT32   OtherIdx;
  UINT32   OtherExtIdx;
  BOOLEAN  IsVabUnmerged;
  UINT8    *ProbeBuf = NULL;
  CHAR8    TempReason[96];

  State->SnapshotMergeStatus = GetSnapshotMergeStatus ();
  IsVabUnmerged = (State->SnapshotMergeStatus == SNAPSHOTTED) ||
                  (State->SnapshotMergeStatus == MERGING);

  ProbeBuf = AllocateZeroPool (SUPER_PROBE_BYTES);

  /* 1. Per-partition extent geometry & bounds check */
  for (Idx = 0U; Idx < State->PartitionCount; Idx++) {
    SUPER_LOGICAL_PART_INFO *Part = &State->Partitions[Idx];
    BOOLEAN                 OutOfBounds = FALSE;

    if (Part->NumExtents == 0U || Part->SizeBytes == 0ULL) {
      if (Part->IsActiveSlot) {
        Part->Health = SuperPartEmpty;
        State->EmptyActiveCount++;
      } else {
        Part->Health = SuperPartInactiveEmpty;
      }
      continue;
    }

    for (ExtIdx = 0U; ExtIdx < Part->NumExtents; ExtIdx++) {
      CONST SUPER_EXTENT_INFO *Ext =
          &State->Extents[Part->FirstExtentIndex + ExtIdx];

      if ((Ext->TargetType != SUPER_LP_TARGET_TYPE_LINEAR) &&
          (Ext->TargetType != SUPER_LP_TARGET_TYPE_ZERO)) {
        OutOfBounds = TRUE;
        break;
      }

      if (Ext->TargetType == SUPER_LP_TARGET_TYPE_LINEAR) {
        UINT64 FirstLogicalByte = State->FirstLogicalSector * SUPER_LP_SECTOR_SIZE;
        if ((Ext->SuperByteOffset < FirstLogicalByte) ||
            (Ext->SuperByteEnd < Ext->SuperByteOffset) ||
            (Ext->SuperByteEnd > State->SuperSizeBytes)) {
          OutOfBounds = TRUE;
          break;
        }
      }
    }

    if (OutOfBounds) {
      Part->Health = SuperPartOutOfBounds;
      State->OutOfBoundsCount++;
    } else {
      Part->Health = SuperPartHealthy;
    }
  }

  /* 2. Pairwise overlap check across non-empty active-slot linear extents */
  for (Idx = 0U; Idx < State->PartitionCount; Idx++) {
    SUPER_LOGICAL_PART_INFO *PartA = &State->Partitions[Idx];
    if (!PartA->IsActiveSlot || (PartA->NumExtents == 0U) ||
        (PartA->Health == SuperPartOutOfBounds)) {
      continue;
    }

    for (OtherIdx = Idx + 1U; OtherIdx < State->PartitionCount; OtherIdx++) {
      SUPER_LOGICAL_PART_INFO *PartB = &State->Partitions[OtherIdx];
      BOOLEAN                 Overlaps = FALSE;

      if (!PartB->IsActiveSlot || (PartB->NumExtents == 0U) ||
          (PartB->Health == SuperPartOutOfBounds)) {
        continue;
      }

      for (ExtIdx = 0U; (ExtIdx < PartA->NumExtents) && !Overlaps; ExtIdx++) {
        CONST SUPER_EXTENT_INFO *ExtA =
            &State->Extents[PartA->FirstExtentIndex + ExtIdx];
        if ((ExtA->TargetType != SUPER_LP_TARGET_TYPE_LINEAR) ||
            (ExtA->ByteLength == 0ULL)) {
          continue;
        }

        for (OtherExtIdx = 0U; OtherExtIdx < PartB->NumExtents; OtherExtIdx++) {
          CONST SUPER_EXTENT_INFO *ExtB =
              &State->Extents[PartB->FirstExtentIndex + OtherExtIdx];
          if ((ExtB->TargetType != SUPER_LP_TARGET_TYPE_LINEAR) ||
              (ExtB->ByteLength == 0ULL)) {
            continue;
          }

          if ((ExtA->SuperByteOffset < ExtB->SuperByteEnd) &&
              (ExtB->SuperByteOffset < ExtA->SuperByteEnd)) {
            Overlaps = TRUE;
            break;
          }
        }
      }

      if (Overlaps) {
        if (PartA->Health == SuperPartHealthy) {
          PartA->Health = SuperPartExtentOverlap;
          State->OverlapCount++;
        }
        if (PartB->Health == SuperPartHealthy) {
          PartB->Health = SuperPartExtentOverlap;
          State->OverlapCount++;
        }
      }
    }
  }

  /* 3. Filesystem / COW magic & AVB footer probe */
  for (Idx = 0U; Idx < State->PartitionCount; Idx++) {
    SUPER_LOGICAL_PART_INFO *Part = &State->Partitions[Idx];
    EFI_STATUS              Status;
    UINTN                   ProbeLen;

    if (Part->Health != SuperPartHealthy) {
      continue;
    }

    if (ProbeBuf == NULL) {
      Part->Health = SuperPartIoError;
      continue;
    }

    ProbeLen = (Part->SizeBytes < (UINT64)SUPER_PROBE_BYTES)
                   ? (UINTN)Part->SizeBytes
                   : SUPER_PROBE_BYTES;
    ZeroMem (ProbeBuf, SUPER_PROBE_BYTES);
    Status = ReadSuperLogicalRange (BlkIo, State->SuperSizeBytes, State, Part,
                                    0ULL, ProbeLen, ProbeBuf);
    if (EFI_ERROR (Status)) {
      Part->Health = SuperPartIoError;
      continue;
    }

    if (ProbeLen >= 4U) {
      Part->RawMagicAt0 = ReadLe32 (ProbeBuf + SUPER_SQUASHFS_MAGIC_OFF);
    }
    if (ProbeLen >= (SUPER_EROFS_MAGIC_OFF + 4U)) {
      Part->RawMagicAt400 = ReadLe32 (ProbeBuf + SUPER_EROFS_MAGIC_OFF);
    }

    if (Part->IsCow) {
      if (((ProbeLen >= 4U) &&
           (ReadLe32 (ProbeBuf + SUPER_COW_MAGIC_OFF) == SUPER_COW_MAGIC)) ||
          IsBufferAllZero (ProbeBuf, ProbeLen)) {
        Part->FsType = SuperFsCow;
        Part->Health = SuperPartHealthy;
      } else {
        Part->FsType = SuperFsNone;
        Part->Health = IsVabUnmerged ? SuperPartVabUnmerged : SuperPartBadMagic;
      }
    } else {
      if ((ProbeLen >= (SUPER_EROFS_MAGIC_OFF + 4U)) &&
          (ReadLe32 (ProbeBuf + SUPER_EROFS_MAGIC_OFF) == SUPER_EROFS_MAGIC)) {
        Part->FsType = SuperFsErofs;
      } else if ((ProbeLen >= (SUPER_EXT_MAGIC_OFF + 2U)) &&
                 (ReadLe16 (ProbeBuf + SUPER_EXT_MAGIC_OFF) == SUPER_EXT_MAGIC)) {
        Part->FsType = SuperFsExt4;
      } else if ((ProbeLen >= (SUPER_F2FS_MAGIC_OFF + 4U)) &&
                 (ReadLe32 (ProbeBuf + SUPER_F2FS_MAGIC_OFF) == SUPER_F2FS_MAGIC)) {
        Part->FsType = SuperFsF2fs;
      } else if ((ProbeLen >= 4U) &&
                 (ReadLe32 (ProbeBuf + SUPER_SQUASHFS_MAGIC_OFF) == SUPER_SQUASHFS_MAGIC)) {
        Part->FsType = SuperFsSquashfs;
      } else {
        Part->FsType = SuperFsNone;
      }

      if (Part->FsType == SuperFsNone) {
        if (IsVabUnmerged) {
          Part->Health = SuperPartVabUnmerged;
          State->VabUnmergedCount++;
        } else {
          Part->Health = SuperPartBadMagic;
          if (Part->IsActiveSlot) {
            State->BadMagicCount++;
          }
        }
      }
    }

    if (Part->SizeBytes >= SUPER_AVB_FOOTER_SIZE) {
      UINT8 FooterBuf[SUPER_AVB_FOOTER_SIZE];
      Status = ReadSuperLogicalRange (
          BlkIo, State->SuperSizeBytes, State, Part,
          Part->SizeBytes - SUPER_AVB_FOOTER_SIZE,
          SUPER_AVB_FOOTER_SIZE, FooterBuf);
      if (!EFI_ERROR (Status) &&
          (ReadLe32 (FooterBuf) == SUPER_AVB_FOOTER_MAGIC)) {
        Part->HasAvbFooter = TRUE;
      }
    }
  }

  if (ProbeBuf != NULL) {
    FreePool (ProbeBuf);
    ProbeBuf = NULL;
  }

  /* 4. Required active-slot logical partitions check (per-device CSV PCD) */
  {
    CONST CHAR8 *Csv =
        (CONST CHAR8 *)FixedPcdGetPtr (PcdPablSuperRequiredPartitions);
    CONST CHAR8 *Cursor;

    if ((Csv == NULL) || (Csv[0] == '\0')) {
      Csv = mDefaultSuperRequiredPartitionsCsv;
    }

    Cursor = Csv;
    while (*Cursor != '\0') {
      CHAR8   BaseName[SUPER_NAME_MAX_LEN];
      CHAR8   ExpectedName[SUPER_NAME_MAX_LEN];
      UINTN   BaseLen = 0U;
      BOOLEAN Found = FALSE;
      UINT32  PIdx;

      while ((*Cursor == ' ') || (*Cursor == '\t') || (*Cursor == ',')) {
        Cursor++;
      }
      if (*Cursor == '\0') {
        break;
      }

      while ((*Cursor != '\0') && (*Cursor != ',')) {
        if ((BaseLen + 1U) < sizeof (BaseName)) {
          BaseName[BaseLen++] = *Cursor;
        }
        Cursor++;
      }
      while ((BaseLen > 0U) &&
             ((BaseName[BaseLen - 1U] == ' ') ||
              (BaseName[BaseLen - 1U] == '\t'))) {
        BaseLen--;
      }
      BaseName[BaseLen] = '\0';
      if (BaseLen == 0U) {
        continue;
      }

      AsciiSPrint (ExpectedName, sizeof (ExpectedName), "%a%a",
                   BaseName, State->ActiveSlotSuffix);

      for (PIdx = 0U; PIdx < State->PartitionCount; PIdx++) {
        if (AsciiStrCmp (State->Partitions[PIdx].Name, ExpectedName) == 0) {
          State->Partitions[PIdx].IsRequired = TRUE;
          Found = TRUE;
          break;
        }
      }

      if (!Found && (State->MissingRequiredCount < SUPER_MAX_MISSING)) {
        AsciiStrCpyS (State->MissingRequired[State->MissingRequiredCount],
                      SUPER_NAME_MAX_LEN, ExpectedName);
        State->MissingRequiredCount++;
      }
    }
  }

  /* 5. Aggregate overall verdict and concise SummaryReason */
  for (Idx = 0U; Idx < State->PartitionCount; Idx++) {
    CONST SUPER_LOGICAL_PART_INFO *Part = &State->Partitions[Idx];
    if ((Part->Health != SuperPartHealthy) &&
        (Part->Health != SuperPartInactiveEmpty) &&
        (Part->Health != SuperPartVabUnmerged)) {
      State->UnhealthyPartCount++;
    }
  }

  State->Healthy = TRUE;
  if (State->UsedBackupGeometry) {
    State->Healthy = FALSE;
    AppendSummaryReason (State->SummaryReason, sizeof (State->SummaryReason),
                         "pri geo corrupt");
  }
  if (State->UsedBackupMetadata) {
    State->Healthy = FALSE;
    AppendSummaryReason (State->SummaryReason, sizeof (State->SummaryReason),
                         "pri meta corrupt");
  }
  if (State->MissingRequiredCount > 0U) {
    State->Healthy = FALSE;
    AsciiSPrint (TempReason, sizeof (TempReason), "missing:%a%a",
                 State->MissingRequired[0],
                 (State->MissingRequiredCount > 1U) ? ",..." : "");
    AppendSummaryReason (State->SummaryReason, sizeof (State->SummaryReason),
                         TempReason);
  }
  if (State->EmptyActiveCount > 0U) {
    State->Healthy = FALSE;
    for (Idx = 0U; Idx < State->PartitionCount; Idx++) {
      if (State->Partitions[Idx].Health == SuperPartEmpty) {
        AsciiSPrint (TempReason, sizeof (TempReason), "empty:%a%a",
                     State->Partitions[Idx].Name,
                     (State->EmptyActiveCount > 1U) ? ",..." : "");
        AppendSummaryReason (State->SummaryReason, sizeof (State->SummaryReason),
                             TempReason);
        break;
      }
    }
  }
  if (State->BadMagicCount > 0U) {
    State->Healthy = FALSE;
    for (Idx = 0U; Idx < State->PartitionCount; Idx++) {
      if (State->Partitions[Idx].IsActiveSlot &&
          (State->Partitions[Idx].Health == SuperPartBadMagic)) {
        AsciiSPrint (TempReason, sizeof (TempReason), "bad-magic:%a%a",
                     State->Partitions[Idx].Name,
                     (State->BadMagicCount > 1U) ? ",..." : "");
        AppendSummaryReason (State->SummaryReason, sizeof (State->SummaryReason),
                             TempReason);
        break;
      }
    }
  }
  if (State->OutOfBoundsCount > 0U) {
    State->Healthy = FALSE;
    AppendSummaryReason (State->SummaryReason, sizeof (State->SummaryReason),
                         "extent-oob");
  }
  if (State->OverlapCount > 0U) {
    State->Healthy = FALSE;
    AppendSummaryReason (State->SummaryReason, sizeof (State->SummaryReason),
                         "extent-overlap");
  }
  if (State->Healthy && (State->UnhealthyPartCount > 0U)) {
    State->Healthy = FALSE;
    AppendSummaryReason (State->SummaryReason, sizeof (State->SummaryReason),
                         "part-error");
  }
  if (State->Healthy && (State->VabUnmergedCount > 0U)) {
    AsciiSPrint (State->SummaryReason, sizeof (State->SummaryReason),
                 "vab-unmerged(%u)", State->VabUnmergedCount);
  } else if (State->Healthy) {
    AsciiStrCpyS (State->SummaryReason, sizeof (State->SummaryReason), "ok");
  }
}

EFI_STATUS
InspectSuperPartitionState (
  IN  BOOLEAN                     ForceRefresh,
  OUT CONST SUPER_PARTITION_STATE **OutState
  )
{
  EFI_STATUS            Status;
  EFI_BLOCK_IO_PROTOCOL *BlkIo = NULL;
  UINT64                SuperSizeBytes = 0ULL;
  Slot                  CurSlot;
  CHAR8                 CurSlotAscii[MAX_SLOT_SUFFIX_SZ];
  UINT8                 *GeoBuf = NULL;
  LP_METADATA_GEOMETRY  PriGeo;
  LP_METADATA_GEOMETRY  BakGeo;
  LP_METADATA_GEOMETRY  ActiveGeo;
  UINT32                SlotIdx;
  UINT64                PriMetaOff;
  UINT64                BakMetaOff;
  UINT8                 *MetaBuf = NULL;
  LP_METADATA_HEADER_V1_0 PriHdr;
  LP_METADATA_HEADER_V1_0 BakHdr;
  LP_METADATA_HEADER_V1_0 ActiveHdr;
  UINT32                PriFlags = 0U;
  UINT32                BakFlags = 0U;
  UINT32                ActiveFlags = 0U;
  BOOLEAN               HaveMeta = FALSE;
  CONST UINT8           *TablesBase;
  UINT32                Idx;
  UINT32                NextExtCursor = 0U;

  if (OutState == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  CurSlot = GetCurrentSlotSuffix ();
  ZeroMem (CurSlotAscii, sizeof (CurSlotAscii));
  UnicodeStrToAsciiStrS (CurSlot.Suffix, CurSlotAscii, sizeof (CurSlotAscii));

  if (!ForceRefresh &&
      mCachedSuperState.Valid &&
      (AsciiStrCmp (mCachedSuperState.ActiveSlotSuffix, CurSlotAscii) == 0)) {
    *OutState = &mCachedSuperState;
    return EFI_SUCCESS;
  }

  ZeroMem (&mCachedSuperState, sizeof (mCachedSuperState));
  mCachedSuperState.Valid = TRUE;
  AsciiStrCpyS (mCachedSuperState.ActiveSlotSuffix,
                sizeof (mCachedSuperState.ActiveSlotSuffix), CurSlotAscii);
  mCachedSuperState.SnapshotMergeStatus = GetSnapshotMergeStatus ();

  Status = OpenSuperPartitionBlkIo (&BlkIo, &SuperSizeBytes);
  if (EFI_ERROR (Status)) {
    mCachedSuperState.SuperFound = FALSE;
    mCachedSuperState.Healthy = FALSE;
    AsciiStrCpyS (mCachedSuperState.SummaryReason,
                  sizeof (mCachedSuperState.SummaryReason),
                  "super GPT not found");
    *OutState = &mCachedSuperState;
    return EFI_SUCCESS;
  }

  mCachedSuperState.SuperFound = TRUE;
  mCachedSuperState.SuperSizeBytes = SuperSizeBytes;
  mCachedSuperState.SuperBlockSize = BlkIo->Media->BlockSize;

  GeoBuf = AllocateZeroPool ((UINTN)SUPER_LP_GEOMETRY_SIZE);
  if (GeoBuf == NULL) {
    mCachedSuperState.Healthy = FALSE;
    AsciiStrCpyS (mCachedSuperState.SummaryReason,
                  sizeof (mCachedSuperState.SummaryReason), "oom");
    *OutState = &mCachedSuperState;
    return EFI_OUT_OF_RESOURCES;
  }

  if (!EFI_ERROR (ReadSuperBytes (BlkIo, SuperSizeBytes,
                                  SUPER_LP_RESERVED_BYTES,
                                  (UINTN)SUPER_LP_GEOMETRY_SIZE, GeoBuf))) {
    mCachedSuperState.GeometryPrimaryOk =
        ValidateLpGeometry (GeoBuf, (UINTN)SUPER_LP_GEOMETRY_SIZE, &PriGeo);
  }
  if (!EFI_ERROR (ReadSuperBytes (BlkIo, SuperSizeBytes,
                                  SUPER_LP_RESERVED_BYTES + SUPER_LP_GEOMETRY_SIZE,
                                  (UINTN)SUPER_LP_GEOMETRY_SIZE, GeoBuf))) {
    mCachedSuperState.GeometryBackupOk =
        ValidateLpGeometry (GeoBuf, (UINTN)SUPER_LP_GEOMETRY_SIZE, &BakGeo);
  }
  FreePool (GeoBuf);
  GeoBuf = NULL;

  if (mCachedSuperState.GeometryPrimaryOk) {
    CopyMem (&ActiveGeo, &PriGeo, sizeof (ActiveGeo));
  } else if (mCachedSuperState.GeometryBackupOk) {
    CopyMem (&ActiveGeo, &BakGeo, sizeof (ActiveGeo));
    mCachedSuperState.UsedBackupGeometry = TRUE;
  } else {
    mCachedSuperState.Healthy = FALSE;
    AsciiStrCpyS (mCachedSuperState.SummaryReason,
                  sizeof (mCachedSuperState.SummaryReason),
                  "bad LP geometry");
    *OutState = &mCachedSuperState;
    return EFI_SUCCESS;
  }

  mCachedSuperState.MetadataMaxSize = ActiveGeo.MetadataMaxSize;
  mCachedSuperState.MetadataSlotCount = ActiveGeo.MetadataSlotCount;
  mCachedSuperState.LogicalBlockSize = ActiveGeo.LogicalBlockSize;

  SlotIdx = (AsciiStrCmp (CurSlotAscii, "_b") == 0) ? 1U : 0U;
  if (SlotIdx >= ActiveGeo.MetadataSlotCount) {
    SlotIdx = 0U;
  }
  mCachedSuperState.MetadataSlotIndex = SlotIdx;

  PriMetaOff = SUPER_LP_RESERVED_BYTES + (2ULL * SUPER_LP_GEOMETRY_SIZE) +
               ((UINT64)ActiveGeo.MetadataMaxSize * (UINT64)SlotIdx);
  BakMetaOff = SUPER_LP_RESERVED_BYTES + (2ULL * SUPER_LP_GEOMETRY_SIZE) +
               ((UINT64)ActiveGeo.MetadataMaxSize *
                ((UINT64)ActiveGeo.MetadataSlotCount + (UINT64)SlotIdx));

  MetaBuf = AllocateZeroPool (ActiveGeo.MetadataMaxSize);
  if (MetaBuf == NULL) {
    mCachedSuperState.Healthy = FALSE;
    AsciiStrCpyS (mCachedSuperState.SummaryReason,
                  sizeof (mCachedSuperState.SummaryReason), "oom");
    *OutState = &mCachedSuperState;
    return EFI_OUT_OF_RESOURCES;
  }

  /* Check backup copy first so final MetaBuf holds primary when both are valid */
  if (!EFI_ERROR (ReadSuperBytes (BlkIo, SuperSizeBytes, BakMetaOff,
                                  ActiveGeo.MetadataMaxSize, MetaBuf))) {
    mCachedSuperState.MetadataBackupOk =
        ValidateLpMetadataBlob (MetaBuf, ActiveGeo.MetadataMaxSize,
                                &BakHdr, &BakFlags);
  }
  if (!EFI_ERROR (ReadSuperBytes (BlkIo, SuperSizeBytes, PriMetaOff,
                                  ActiveGeo.MetadataMaxSize, MetaBuf))) {
    mCachedSuperState.MetadataPrimaryOk =
        ValidateLpMetadataBlob (MetaBuf, ActiveGeo.MetadataMaxSize,
                                &PriHdr, &PriFlags);
  }

  if (mCachedSuperState.MetadataPrimaryOk) {
    CopyMem (&ActiveHdr, &PriHdr, sizeof (ActiveHdr));
    ActiveFlags = PriFlags;
    HaveMeta = TRUE;
  } else if (mCachedSuperState.MetadataBackupOk) {
    /* Re-read backup copy since primary read overwrote MetaBuf */
    if (!EFI_ERROR (ReadSuperBytes (BlkIo, SuperSizeBytes, BakMetaOff,
                                    ActiveGeo.MetadataMaxSize, MetaBuf))) {
      CopyMem (&ActiveHdr, &BakHdr, sizeof (ActiveHdr));
      ActiveFlags = BakFlags;
      mCachedSuperState.UsedBackupMetadata = TRUE;
      HaveMeta = TRUE;
    }
  }

  if (!HaveMeta) {
    FreePool (MetaBuf);
    mCachedSuperState.Healthy = FALSE;
    AsciiStrCpyS (mCachedSuperState.SummaryReason,
                  sizeof (mCachedSuperState.SummaryReason),
                  "bad LP metadata");
    *OutState = &mCachedSuperState;
    return EFI_SUCCESS;
  }

  mCachedSuperState.MetadataLoaded = TRUE;
  mCachedSuperState.MajorVersion = ActiveHdr.MajorVersion;
  mCachedSuperState.MinorVersion = ActiveHdr.MinorVersion;
  mCachedSuperState.HeaderFlags = ActiveFlags;

  TablesBase = MetaBuf + ActiveHdr.HeaderSize;

  if (ActiveHdr.BlockDevices.NumEntries > 0U) {
    LP_METADATA_BLOCK_DEVICE BlkDev;
    CopyMem (&BlkDev, TablesBase + ActiveHdr.BlockDevices.Offset, sizeof (BlkDev));
    mCachedSuperState.FirstLogicalSector = BlkDev.FirstLogicalSector;
  }

  for (Idx = 0U;
       (Idx < ActiveHdr.Groups.NumEntries) &&
       (mCachedSuperState.GroupCount < SUPER_MAX_GROUPS);
       Idx++) {
    LP_METADATA_PARTITION_GROUP RawGrp;
    SUPER_GROUP_INFO            *Grp;
    UINTN                       EntryOff;

    EntryOff = (UINTN)ActiveHdr.Groups.Offset +
               ((UINTN)Idx * (UINTN)ActiveHdr.Groups.EntrySize);
    CopyMem (&RawGrp, TablesBase + EntryOff, sizeof (RawGrp));

    Grp = &mCachedSuperState.Groups[mCachedSuperState.GroupCount++];
    CopyLpName (Grp->Name, sizeof (Grp->Name), RawGrp.Name, sizeof (RawGrp.Name));
    Grp->Flags = RawGrp.Flags;
    Grp->MaximumSize = RawGrp.MaximumSize;
    Grp->UsedSize = 0ULL;
  }

  for (Idx = 0U;
       (Idx < ActiveHdr.Partitions.NumEntries) &&
       (mCachedSuperState.PartitionCount < SUPER_MAX_PARTITIONS);
       Idx++) {
    LP_METADATA_PARTITION   RawPart;
    SUPER_LOGICAL_PART_INFO *Part;
    UINTN                   PartOff;
    UINT32                  ExtIdx;
    UINT64                  LogicalCur = 0ULL;
    UINT64                  ExpectedLinearNext = 0ULL;
    BOOLEAN                 Contiguous = TRUE;
    BOOLEAN                 HasLinear = FALSE;

    PartOff = (UINTN)ActiveHdr.Partitions.Offset +
              ((UINTN)Idx * (UINTN)ActiveHdr.Partitions.EntrySize);
    CopyMem (&RawPart, TablesBase + PartOff, sizeof (RawPart));

    Part = &mCachedSuperState.Partitions[mCachedSuperState.PartitionCount++];
    CopyLpName (Part->Name, sizeof (Part->Name), RawPart.Name, sizeof (RawPart.Name));
    Part->Attributes = RawPart.Attributes;
    Part->GroupIndex = RawPart.GroupIndex;
    Part->FirstExtentIndex = NextExtCursor;
    Part->IsCow = EndsWithAscii (Part->Name, "-cow");

    if (CurSlotAscii[0] == '\0') {
      Part->IsActiveSlot = !Part->IsCow;
      Part->IsInactiveSlot = FALSE;
    } else if (EndsWithAscii (Part->Name, CurSlotAscii)) {
      Part->IsActiveSlot = TRUE;
      Part->IsInactiveSlot = FALSE;
    } else if (EndsWithAscii (Part->Name, "_a") ||
               EndsWithAscii (Part->Name, "_b")) {
      Part->IsActiveSlot = FALSE;
      Part->IsInactiveSlot = TRUE;
    } else {
      Part->IsActiveSlot = !Part->IsCow;
      Part->IsInactiveSlot = FALSE;
    }

    for (ExtIdx = 0U; ExtIdx < RawPart.NumExtents; ExtIdx++) {
      LP_METADATA_EXTENT RawExt;
      SUPER_EXTENT_INFO  *Ext;
      UINT32             GlobalExtIdx;
      UINTN              ExtOff;
      UINT64             ByteLen;
      UINT64             PhysOff = 0ULL;

      if (NextExtCursor >= SUPER_MAX_EXTENTS) {
        Contiguous = FALSE;
        break;
      }

      GlobalExtIdx = RawPart.FirstExtentIndex + ExtIdx;
      if (GlobalExtIdx >= ActiveHdr.Extents.NumEntries) {
        break;
      }

      ExtOff = (UINTN)ActiveHdr.Extents.Offset +
               ((UINTN)GlobalExtIdx * (UINTN)ActiveHdr.Extents.EntrySize);
      CopyMem (&RawExt, TablesBase + ExtOff, sizeof (RawExt));

      Ext = &mCachedSuperState.Extents[NextExtCursor++];
      Part->NumExtents++;

      ByteLen = (RawExt.NumSectors <= (MAX_UINT64 / SUPER_LP_SECTOR_SIZE))
                    ? (RawExt.NumSectors * SUPER_LP_SECTOR_SIZE)
                    : 0ULL;
      Ext->LogicalOffset = LogicalCur;
      Ext->ByteLength = ByteLen;
      Ext->TargetType = RawExt.TargetType;

      if (RawExt.TargetType == SUPER_LP_TARGET_TYPE_LINEAR) {
        if ((RawExt.TargetSource == 0U) &&
            (RawExt.TargetData <= (MAX_UINT64 / SUPER_LP_SECTOR_SIZE))) {
          PhysOff = RawExt.TargetData * SUPER_LP_SECTOR_SIZE;
          Ext->SuperByteOffset = PhysOff;
          Ext->SuperByteEnd = (ByteLen <= (MAX_UINT64 - PhysOff))
                                  ? (PhysOff + ByteLen)
                                  : MAX_UINT64;
        } else {
          Ext->SuperByteOffset = MAX_UINT64;
          Ext->SuperByteEnd = MAX_UINT64;
        }

        if (!HasLinear) {
          Part->FirstLinearStart = Ext->SuperByteOffset;
          HasLinear = TRUE;
        } else if (Ext->SuperByteOffset != ExpectedLinearNext) {
          Contiguous = FALSE;
        }
        Part->LastLinearEnd = Ext->SuperByteEnd;
        ExpectedLinearNext = Ext->SuperByteEnd;
      } else {
        Contiguous = FALSE;
      }

      LogicalCur += ByteLen;
    }

    mCachedSuperState.ExtentCount = NextExtCursor;
    Part->SizeBytes = LogicalCur;
    Part->IsContiguousLinear = (Part->NumExtents > 0U) && HasLinear && Contiguous;

    if (Part->GroupIndex < mCachedSuperState.GroupCount) {
      mCachedSuperState.Groups[Part->GroupIndex].UsedSize += Part->SizeBytes;
    }
  }

  FreePool (MetaBuf);
  MetaBuf = NULL;

  EvaluateSuperHealth (BlkIo, &mCachedSuperState);

  *OutState = &mCachedSuperState;
  return EFI_SUCCESS;
}

VOID
InvalidateSuperPartitionCache (
  VOID
  )
{
  mCachedSuperState.Valid = FALSE;
}

EFI_STATUS
FindSuperLogicalPartition (
  IN  CONST CHAR8                   *Name,
  IN  BOOLEAN                       ForceRefresh,
  OUT CONST SUPER_PARTITION_STATE   **OutState OPTIONAL,
  OUT CONST SUPER_LOGICAL_PART_INFO **OutPart
  )
{
  EFI_STATUS                  Status;
  CONST SUPER_PARTITION_STATE *State = NULL;
  UINT32                      Idx;
  CHAR8                       SlottedName[SUPER_NAME_MAX_LEN];

  if ((Name == NULL) || (Name[0] == '\0') || (OutPart == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *OutPart = NULL;
  if (OutState != NULL) {
    *OutState = NULL;
  }

  Status = InspectSuperPartitionState (ForceRefresh, &State);
  if (EFI_ERROR (Status) || (State == NULL) || !State->MetadataLoaded) {
    return EFI_NOT_FOUND;
  }

  if (OutState != NULL) {
    *OutState = State;
  }

  for (Idx = 0U; Idx < State->PartitionCount; Idx++) {
    if (AsciiStrCmp (State->Partitions[Idx].Name, Name) == 0) {
      *OutPart = &State->Partitions[Idx];
      return EFI_SUCCESS;
    }
  }

  if ((State->ActiveSlotSuffix[0] != '\0') &&
      !EndsWithAscii (Name, "_a") &&
      !EndsWithAscii (Name, "_b") &&
      !EndsWithAscii (Name, "-cow")) {
    AsciiSPrint (SlottedName, sizeof (SlottedName), "%a%a",
                 Name, State->ActiveSlotSuffix);
    for (Idx = 0U; Idx < State->PartitionCount; Idx++) {
      if (AsciiStrCmp (State->Partitions[Idx].Name, SlottedName) == 0) {
        *OutPart = &State->Partitions[Idx];
        return EFI_SUCCESS;
      }
    }
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
SuperMapLogicalOffset (
  IN  CONST SUPER_PARTITION_STATE   *State,
  IN  CONST SUPER_LOGICAL_PART_INFO *Part,
  IN  UINT64                        LogicalOffset,
  OUT UINT32                        *OutTargetType,
  OUT UINT64                        *OutSuperByteOffset,
  OUT UINT64                        *OutContiguousBytes
  )
{
  UINT32 Idx;

  if ((State == NULL) || (Part == NULL) ||
      (OutTargetType == NULL) || (OutSuperByteOffset == NULL) ||
      (OutContiguousBytes == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (LogicalOffset >= Part->SizeBytes) {
    return EFI_END_OF_MEDIA;
  }

  for (Idx = 0U; Idx < Part->NumExtents; Idx++) {
    CONST SUPER_EXTENT_INFO *Ext;
    UINT32                  GlobalIdx = Part->FirstExtentIndex + Idx;

    if (GlobalIdx >= State->ExtentCount) {
      break;
    }

    Ext = &State->Extents[GlobalIdx];
    if ((LogicalOffset >= Ext->LogicalOffset) &&
        (LogicalOffset < (Ext->LogicalOffset + Ext->ByteLength))) {
      UINT64 Delta = LogicalOffset - Ext->LogicalOffset;
      *OutTargetType = Ext->TargetType;
      *OutContiguousBytes = Ext->ByteLength - Delta;
      if (Ext->TargetType == SUPER_LP_TARGET_TYPE_LINEAR) {
        *OutSuperByteOffset = Ext->SuperByteOffset + Delta;
      } else {
        *OutSuperByteOffset = 0ULL;
      }
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

CONST CHAR8 *
SuperFsTypeToString (
  IN SUPER_FS_TYPE FsType
  )
{
  switch (FsType) {
  case SuperFsErofs:
    return "erofs";
  case SuperFsExt4:
    return "ext4";
  case SuperFsF2fs:
    return "f2fs";
  case SuperFsSquashfs:
    return "squashfs";
  case SuperFsCow:
    return "cow";
  case SuperFsNone:
  default:
    return "none";
  }
}

CONST CHAR8 *
SuperPartHealthToString (
  IN SUPER_PART_HEALTH Health
  )
{
  switch (Health) {
  case SuperPartHealthy:
    return "ok";
  case SuperPartInactiveEmpty:
    return "inactive-empty";
  case SuperPartEmpty:
    return "empty";
  case SuperPartBadMagic:
    return "bad-magic";
  case SuperPartOutOfBounds:
    return "out-of-bounds";
  case SuperPartExtentOverlap:
    return "overlap";
  case SuperPartVabUnmerged:
    return "vab-unmerged";
  case SuperPartIoError:
  default:
    return "io-error";
  }
}

CONST CHAR8 *
SuperSnapshotStatusToString (
  IN VirtualAbMergeStatus Status
  )
{
  switch (Status) {
  case NONE_MERGE_STATUS:
    return "none";
  case SNAPSHOTTED:
    return "snapshotted";
  case MERGING:
    return "merging";
  case CANCELLED:
    return "cancelled";
  case UNKNOWN_MERGE_STATUS:
  default:
    return "unknown";
  }
}
