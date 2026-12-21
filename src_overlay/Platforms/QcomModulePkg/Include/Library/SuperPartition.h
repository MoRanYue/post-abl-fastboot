/*
 * Copyright (c) 2026 WASDDestroy and PABL-FB Contributors.
 * SPDX-License-Identifier: LicenseRef-PABL-FB-NonCommercial
 * See LICENSE in the repository root for full terms.
 */

#ifndef _SUPER_PARTITION_H_
#define _SUPER_PARTITION_H_

#include <Library/PartitionTableUpdate.h>
#include <Library/Recovery.h>
#include <Uefi.h>

#define SUPER_LP_RESERVED_BYTES     4096ULL
#define SUPER_LP_GEOMETRY_MAGIC     0x616C4467U
#define SUPER_LP_GEOMETRY_SIZE      4096ULL
#define SUPER_LP_HEADER_MAGIC       0x414C5030U
#define SUPER_LP_MAJOR_VERSION      10U
#define SUPER_LP_SECTOR_SIZE        512ULL
#define SUPER_LP_TARGET_TYPE_LINEAR 0U
#define SUPER_LP_TARGET_TYPE_ZERO   1U

#define SUPER_MAX_PARTITIONS        64U
#define SUPER_MAX_EXTENTS           256U
#define SUPER_MAX_GROUPS            16U
#define SUPER_MAX_MISSING           16U
#define SUPER_NAME_MAX_LEN          37U

typedef enum {
  SuperFsNone = 0,
  SuperFsErofs,
  SuperFsExt4,
  SuperFsF2fs,
  SuperFsSquashfs,
  SuperFsCow,
} SUPER_FS_TYPE;

typedef enum {
  SuperPartHealthy = 0,
  SuperPartInactiveEmpty,
  SuperPartEmpty,
  SuperPartBadMagic,
  SuperPartOutOfBounds,
  SuperPartExtentOverlap,
  SuperPartVabUnmerged,
  SuperPartIoError,
} SUPER_PART_HEALTH;

typedef struct {
  UINT64 LogicalOffset;
  UINT64 ByteLength;
  UINT32 TargetType;
  UINT64 SuperByteOffset;
  UINT64 SuperByteEnd;
} SUPER_EXTENT_INFO;

typedef struct {
  CHAR8  Name[SUPER_NAME_MAX_LEN];
  UINT32 Flags;
  UINT64 MaximumSize;
  UINT64 UsedSize;
} SUPER_GROUP_INFO;

typedef struct {
  CHAR8             Name[SUPER_NAME_MAX_LEN];
  UINT32            Attributes;
  UINT32            GroupIndex;
  UINT32            FirstExtentIndex;
  UINT32            NumExtents;
  UINT64            SizeBytes;
  UINT64            FirstLinearStart;
  UINT64            LastLinearEnd;
  BOOLEAN           IsContiguousLinear;
  BOOLEAN           IsActiveSlot;
  BOOLEAN           IsInactiveSlot;
  BOOLEAN           IsCow;
  BOOLEAN           IsRequired;
  BOOLEAN           HasAvbFooter;
  SUPER_FS_TYPE     FsType;
  SUPER_PART_HEALTH Health;
  UINT32            RawMagicAt400;
  UINT32            RawMagicAt0;
} SUPER_LOGICAL_PART_INFO;

typedef struct {
  BOOLEAN                 Valid;
  BOOLEAN                 SuperFound;
  UINT64                  SuperSizeBytes;
  UINT32                  SuperBlockSize;
  CHAR8                   ActiveSlotSuffix[MAX_SLOT_SUFFIX_SZ];
  UINT32                  MetadataSlotIndex;
  BOOLEAN                 GeometryPrimaryOk;
  BOOLEAN                 GeometryBackupOk;
  BOOLEAN                 MetadataPrimaryOk;
  BOOLEAN                 MetadataBackupOk;
  BOOLEAN                 MetadataLoaded;
  BOOLEAN                 UsedBackupGeometry;
  BOOLEAN                 UsedBackupMetadata;
  UINT16                  MajorVersion;
  UINT16                  MinorVersion;
  UINT32                  HeaderFlags;
  UINT32                  MetadataMaxSize;
  UINT32                  MetadataSlotCount;
  UINT32                  LogicalBlockSize;
  UINT64                  FirstLogicalSector;
  VirtualAbMergeStatus    SnapshotMergeStatus;
  UINT32                  GroupCount;
  SUPER_GROUP_INFO        Groups[SUPER_MAX_GROUPS];
  UINT32                  ExtentCount;
  SUPER_EXTENT_INFO       Extents[SUPER_MAX_EXTENTS];
  UINT32                  PartitionCount;
  SUPER_LOGICAL_PART_INFO Partitions[SUPER_MAX_PARTITIONS];
  UINT32                  MissingRequiredCount;
  CHAR8                   MissingRequired[SUPER_MAX_MISSING][SUPER_NAME_MAX_LEN];
  UINT32                  UnhealthyPartCount;
  UINT32                  BadMagicCount;
  UINT32                  EmptyActiveCount;
  UINT32                  OutOfBoundsCount;
  UINT32                  OverlapCount;
  UINT32                  VabUnmergedCount;
  BOOLEAN                 Healthy;
  CHAR8                   SummaryReason[128];
} SUPER_PARTITION_STATE;

EFI_STATUS
InspectSuperPartitionState (
  IN  BOOLEAN                     ForceRefresh,
  OUT CONST SUPER_PARTITION_STATE **OutState
  );

VOID
InvalidateSuperPartitionCache (
  VOID
  );

EFI_STATUS
FindSuperLogicalPartition (
  IN  CONST CHAR8                   *Name,
  IN  BOOLEAN                       ForceRefresh,
  OUT CONST SUPER_PARTITION_STATE   **OutState OPTIONAL,
  OUT CONST SUPER_LOGICAL_PART_INFO **OutPart
  );

EFI_STATUS
SuperMapLogicalOffset (
  IN  CONST SUPER_PARTITION_STATE   *State,
  IN  CONST SUPER_LOGICAL_PART_INFO *Part,
  IN  UINT64                        LogicalOffset,
  OUT UINT32                        *OutTargetType,
  OUT UINT64                        *OutSuperByteOffset,
  OUT UINT64                        *OutContiguousBytes
  );

CONST CHAR8 *
SuperFsTypeToString (
  IN SUPER_FS_TYPE FsType
  );

CONST CHAR8 *
SuperPartHealthToString (
  IN SUPER_PART_HEALTH Health
  );

CONST CHAR8 *
SuperSnapshotStatusToString (
  IN VirtualAbMergeStatus Status
  );

#endif
