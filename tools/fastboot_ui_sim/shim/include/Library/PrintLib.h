#ifndef _SIM_PRINT_LIB_H_
#define _SIM_PRINT_LIB_H_

#include <Uefi.h>

UINTN AsciiSPrint (
  OUT CHAR8       *StartOfBuffer,
  IN  UINTN       BufferSize,
  IN  CONST CHAR8 *FormatString,
  ...
  );

UINTN SimAsciiVSPrint (
  OUT CHAR8       *StartOfBuffer,
  IN  UINTN       BufferSize,
  IN  CONST CHAR8 *FormatString,
  IN  va_list     Marker
  );

#endif /* _SIM_PRINT_LIB_H_ */
