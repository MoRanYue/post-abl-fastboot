#ifndef _SIM_HII_FONT_H_
#define _SIM_HII_FONT_H_

#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>

typedef UINT32 EFI_HII_OUT_FLAGS;
typedef UINT32 EFI_HII_FONT_STYLE;
typedef UINT32 EFI_FONT_INFO_MASK;

#define EFI_HII_DIRECT_TO_SCREEN  0x00000004U
#define EFI_FONT_INFO_ANY_SIZE    0x00000002U
#define EFI_FONT_INFO_ANY_STYLE   0x00000004U

typedef struct {
  EFI_HII_FONT_STYLE FontStyle;
  UINT16             FontSize;
  CHAR16             FontName[1];
} EFI_FONT_INFO;

typedef struct _EFI_FONT_DISPLAY_INFO {
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL ForegroundColor;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL BackgroundColor;
  EFI_FONT_INFO_MASK            FontInfoMask;
  EFI_FONT_INFO                 FontInfo;
} EFI_FONT_DISPLAY_INFO;

typedef struct _EFI_IMAGE_OUTPUT {
  UINT16 Width;
  UINT16 Height;
  union {
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Bitmap;
    EFI_GRAPHICS_OUTPUT_PROTOCOL  *Screen;
  } Image;
} EFI_IMAGE_OUTPUT;

typedef struct _EFI_HII_FONT_PROTOCOL EFI_HII_FONT_PROTOCOL;

typedef EFI_STATUS (EFIAPI *EFI_HII_STRING_TO_IMAGE) (
  IN  CONST EFI_HII_FONT_PROTOCOL *This,
  IN  EFI_HII_OUT_FLAGS           Flags,
  IN  CONST CHAR16                *String,
  IN  CONST EFI_FONT_DISPLAY_INFO *StringInfo OPTIONAL,
  IN  OUT EFI_IMAGE_OUTPUT        **Blt,
  IN  UINTN                       BltX,
  IN  UINTN                       BltY,
  OUT VOID                        **RowInfoArray OPTIONAL,
  OUT UINTN                       *RowInfoArraySize OPTIONAL,
  OUT UINTN                       *ColumnInfoArray OPTIONAL
  );

typedef EFI_STATUS (EFIAPI *EFI_HII_GET_GLYPH) (
  IN  CONST EFI_HII_FONT_PROTOCOL *This,
  IN  CHAR16                      Char,
  IN  CONST EFI_FONT_DISPLAY_INFO *StringInfo,
  OUT EFI_IMAGE_OUTPUT            **Blt,
  OUT UINTN                       *Baseline OPTIONAL
  );

struct _EFI_HII_FONT_PROTOCOL {
  EFI_HII_STRING_TO_IMAGE StringToImage;
  VOID                    *StringIdToImage;
  EFI_HII_GET_GLYPH       GetGlyph;
  VOID                    *GetFontInfo;
};

extern EFI_GUID gEfiHiiFontProtocolGuid;

#endif /* _SIM_HII_FONT_H_ */
