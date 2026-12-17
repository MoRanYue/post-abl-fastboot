#ifndef __PABL_HW_WDOG_H__
#define __PABL_HW_WDOG_H__

#include <Uefi.h>

#define PABL_GH_WDOG_SMC_MANAGE   0x86000005ULL
#define PABL_GH_WDOG_SMC_STATUS   0x86000006ULL
#define PABL_GH_WDOG_SMC_PET      0x86000007ULL
#define PABL_GH_WDOG_SMC_SET_TIME 0x86000008ULL

#define PABL_GH_WDOG_OP_DISABLE   2ULL
#define PABL_GH_WDOG_OP_ENABLE    3ULL

#define PABL_GH_WDOG_MIN_MS       100U
#define PABL_GH_WDOG_MAX_MS       30000U

STATIC inline UINT64
PablGhWdogSmcCall (
  IN  UINT64  FuncId,
  IN  UINT64  Arg1,
  IN  UINT64  Arg2,
  OUT UINT64 *Out1 OPTIONAL,
  OUT UINT64 *Out2 OPTIONAL
  )
{
#if defined(__aarch64__)
  register UINT64 r0 __asm__ ("x0") = FuncId;
  register UINT64 r1 __asm__ ("x1") = Arg1;
  register UINT64 r2 __asm__ ("x2") = Arg2;
  register UINT64 r3 __asm__ ("x3") = 0;

  __asm__ __volatile__ (
    "smc #0\n"
    : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3)
    :
    : "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11",
      "x12", "x13", "x14", "x15", "x16", "x17", "memory"
  );

  if (Out1 != NULL) {
    *Out1 = r1;
  }
  if (Out2 != NULL) {
    *Out2 = r2;
  }
  return r0;
#else
  (VOID)FuncId;
  (VOID)Arg1;
  (VOID)Arg2;
  if (Out1 != NULL) {
    *Out1 = 0;
  }
  if (Out2 != NULL) {
    *Out2 = 0;
  }
  return 0xFFFFFFFFULL;
#endif
}

STATIC inline BOOLEAN
PablGhWdogIsEnabled (VOID)
{
  UINT64 X1 = 0;
  UINT64 Ret = PablGhWdogSmcCall (PABL_GH_WDOG_SMC_STATUS, 0, 0, &X1, NULL);

  return (((UINT32)Ret == 0U) && ((X1 & 1ULL) != 0ULL));
}

STATIC inline BOOLEAN
PablGhWdogArm (
  IN  UINT32  TimeoutMs,
  OUT UINT64 *OutSetRet OPTIONAL,
  OUT UINT64 *OutEnRet OPTIONAL
  )
{
  UINT32 ClampedMs = TimeoutMs;
  UINT64 SetRet;
  UINT64 EnRet;

  if (ClampedMs < PABL_GH_WDOG_MIN_MS) {
    ClampedMs = PABL_GH_WDOG_MIN_MS;
  } else if (ClampedMs > PABL_GH_WDOG_MAX_MS) {
    ClampedMs = PABL_GH_WDOG_MAX_MS;
  }

  SetRet = PablGhWdogSmcCall (
             PABL_GH_WDOG_SMC_SET_TIME,
             (UINT64)ClampedMs,
             (UINT64)ClampedMs,
             NULL,
             NULL
             );
  EnRet = PablGhWdogSmcCall (
            PABL_GH_WDOG_SMC_MANAGE,
            PABL_GH_WDOG_OP_ENABLE,
            0,
            NULL,
            NULL
            );

  if (OutSetRet != NULL) {
    *OutSetRet = SetRet;
  }
  if (OutEnRet != NULL) {
    *OutEnRet = EnRet;
  }

  return (((UINT32)SetRet == 0U) && ((UINT32)EnRet == 0U));
}

STATIC inline UINT64
PablGhWdogPet (VOID)
{
  return PablGhWdogSmcCall (PABL_GH_WDOG_SMC_PET, 0, 0, NULL, NULL);
}

STATIC inline UINT64
PablGhWdogDisarm (VOID)
{
  return PablGhWdogSmcCall (
           PABL_GH_WDOG_SMC_MANAGE,
           PABL_GH_WDOG_OP_DISABLE,
           0,
           NULL,
           NULL
           );
}

#endif
