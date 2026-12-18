#ifndef _SIM_BASE_LIB_H_
#define _SIM_BASE_LIB_H_

#include <Uefi.h>

UINTN  StrSize (IN CONST CHAR16 *String);
UINTN  StrLen (IN CONST CHAR16 *String);
INTN   StrCmp (IN CONST CHAR16 *FirstString, IN CONST CHAR16 *SecondString);
INTN   StrnCmp (IN CONST CHAR16 *FirstString, IN CONST CHAR16 *SecondString, IN UINTN Length);
RETURN_STATUS StrnCpyS (OUT CHAR16 *Destination, IN UINTN DestMax, IN CONST CHAR16 *Source, IN UINTN Length);

UINTN  AsciiStrLen (IN CONST CHAR8 *String);
UINTN  AsciiStrnLenS (IN CONST CHAR8 *String, IN UINTN MaxSize);
INTN   AsciiStrCmp (IN CONST CHAR8 *FirstString, IN CONST CHAR8 *SecondString);
INTN   AsciiStriCmp (IN CONST CHAR8 *FirstString, IN CONST CHAR8 *SecondString);
RETURN_STATUS AsciiStrCpyS (OUT CHAR8 *Destination, IN UINTN DestMax, IN CONST CHAR8 *Source);
RETURN_STATUS AsciiStrnCpyS (OUT CHAR8 *Destination, IN UINTN DestMax, IN CONST CHAR8 *Source, IN UINTN Length);
RETURN_STATUS AsciiStrCatS (IN OUT CHAR8 *Destination, IN UINTN DestMax, IN CONST CHAR8 *Source);
CHAR8 *AsciiStrStr (IN CONST CHAR8 *String, IN CONST CHAR8 *SearchString);
RETURN_STATUS UnicodeStrToAsciiStrS (IN CONST CHAR16 *Source, OUT CHAR8 *Destination, IN UINTN DestMax);

UINT64 DivU64x64Remainder (IN UINT64 Dividend, IN UINT64 Divisor, OUT UINT64 *Remainder OPTIONAL);
UINT64 DivU64x32 (IN UINT64 Dividend, IN UINT32 Divisor);
UINT64 MultU64x64 (IN UINT64 Multiplicand, IN UINT64 Multiplier);

#endif /* _SIM_BASE_LIB_H_ */
