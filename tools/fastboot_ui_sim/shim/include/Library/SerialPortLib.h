#ifndef _SIM_SERIAL_PORT_LIB_H_
#define _SIM_SERIAL_PORT_LIB_H_

#include <Uefi.h>

typedef enum {
  DefaultParity,
  NoParity
} EFI_PARITY_TYPE;

typedef enum {
  DefaultStopBits,
  OneStopBit
} EFI_STOP_BITS_TYPE;

RETURN_STATUS EFIAPI SerialPortInitialize (VOID);
UINTN         EFIAPI SerialPortWrite (IN UINT8 *Buffer, IN UINTN NumberOfBytes);
UINTN         EFIAPI SerialPortRead (OUT UINT8 *Buffer, IN UINTN NumberOfBytes);
BOOLEAN       EFIAPI SerialPortPoll (VOID);
UINTN         SerialPortFlush (VOID);

#endif /* _SIM_SERIAL_PORT_LIB_H_ */
