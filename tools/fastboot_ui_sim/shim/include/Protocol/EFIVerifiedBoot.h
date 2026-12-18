#ifndef _SIM_EFI_VERIFIED_BOOT_H_
#define _SIM_EFI_VERIFIED_BOOT_H_

#include <Uefi.h>

#define QCOM_VERIFIEDBOOT_PROTOCOL_REVISION       0x0000000000010003ULL
#define QCOM_VERIFIEDBOOT_PROTOCOL_FIRST_REVISION 0x0000000000010001ULL
#define MAX_PNAME_LENGTH  32
#define MAX_VERSION_LEN   64

extern EFI_GUID gEfiQcomVerifiedBootProtocolGuid;

typedef enum _vb_device_state_op_t {
  READ_CONFIG,
  WRITE_CONFIG,
  DEVICE_STATE_MAX = (int)0x7FFFFFFF,
} vb_device_state_op_t;

typedef enum _boot_state_t {
  GREEN,
  ORANGE,
  YELLOW,
  RED,
  BOOT_STATE_MAX = (int)0x7FFFFFFF,
} boot_state_t;

typedef struct _device_info_vb_t {
  BOOLEAN is_unlocked;
  BOOLEAN is_unlock_critical;
} device_info_vb_t;

typedef struct _QCOM_VERIFIEDBOOT_PROTOCOL QCOM_VERIFIEDBOOT_PROTOCOL;

struct _QCOM_VERIFIEDBOOT_PROTOCOL {
  UINT64 Revision;
};

#endif /* _SIM_EFI_VERIFIED_BOOT_H_ */
