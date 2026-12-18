#ifndef _SIM_DEBUG_LIB_H_
#define _SIM_DEBUG_LIB_H_

#include <Uefi.h>

#define EFI_D_INIT     0x00000001U
#define EFI_D_WARN     0x00000002U
#define EFI_D_LOAD     0x00000004U
#define EFI_D_FS       0x00000008U
#define EFI_D_POOL     0x00000010U
#define EFI_D_PAGE     0x00000020U
#define EFI_D_INFO     0x00000040U
#define EFI_D_DISPATCH 0x00000080U
#define EFI_D_VARIABLE 0x00000100U
#define EFI_D_BM       0x00000400U
#define EFI_D_BLKIO    0x00001000U
#define EFI_D_NET      0x00004000U
#define EFI_D_UNDI     0x00010000U
#define EFI_D_LOADFILE 0x00020000U
#define EFI_D_EVENT    0x00080000U
#define EFI_D_VERBOSE  0x00400000U
#define EFI_D_ERROR    0x80000000U

VOID SimDebugPrint (IN UINTN ErrorLevel, IN CONST CHAR8 *Format, ...);

#define DEBUG(Expression) SimDebugPrint Expression

#endif /* _SIM_DEBUG_LIB_H_ */
