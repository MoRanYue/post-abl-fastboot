#ifndef _SIM_UEFI_H_
#define _SIM_UEFI_H_

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <limits.h>

#ifdef _WIN32
#include <wchar.h>
#endif

typedef uint8_t   BOOLEAN;
typedef int8_t    INT8;
typedef uint8_t   UINT8;
typedef int16_t   INT16;
typedef uint16_t  UINT16;
typedef int32_t   INT32;
typedef uint32_t  UINT32;
typedef int64_t   INT64;
typedef uint64_t  UINT64;
typedef intptr_t  INTN;
typedef uintptr_t UINTN;
typedef char      CHAR8;
#ifdef _WIN32
typedef wchar_t   CHAR16;
#else
typedef uint16_t  CHAR16;
#endif
typedef void      VOID;

#define STATIC static
#define CONST  const
#define IN
#define OUT
#define OPTIONAL
#define EFIAPI

#ifndef TRUE
#define TRUE  ((BOOLEAN)1)
#endif
#ifndef FALSE
#define FALSE ((BOOLEAN)0)
#endif

typedef UINTN  RETURN_STATUS;
typedef UINTN  EFI_STATUS;
typedef VOID   *EFI_HANDLE;
typedef VOID   *EFI_EVENT;
typedef UINT64 EFI_LBA;
typedef UINTN  EFI_TPL;

#define MAX_BIT (((UINTN)1) << (sizeof(UINTN) * 8 - 1))
#define ENCODE_ERROR(StatusCode)   ((RETURN_STATUS)(MAX_BIT | (StatusCode)))
#define ENCODE_WARNING(StatusCode) ((RETURN_STATUS)(StatusCode))

#define RETURN_SUCCESS              ((RETURN_STATUS)0)
#define RETURN_INVALID_PARAMETER    ENCODE_ERROR(2)
#define RETURN_UNSUPPORTED          ENCODE_ERROR(3)
#define RETURN_BAD_BUFFER_SIZE      ENCODE_ERROR(4)
#define RETURN_BUFFER_TOO_SMALL     ENCODE_ERROR(5)
#define RETURN_NOT_READY            ENCODE_ERROR(6)
#define RETURN_DEVICE_ERROR         ENCODE_ERROR(7)
#define RETURN_OUT_OF_RESOURCES     ENCODE_ERROR(9)
#define RETURN_NOT_FOUND            ENCODE_ERROR(14)
#define RETURN_ABORTED              ENCODE_ERROR(21)
#define RETURN_CRC_ERROR            ENCODE_ERROR(27)
#define RETURN_COMPROMISED_DATA     ENCODE_ERROR(33)

#define EFI_SUCCESS                 RETURN_SUCCESS
#define EFI_INVALID_PARAMETER       RETURN_INVALID_PARAMETER
#define EFI_UNSUPPORTED             RETURN_UNSUPPORTED
#define EFI_BAD_BUFFER_SIZE         RETURN_BAD_BUFFER_SIZE
#define EFI_BUFFER_TOO_SMALL        RETURN_BUFFER_TOO_SMALL
#define EFI_NOT_READY               RETURN_NOT_READY
#define EFI_DEVICE_ERROR            RETURN_DEVICE_ERROR
#define EFI_OUT_OF_RESOURCES        RETURN_OUT_OF_RESOURCES
#define EFI_NOT_FOUND               RETURN_NOT_FOUND
#define EFI_ABORTED                 RETURN_ABORTED
#define EFI_CRC_ERROR               RETURN_CRC_ERROR
#define EFI_COMPROMISED_DATA        RETURN_COMPROMISED_DATA
#define EFI_NOT_STARTED             ENCODE_ERROR(19)

#define RETURN_ERROR(StatusCode)    (((INTN)(RETURN_STATUS)(StatusCode)) < 0)
#define EFI_ERROR(StatusCode)       (((INTN)(EFI_STATUS)(StatusCode)) < 0)

typedef struct {
  UINT32 Data1;
  UINT16 Data2;
  UINT16 Data3;
  UINT8  Data4[8];
} EFI_GUID;

#define EVT_TIMER          0x80000000U
#define EVT_NOTIFY_SIGNAL  0x00000200U
#define TPL_CALLBACK       8

typedef enum {
  TimerCancel,
  TimerPeriodic,
  TimerRelative
} EFI_TIMER_DELAY;

typedef VOID (EFIAPI *EFI_EVENT_NOTIFY) (
  IN EFI_EVENT Event,
  IN VOID      *Context
  );

#define ARRAY_SIZE(Arr) (sizeof(Arr) / sizeof((Arr)[0]))
#define OFFSET_OF(TYPE, Field) ((UINTN)__builtin_offsetof(TYPE, Field))
#define STATIC_ASSERT _Static_assert

#ifndef MIN
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#endif

#define EFI_GLYPH_WIDTH  8U
#define EFI_GLYPH_HEIGHT 19U

typedef struct _EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
  EFI_STATUS (EFIAPI *Reset) (VOID *This, BOOLEAN ExtendedVerification);
  EFI_STATUS (EFIAPI *OutputString) (VOID *This, CHAR16 *String);
  EFI_STATUS (EFIAPI *TestString) (VOID *This, CHAR16 *String);
  EFI_STATUS (EFIAPI *QueryMode) (VOID *This, UINTN ModeNumber, UINTN *Columns, UINTN *Rows);
  EFI_STATUS (EFIAPI *SetMode) (VOID *This, UINTN ModeNumber);
  EFI_STATUS (EFIAPI *SetAttribute) (VOID *This, UINTN Attribute);
  EFI_STATUS (EFIAPI *ClearScreen) (struct _EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This);
} EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;

typedef EFI_STATUS (EFIAPI *EFI_LOCATE_PROTOCOL) (
  IN  EFI_GUID *Protocol,
  IN  VOID     *Registration OPTIONAL,
  OUT VOID     **Interface
  );

typedef EFI_STATUS (EFIAPI *EFI_HANDLE_PROTOCOL) (
  IN  EFI_HANDLE Handle,
  IN  EFI_GUID   *Protocol,
  OUT VOID       **Interface
  );

typedef EFI_STATUS (EFIAPI *EFI_CREATE_EVENT) (
  IN  UINT32           Type,
  IN  EFI_TPL          NotifyTpl,
  IN  EFI_EVENT_NOTIFY NotifyFunction,
  IN  VOID             *NotifyContext,
  OUT EFI_EVENT        *Event
  );

typedef EFI_STATUS (EFIAPI *EFI_SET_TIMER) (
  IN EFI_EVENT       Event,
  IN EFI_TIMER_DELAY Type,
  IN UINT64          TriggerTime
  );

typedef EFI_STATUS (EFIAPI *EFI_CLOSE_EVENT) (
  IN EFI_EVENT Event
  );

typedef VOID (EFIAPI *EFI_COPY_MEM) (
  IN VOID       *Destination,
  IN CONST VOID *Source,
  IN UINTN      Length
  );

typedef EFI_STATUS (EFIAPI *EFI_CALCULATE_CRC32) (
  IN  VOID   *Data,
  IN  UINTN  DataSize,
  OUT UINT32 *Crc32
  );

typedef struct {
  EFI_HANDLE_PROTOCOL  HandleProtocol;
  EFI_LOCATE_PROTOCOL  LocateProtocol;
  EFI_CREATE_EVENT     CreateEvent;
  EFI_SET_TIMER        SetTimer;
  EFI_CLOSE_EVENT      CloseEvent;
  EFI_COPY_MEM         CopyMem;
  EFI_CALCULATE_CRC32  CalculateCrc32;
} EFI_BOOT_SERVICES;

typedef struct {
  EFI_HANDLE                       ConsoleOutHandle;
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL  *ConOut;
} EFI_SYSTEM_TABLE;

typedef struct {
  UINT32 Reserved;
} EFI_RUNTIME_SERVICES;

extern EFI_BOOT_SERVICES    *gBS;
extern EFI_SYSTEM_TABLE     *gST;
extern EFI_RUNTIME_SERVICES *gRT;

#endif /* _SIM_UEFI_H_ */
