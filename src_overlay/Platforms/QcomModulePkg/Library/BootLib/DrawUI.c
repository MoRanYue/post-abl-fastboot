/* Copyright (c) 2016-2019, The Linux Foundation. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *   * Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 *   * Redistributions in binary form must reproduce the above
 *     copyright notice, this list of conditions and the following
 *     disclaimer in the documentation and/or other materials provided
 *     with the distribution.
 *   * Neither the name of The Linux Foundation nor the names of its
 *     contributors may be used to endorse or promote products derived
 *     from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
 * OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
 * IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * Changes from Qualcomm Innovation Center are provided under the following license:
 *
 * Copyright (c) 2022 Qualcomm Innovation Center, Inc. All rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted (subject to the limitations in the
 *  disclaimer below) provided that the following conditions are met:
 *
 *      * Redistributions of source code must retain the above copyright
 *        notice, this list of conditions and the following disclaimer.
 *
 *      * Redistributions in binary form must reproduce the above
 *        copyright notice, this list of conditions and the following
 *        disclaimer in the documentation and/or other materials provided
 *        with the distribution.
 *
 *      * Neither the name of Qualcomm Innovation Center, Inc. nor the names of its
 *        contributors may be used to endorse or promote products derived
 *        from this software without specific prior written permission.
 *
 *  NO EXPRESS OR IMPLIED LICENSES TO ANY PARTY'S PATENT RIGHTS ARE
 *  GRANTED BY THIS LICENSE. THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT
 *  HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED
 *   WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 *  MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 *  IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
 *  ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 *  DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
 *  GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER
 *  IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 *  OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
 *  IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/Debug.h>
#include <Library/DrawUI.h>
#include <Library/Fonts.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PablI18n.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UpdateDeviceTree.h>
#include <Protocol/GraphicsOutput.h>
#include <Uefi.h>
#include <Protocol/HiiFont.h>

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL *GraphicsOutputProtocol;
STATIC EFI_GRAPHICS_OUTPUT_BLT_PIXEL *LogoBlt;
STATIC EFI_GRAPHICS_OUTPUT_BLT_PIXEL *LogoBandBlt;
STATIC UINT32 LogoBandY;
STATIC UINT32 LogoBandHeight;
STATIC EFI_HII_FONT_PROTOCOL *gHiiFont = NULL;

STATIC CHAR16 *mFactorName[] = {
        [1] = (CHAR16 *)L"",        [2] = (CHAR16 *)SYSFONT_2x,
        [3] = (CHAR16 *)SYSFONT_3x, [4] = (CHAR16 *)SYSFONT_4x,
        [5] = (CHAR16 *)SYSFONT_5x, [6] = (CHAR16 *)SYSFONT_6x,
        [7] = (CHAR16 *)SYSFONT_7x, [8] = (CHAR16 *)SYSFONT_8x,
};

STATIC EFI_GRAPHICS_OUTPUT_BLT_PIXEL mColors[] = {
        [BGR_WHITE] = {0xff, 0xff, 0xff, 0x00},
        [BGR_BLACK] = {0x00, 0x00, 0x00, 0x00},
        [BGR_ORANGE] = {0x00, 0xa5, 0xff, 0x00},
        [BGR_YELLOW] = {0x00, 0xff, 0xff, 0x00},
        [BGR_RED] = {0x00, 0x00, 0x98, 0x00},
        [BGR_GREEN] = {0x00, 0xff, 0x00, 0x00},
        [BGR_BLUE] = {0xff, 0x00, 0x00, 0x00},
        [BGR_CYAN] = {0xff, 0xff, 0x00, 0x00},
        [BGR_SILVER] = {0xc0, 0xc0, 0xc0, 0x00},
        [BGR_LIGHTBLUE] = {0xff, 0xbf, 0x4f, 0x00},
};

STATIC EFI_STATUS
EnsureGraphicsOutput (VOID)
{
  EFI_HANDLE ConsoleHandle = (EFI_HANDLE)NULL;

  if (GraphicsOutputProtocol != NULL) {
    return EFI_SUCCESS;
  }

  gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL,
                       (VOID **)&GraphicsOutputProtocol);
  if (GraphicsOutputProtocol == NULL) {
    ConsoleHandle = gST->ConsoleOutHandle;
    if (ConsoleHandle != NULL) {
      gBS->HandleProtocol (ConsoleHandle, &gEfiGraphicsOutputProtocolGuid,
                           (VOID **)&GraphicsOutputProtocol);
    }
  }
  if (GraphicsOutputProtocol == NULL) {
    DEBUG ((EFI_D_ERROR, "Failed to get the graphics output protocol.\n"));
    return EFI_NOT_FOUND;
  }
  return EFI_SUCCESS;
}

STATIC UINT32 GetResolutionWidth (VOID)
{
  STATIC UINT32 Width;

  if (Width)
    return Width;

  if (EFI_ERROR (EnsureGraphicsOutput ())) {
    return 0;
  }

  Width = GraphicsOutputProtocol->Mode->Info->HorizontalResolution;
  if (!Width)
    DEBUG ((EFI_D_ERROR, "Failed to get the width of the screen.\n"));

  return Width;
}

STATIC UINT32 GetResolutionHeight (VOID)
{
  STATIC UINT32 Height;

  if (Height)
    return Height;

  if (EFI_ERROR (EnsureGraphicsOutput ())) {
    return 0;
  }

  Height = GraphicsOutputProtocol->Mode->Info->VerticalResolution;
  if (!Height)
    DEBUG ((EFI_D_ERROR, "Failed to get the height of the screen.\n"));

  return Height;
}

STATIC VOID FreeBootLogoBand (VOID)
{
  if (LogoBandBlt != NULL) {
    FreePool (LogoBandBlt);
    LogoBandBlt = NULL;
  }
  LogoBandY = 0U;
  LogoBandHeight = 0U;
}

STATIC VOID RestoreBootLogoBand (VOID)
{
  EFI_STATUS Status;
  UINT32 Width;
  UINT32 Height;

  if ((LogoBandBlt == NULL) || (LogoBandHeight == 0U)) {
    return;
  }

  Width = GetResolutionWidth ();
  Height = GetResolutionHeight ();
  if (!Width || !Height || (LogoBandY >= Height)) {
    FreeBootLogoBand ();
    return;
  }

  Status = GraphicsOutputProtocol->Blt (
      GraphicsOutputProtocol, LogoBandBlt, EfiBltBufferToVideo, 0, 0, 0,
      LogoBandY, Width, LogoBandHeight,
      Width * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if (EFI_ERROR (Status)) {
    FreeBootLogoBand ();
  }
}

STATIC EFI_STATUS BackUpBootLogoBand (IN UINT32 BandY, IN UINT32 BandHeight)
{
  EFI_STATUS Status;
  UINT32 Width;
  UINT32 Height;
  UINT64 BufferSize;

  if (LogoBlt != NULL) {
    return EFI_SUCCESS;
  }
  if (LogoBandBlt != NULL) {
    if ((BandY >= LogoBandY) && (BandHeight <= LogoBandHeight) &&
        ((BandY - LogoBandY) <= (LogoBandHeight - BandHeight))) {
      return EFI_SUCCESS;
    }
    return BackUpBootLogoBltBuffer ();
  }

  Width = GetResolutionWidth ();
  Height = GetResolutionHeight ();
  if (!Width || !Height || (BandY >= Height) || (BandHeight == 0U)) {
    return EFI_UNSUPPORTED;
  }
  if (BandHeight > (Height - BandY)) {
    BandHeight = Height - BandY;
  }

  if (BandHeight > DivU64x64Remainder ((UINTN)~0, Width, NULL)) {
    return EFI_UNSUPPORTED;
  }
  BufferSize = MultU64x64 (Width, BandHeight);
  if (BufferSize >
      DivU64x32 ((UINTN)~0, sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL))) {
    return EFI_UNSUPPORTED;
  }

  LogoBandBlt = AllocatePool ((UINTN)BufferSize *
                              sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if (LogoBandBlt == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = GraphicsOutputProtocol->Blt (
      GraphicsOutputProtocol, LogoBandBlt, EfiBltVideoToBltBuffer, 0, BandY, 0,
      0, Width, BandHeight, Width * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if (EFI_ERROR (Status)) {
    FreeBootLogoBand ();
    return Status;
  }

  LogoBandY = BandY;
  LogoBandHeight = BandHeight;
  return EFI_SUCCESS;
}

EFI_STATUS BackUpBootLogoBltBuffer (VOID)
{
  EFI_STATUS Status;
  UINT32 Width;
  UINT32 Height;
  UINT64 BufferSize;

  /* Return directly if it's already backed up the boot logo blt buffer */
  if (LogoBlt)
    return EFI_SUCCESS;

  if (LogoBandBlt != NULL) {
    RestoreBootLogoBand ();
    FreeBootLogoBand ();
  }

  Width = GetResolutionWidth ();
  Height = GetResolutionHeight ();
  if (!Width || !Height) {
    DEBUG ((EFI_D_ERROR, "Failed to get width or height\n"));
    return EFI_UNSUPPORTED;
  }

  /* Ensure the Height * Width doesn't overflow */
  if (Height > DivU64x64Remainder ((UINTN)~0, Width, NULL)) {
    DEBUG ((EFI_D_ERROR, "Height * Width overflow\n"));
    return EFI_UNSUPPORTED;
  }
  BufferSize = MultU64x64 (Width, Height);

  /* Ensure the BufferSize * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL) doesn't
   * overflow */
  if (BufferSize >
      DivU64x32 ((UINTN)~0, sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL))) {
    DEBUG ((EFI_D_ERROR,
            "BufferSize * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL) overflow\n"));
    return EFI_UNSUPPORTED;
  }

  LogoBlt = AllocatePool ((UINTN)BufferSize *
                          sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if (LogoBlt == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = GraphicsOutputProtocol->Blt (
      GraphicsOutputProtocol, LogoBlt, EfiBltVideoToBltBuffer, 0, 0, 0, 0,
      Width, Height, Width * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));

  if (Status != EFI_SUCCESS) {
    FreePool (LogoBlt);
    LogoBlt = NULL;
  }

  return Status;
}

// This function would restore the boot logo if the display on the screen is
// changed.
VOID RestoreBootLogoBitBuffer (VOID)
{
  EFI_STATUS Status;
  UINT32 Width;
  UINT32 Height;

  /* Return directly if the boot logo bit buffer is null */
  if (!LogoBlt) {
    if (LogoBandBlt != NULL) {
      RestoreBootLogoBand ();
    }
    return;
  }

  Width = GetResolutionWidth ();
  Height = GetResolutionHeight ();
  if (!Width || !Height) {
    DEBUG ((EFI_D_ERROR, "Failed to get width or height\n"));
    return;
  }

  /* Ensure the Height * Width doesn't overflow */
  if (Height > DivU64x64Remainder ((UINTN)~0, Width, NULL)) {
    DEBUG ((EFI_D_ERROR, "Height * Width overflow\n"));
    return;
  }

  Status = GraphicsOutputProtocol->Blt (
      GraphicsOutputProtocol, LogoBlt, EfiBltBufferToVideo, 0, 0, 0, 0, Width,
      Height, Width * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));

  if (Status != EFI_SUCCESS) {
    FreePool (LogoBlt);
    LogoBlt = NULL;
  }
}

VOID FreeBootLogoBltBuffer (VOID)
{
  if (LogoBlt) {
    FreePool (LogoBlt);
    LogoBlt = NULL;
  }
  FreeBootLogoBand ();
}

STATIC UINT32 GetDisplayMode (VOID)
{
  if (GetResolutionWidth () < GetResolutionHeight ()) {
    return PORTRAIT_MODE;
  }

  return HORIZONTAL_MODE;
}

STATIC EFI_STATUS
EnsureHiiFont (VOID)
{
  if (gHiiFont != NULL) {
    return EFI_SUCCESS;
  }
  return gBS->LocateProtocol (&gEfiHiiFontProtocolGuid, NULL,
                              (VOID **)&gHiiFont);
}

STATIC VOID
GetBaseGlyphMetrics (OUT UINT32 *OutWidth, OUT UINT32 *OutHeight)
{
  STATIC BOOLEAN Cached = FALSE;
  STATIC UINT32 BaseW = EFI_GLYPH_WIDTH;
  STATIC UINT32 BaseH = EFI_GLYPH_HEIGHT;

  if (!Cached && !EFI_ERROR (EnsureHiiFont ())) {
    EFI_IMAGE_OUTPUT *Blt = NULL;
    EFI_STATUS Status = gHiiFont->GetGlyph (gHiiFont, L'a', NULL, &Blt, NULL);
    if (!EFI_ERROR (Status) && (Blt != NULL)) {
      if (Blt->Width > 0) {
        BaseW = Blt->Width;
      }
      if (Blt->Height > 0) {
        BaseH = Blt->Height;
      }
      if (Blt->Image.Bitmap != NULL) {
        FreePool (Blt->Image.Bitmap);
      }
      FreePool (Blt);
      Cached = TRUE;
    }
  }

  if (OutWidth != NULL) {
    *OutWidth = BaseW;
  }
  if (OutHeight != NULL) {
    *OutHeight = BaseH;
  }
}

/* Get max row */
STATIC UINT32 GetMaxRow (VOID)
{
  UINT32 FontBaseHeight = EFI_GLYPH_HEIGHT;

  if (EFI_ERROR (EnsureHiiFont ())) {
    return 0;
  }
  GetBaseGlyphMetrics (NULL, &FontBaseHeight);
  return GetResolutionHeight () / FontBaseHeight;
}

/* Get Max font count per row */
STATIC UINT32 GetMaxFontCount (VOID)
{
  UINT32 FontBaseWidth = EFI_GLYPH_WIDTH;

  if (EFI_ERROR (EnsureHiiFont ())) {
    return 0;
  }
  GetBaseGlyphMetrics (&FontBaseWidth, NULL);
  return GetResolutionWidth () / FontBaseWidth;
}

/**
  Get Font's scale factor
  @param[in] ScaleFactorType The type of the scale factor.
  @retval    ScaleFactor     Get the suitable scale factor base on the
                             scale factor's type.
 **/
STATIC UINT32
GetFontScaleFactor (UINT32 ScaleFactorType)
{
  UINT32 NumPerRow = 0;
  UINT32 ScaleFactor = 0;
  UINT32 ScaleFactor1 = 0;
  UINT32 ScaleFactor2 = 0;
  UINT32 MaxRow = 0;

  NumPerRow = CHAR_NUM_PERROW_POR;
  MaxRow = MAX_ROW_FOR_POR;
  if (GetDisplayMode () == HORIZONTAL_MODE) {
    NumPerRow = CHAR_NUM_PERROW_HOR;
    MaxRow = MAX_ROW_FOR_HOR;
  }
  ScaleFactor1 = GetMaxFontCount () / NumPerRow;
  ScaleFactor2 = GetMaxRow () / MaxRow;

  ScaleFactor = ScaleFactor1 > ScaleFactor2 ? ScaleFactor2 : ScaleFactor1;
  if (ScaleFactor < 2) {
    ScaleFactor = 1;
  } else if (ScaleFactor > ((ARRAY_SIZE (mFactorName) - 1) / MAX_FACTORTYPE)) {
    ScaleFactor = (ARRAY_SIZE (mFactorName) - 1) / MAX_FACTORTYPE;
  }

  return ScaleFactor * ScaleFactorType;
}

STATIC CHAR16 *
GetFontNameForScale (UINT32 ScaleFactor)
{
  if ((ScaleFactor >= 1U) && (ScaleFactor <= (ARRAY_SIZE (mFactorName) - 1U))) {
    return mFactorName[ScaleFactor];
  }
  return (CHAR16 *)SYSFONT_3x;
}

STATIC VOID
SetBltBuffer (EFI_IMAGE_OUTPUT *BltBuffer)
{
  BltBuffer->Width = (UINT16)GetResolutionWidth ();
  BltBuffer->Height = (UINT16)GetResolutionHeight ();
  BltBuffer->Image.Screen = GraphicsOutputProtocol;
}

STATIC VOID
SetDisplayInfoWithScale (UINT32 FgColor,
                         UINT32 BgColor,
                         UINT32 ScaleFactor,
                         EFI_FONT_DISPLAY_INFO *FontDisplayInfo)
{
  CHAR16 *FontName = GetFontNameForScale (ScaleFactor);

  FontDisplayInfo->ForegroundColor.Blue = mColors[FgColor].Blue;
  FontDisplayInfo->ForegroundColor.Green = mColors[FgColor].Green;
  FontDisplayInfo->ForegroundColor.Red = mColors[FgColor].Red;
  FontDisplayInfo->ForegroundColor.Reserved = 0x00;

  FontDisplayInfo->BackgroundColor.Blue = mColors[BgColor].Blue;
  FontDisplayInfo->BackgroundColor.Green = mColors[BgColor].Green;
  FontDisplayInfo->BackgroundColor.Red = mColors[BgColor].Red;
  FontDisplayInfo->BackgroundColor.Reserved = 0x00;

  FontDisplayInfo->FontInfoMask =
      EFI_FONT_INFO_ANY_SIZE | EFI_FONT_INFO_ANY_STYLE;
  gBS->CopyMem (&FontDisplayInfo->FontInfo.FontName, FontName, StrSize (FontName));
}

STATIC BOOLEAN
DecodeUtf8Next (IN  CONST CHAR8 *Str,
                IN OUT UINTN    *BytePos,
                IN  UINTN        ByteLen,
                OUT UINT32      *OutCp)
{
  UINTN Pos;
  UINT8 B0;

  if ((Str == NULL) || (BytePos == NULL) || (OutCp == NULL) ||
      (*BytePos >= ByteLen)) {
    return FALSE;
  }

  Pos = *BytePos;
  B0 = (UINT8)Str[Pos];
  if (B0 < 0x80U) {
    *OutCp = B0;
    *BytePos = Pos + 1U;
    return TRUE;
  }

  if ((B0 & 0xE0U) == 0xC0U) {
    if ((Pos + 1U) < ByteLen) {
      UINT8 B1 = (UINT8)Str[Pos + 1U];
      if ((B1 & 0xC0U) == 0x80U) {
        UINT32 Cp = ((UINT32)(B0 & 0x1FU) << 6U) | (UINT32)(B1 & 0x3FU);
        if (Cp >= 0x80U) {
          *OutCp = Cp;
          *BytePos = Pos + 2U;
          return TRUE;
        }
      }
    }
  } else if ((B0 & 0xF0U) == 0xE0U) {
    if ((Pos + 2U) < ByteLen) {
      UINT8 B1 = (UINT8)Str[Pos + 1U];
      UINT8 B2 = (UINT8)Str[Pos + 2U];
      if (((B1 & 0xC0U) == 0x80U) && ((B2 & 0xC0U) == 0x80U)) {
        UINT32 Cp = ((UINT32)(B0 & 0x0FU) << 12U) |
                    ((UINT32)(B1 & 0x3FU) << 6U) |
                    (UINT32)(B2 & 0x3FU);
        if ((Cp >= 0x800U) && ((Cp < 0xD800U) || (Cp > 0xDFFFU))) {
          *OutCp = Cp;
          *BytePos = Pos + 3U;
          return TRUE;
        }
      }
    }
  } else if ((B0 & 0xF8U) == 0xF0U) {
    if ((Pos + 3U) < ByteLen) {
      UINT8 B1 = (UINT8)Str[Pos + 1U];
      UINT8 B2 = (UINT8)Str[Pos + 2U];
      UINT8 B3 = (UINT8)Str[Pos + 3U];
      if (((B1 & 0xC0U) == 0x80U) &&
          ((B2 & 0xC0U) == 0x80U) &&
          ((B3 & 0xC0U) == 0x80U)) {
        UINT32 Cp = ((UINT32)(B0 & 0x07U) << 18U) |
                    ((UINT32)(B1 & 0x3FU) << 12U) |
                    ((UINT32)(B2 & 0x3FU) << 6U) |
                    (UINT32)(B3 & 0x3FU);
        if ((Cp >= 0x10000U) && (Cp <= 0x10FFFFU)) {
          *OutCp = Cp;
          *BytePos = Pos + 4U;
          return TRUE;
        }
      }
    }
  }

  *OutCp = 0xFFFD;
  *BytePos = Pos + 1U;
  return TRUE;
}

STATIC VOID
RenderCjkGlyph24ToCell (IN UINT32 CodePoint,
                        IN UINT32 PosX,
                        IN UINT32 PosY,
                        IN UINT32 CellW,
                        IN UINT32 CellH,
                        IN UINT32 ScreenW,
                        IN UINT32 ScreenH,
                        IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL FgPixel,
                        IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL BgPixel,
                        IN OUT EFI_GRAPHICS_OUTPUT_BLT_PIXEL *CellBuf)
{
  UINT32 DrawW;
  UINT32 DrawH;
  UINT32 GlyphBox;
  UINT32 PadX;
  UINT32 PadY;
  UINT32 dx;
  UINT32 dy;
  UINTN TotalPixels;
  CONST UINT8 *Bits;

  if ((CellBuf == NULL) || (PosX >= ScreenW) || (PosY >= ScreenH) ||
      (CellW == 0U) || (CellH == 0U)) {
    return;
  }

  DrawW = ((PosX + CellW) <= ScreenW) ? CellW : (ScreenW - PosX);
  DrawH = ((PosY + CellH) <= ScreenH) ? CellH : (ScreenH - PosY);
  if ((DrawW == 0U) || (DrawH == 0U)) {
    return;
  }

  TotalPixels = (UINTN)CellW * (UINTN)CellH;
  for (dx = 0U; dx < TotalPixels; dx++) {
    CellBuf[dx] = BgPixel;
  }

  GlyphBox = (CellW < CellH) ? CellW : CellH;
  PadX = (CellW - GlyphBox) / 2U;
  PadY = (CellH - GlyphBox) / 2U;

  Bits = PablFont24LookupGlyph (CodePoint);
  if (Bits != NULL) {
    for (dy = 0U; dy < GlyphBox; dy++) {
      UINT32 sy = (dy * PABL_FONT24_DIM) / GlyphBox;
      CONST UINT8 *RowPtr = Bits + (sy * 3U);
      EFI_GRAPHICS_OUTPUT_BLT_PIXEL *DstRow = CellBuf + (PadY + dy) * CellW + PadX;
      for (dx = 0U; dx < GlyphBox; dx++) {
        UINT32 sx = (dx * PABL_FONT24_DIM) / GlyphBox;
        if ((RowPtr[sx >> 3U] & (0x80U >> (sx & 7U))) != 0U) {
          DstRow[dx] = FgPixel;
        }
      }
    }
  } else {
    /* Fallback hollow box if a glyph is ever missing */
    UINT32 Border = (GlyphBox >= 16U) ? 2U : 1U;
    for (dy = 0U; dy < GlyphBox; dy++) {
      EFI_GRAPHICS_OUTPUT_BLT_PIXEL *DstRow = CellBuf + (PadY + dy) * CellW + PadX;
      for (dx = 0U; dx < GlyphBox; dx++) {
        if ((dy < Border) || (dy >= (GlyphBox - Border)) ||
            (dx < Border) || (dx >= (GlyphBox - Border))) {
          DstRow[dx] = FgPixel;
        }
      }
    }
  }

  GraphicsOutputProtocol->Blt (
      GraphicsOutputProtocol,
      CellBuf,
      EfiBltBufferToVideo,
      0,
      0,
      PosX,
      PosY,
      DrawW,
      DrawH,
      CellW * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
}

STATIC VOID
FlushAsciiRun (IN EFI_IMAGE_OUTPUT *BltBuffer,
               IN EFI_FONT_DISPLAY_INFO *FontDisplayInfo,
               IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL FgPixel,
               IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL BgPixel,
               IN CHAR16 *RunBuf,
               IN UINTN RunLen,
               IN UINT32 PosX,
               IN UINT32 PosY)
{
  if ((RunLen == 0U) || (RunBuf == NULL)) {
    return;
  }

  RunBuf[RunLen] = L'\0';
  FontDisplayInfo->ForegroundColor = FgPixel;
  FontDisplayInfo->BackgroundColor = BgPixel;
  gHiiFont->StringToImage (
      gHiiFont,
      EFI_HII_DIRECT_TO_SCREEN,
      RunBuf,
      FontDisplayInfo,
      &BltBuffer,
      PosX,
      PosY,
      NULL,
      NULL,
      NULL);
}

#define MAX_MENU_COLOR_SPANS 8

typedef struct {
  UINTN StartCp;
  UINTN CpLen;
  UINT32 StartRgb;
  UINT32 EndRgb;
} RESOLVED_MENU_COLOR_SPAN;

typedef struct {
  UINTN StartCp;
  UINTN EndCp;
  UINT32 Cols;
} RENDER_LINE_SPAN;

STATIC BOOLEAN
ColorsEqual (IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL A,
             IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL B)
{
  return (A.Red == B.Red) && (A.Green == B.Green) && (A.Blue == B.Blue);
}

STATIC EFI_STATUS
RenderUtf8Line (IN EFI_IMAGE_OUTPUT *BltBuffer,
                IN EFI_FONT_DISPLAY_INFO *FontDisplayInfo,
                IN CONST UINT32 *CodePoints,
                IN UINTN StartCp,
                IN UINTN EndCp,
                IN UINT32 StartX,
                IN UINT32 RowY,
                IN UINT32 HalfW,
                IN UINT32 FullW,
                IN UINT32 LineH,
                IN UINT32 ScreenW,
                IN UINT32 ScreenH,
                IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL DefaultFg,
                IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL BgPixel,
                IN CONST RESOLVED_MENU_COLOR_SPAN *Resolved,
                IN UINTN ResolvedCount,
                IN OUT CHAR16 *RunBuf,
                IN OUT EFI_GRAPHICS_OUTPUT_BLT_PIXEL *CellBuf)
{
  UINTN CpIdx;
  UINT32 CurX = StartX;
  UINTN RunLen = 0U;
  UINT32 RunStartX = StartX;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL RunFg = DefaultFg;

  for (CpIdx = StartCp; CpIdx < EndCp; CpIdx++) {
    UINT32 Cp = CodePoints[CpIdx];
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL CharFg = DefaultFg;
    UINTN SpanIdx;

    if ((Cp == '\r') || (Cp == '\n')) {
      continue;
    }

    for (SpanIdx = 0U; SpanIdx < ResolvedCount; SpanIdx++) {
      if ((CpIdx >= Resolved[SpanIdx].StartCp) &&
          (CpIdx < (Resolved[SpanIdx].StartCp + Resolved[SpanIdx].CpLen))) {
        UINTN StartR = (Resolved[SpanIdx].StartRgb >> 16) & 0xFFU;
        UINTN StartG = (Resolved[SpanIdx].StartRgb >> 8) & 0xFFU;
        UINTN StartB = Resolved[SpanIdx].StartRgb & 0xFFU;
        UINTN EndR = (Resolved[SpanIdx].EndRgb >> 16) & 0xFFU;
        UINTN EndG = (Resolved[SpanIdx].EndRgb >> 8) & 0xFFU;
        UINTN EndB = Resolved[SpanIdx].EndRgb & 0xFFU;
        UINTN Denom = (Resolved[SpanIdx].CpLen > 1U) ? (Resolved[SpanIdx].CpLen - 1U) : 1U;
        UINTN Step = CpIdx - Resolved[SpanIdx].StartCp;

        CharFg.Red = (UINT8)((StartR * (Denom - Step) + EndR * Step + (Denom / 2U)) / Denom);
        CharFg.Green = (UINT8)((StartG * (Denom - Step) + EndG * Step + (Denom / 2U)) / Denom);
        CharFg.Blue = (UINT8)((StartB * (Denom - Step) + EndB * Step + (Denom / 2U)) / Denom);
        CharFg.Reserved = 0x00;
        break;
      }
    }

    if (Cp < 0x80U) {
      if ((RunLen > 0U) && !ColorsEqual (RunFg, CharFg)) {
        FlushAsciiRun (BltBuffer, FontDisplayInfo, RunFg, BgPixel,
                       RunBuf, RunLen, RunStartX, RowY);
        RunLen = 0U;
      }
      if (RunLen == 0U) {
        RunStartX = CurX;
        RunFg = CharFg;
      }
      RunBuf[RunLen++] = (CHAR16)Cp;
      CurX += HalfW;
    } else {
      if (RunLen > 0U) {
        FlushAsciiRun (BltBuffer, FontDisplayInfo, RunFg, BgPixel,
                       RunBuf, RunLen, RunStartX, RowY);
        RunLen = 0U;
      }
      if (CurX < ScreenW) {
        RenderCjkGlyph24ToCell (Cp, CurX, RowY, FullW, LineH,
                                ScreenW, ScreenH, CharFg, BgPixel, CellBuf);
      }
      CurX += FullW;
    }
  }

  if (RunLen > 0U) {
    FlushAsciiRun (BltBuffer, FontDisplayInfo, RunFg, BgPixel,
                   RunBuf, RunLen, RunStartX, RowY);
  }

  return EFI_SUCCESS;
}

/**
  Draw menu on the screen with optional per-character RGB color spans
  @param[in] TargetMenu      The message info.
  @param[in] Spans           Optional array of substring color spans.
  @param[in] SpanCount       Number of entries in Spans.
  @param[in, out] pHeight    The Pointer for increased height.
  @retval EFI_SUCCESS        The entry point is executed successfully.
  @retval other              Some error occurs when executing this entry point.
**/
STATIC EFI_STATUS
DrawMenuInternal (MENU_MSG_INFO *TargetMenu,
                  CONST MENU_COLOR_SPAN *Spans,
                  UINTN SpanCount,
                  UINT32 *pHeight)
{
  EFI_STATUS Status = EFI_SUCCESS;
  EFI_FONT_DISPLAY_INFO *FontDisplayInfo = NULL;
  EFI_IMAGE_OUTPUT *BltBuffer = NULL;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL *CellBuf = NULL;
  UINT32 *CodePoints = NULL;
  UINTN *CpByteStart = NULL;
  RENDER_LINE_SPAN *Lines = NULL;
  CHAR16 *RunBuf = NULL;
  UINT32 Height = GetResolutionHeight ();
  UINT32 Width = GetResolutionWidth ();
  UINT32 BaseW = EFI_GLYPH_WIDTH;
  UINT32 BaseH = EFI_GLYPH_HEIGHT;
  UINT32 ScaleFactor;
  UINT32 HalfW;
  UINT32 FullW;
  UINT32 LineH;
  UINT32 MaxCols;
  UINTN MsgByteLen = 0U;
  UINTN CpCount = 0U;
  UINTN BytePos = 0U;
  UINTN RowCount = 0U;
  UINTN LineStart = 0U;
  UINT32 LineCols = 0U;
  BOOLEAN JustCommittedNewline = FALSE;
  RESOLVED_MENU_COLOR_SPAN Resolved[MAX_MENU_COLOR_SPANS];
  UINTN ResolvedCount = 0U;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL DefaultFg;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL BgPixel;
  UINTN i;

  if ((TargetMenu == NULL) || !Height || !Width) {
    return EFI_OUT_OF_RESOURCES;
  }

  if ((TargetMenu->FgColor >= ARRAY_SIZE (mColors)) ||
      (TargetMenu->BgColor >= ARRAY_SIZE (mColors))) {
    return EFI_INVALID_PARAMETER;
  }

  if (TargetMenu->Location >= Height) {
    DEBUG ((EFI_D_ERROR, "Error: Check the CHAR_NUM_PERROW: Y-axis(%d)"
                         " is larger than Y-max(%d)\n",
            TargetMenu->Location, Height));
    return EFI_ABORTED;
  }

  Status = EnsureGraphicsOutput ();
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = EnsureHiiFont ();
  if (EFI_ERROR (Status)) {
    return Status;
  }

  GetBaseGlyphMetrics (&BaseW, &BaseH);
  ScaleFactor = GetFontScaleFactor (TargetMenu->ScaleFactorType);
  HalfW = BaseW * ScaleFactor;
  FullW = HalfW * 2U;
  LineH = BaseH * ScaleFactor;
  MaxCols = (HalfW > 0U) ? (Width / HalfW) : 1U;
  if (MaxCols == 0U) {
    MaxCols = 1U;
  }

  BltBuffer = AllocateZeroPool (sizeof (EFI_IMAGE_OUTPUT));
  FontDisplayInfo = AllocateZeroPool (sizeof (EFI_FONT_DISPLAY_INFO) + 100U);
  if ((BltBuffer == NULL) || (FontDisplayInfo == NULL)) {
    Status = EFI_OUT_OF_RESOURCES;
    goto Exit;
  }

  SetBltBuffer (BltBuffer);
  SetDisplayInfoWithScale (TargetMenu->FgColor, TargetMenu->BgColor,
                           ScaleFactor, FontDisplayInfo);
  DefaultFg = mColors[TargetMenu->FgColor];
  BgPixel = mColors[TargetMenu->BgColor];

  if (TargetMenu->Attribute == LINEATION) {
    UINT32 FillH = ((TargetMenu->Location + LineH) <= Height)
                       ? LineH
                       : (Height - TargetMenu->Location);
    RunBuf = AllocateZeroPool (((UINTN)MaxCols + 1U) * sizeof (CHAR16));
    if (RunBuf == NULL) {
      Status = EFI_OUT_OF_RESOURCES;
      goto Exit;
    }
    GraphicsOutputProtocol->Blt (GraphicsOutputProtocol, &BgPixel, EfiBltVideoFill,
                                 0, 0, 0, TargetMenu->Location, Width, FillH, 0);
    for (i = 0U; i < MaxCols; i++) {
      RunBuf[i] = L'_';
    }
    FlushAsciiRun (BltBuffer, FontDisplayInfo, DefaultFg, BgPixel,
                   RunBuf, MaxCols, 0U, TargetMenu->Location);
    if (pHeight != NULL) {
      *pHeight = LineH;
    }
    goto Exit;
  }

  MsgByteLen = AsciiStrnLenS (TargetMenu->Msg, sizeof (TargetMenu->Msg));
  CodePoints = AllocateZeroPool ((MsgByteLen + 1U) * sizeof (UINT32));
  CpByteStart = AllocateZeroPool ((MsgByteLen + 1U) * sizeof (UINTN));
  Lines = AllocateZeroPool ((MsgByteLen + 2U) * sizeof (RENDER_LINE_SPAN));
  RunBuf = AllocateZeroPool ((MsgByteLen + 2U) * sizeof (CHAR16));
  CellBuf = AllocateZeroPool ((UINTN)FullW * (UINTN)LineH * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if ((CodePoints == NULL) || (CpByteStart == NULL) || (Lines == NULL) ||
      (RunBuf == NULL) || (CellBuf == NULL)) {
    Status = EFI_OUT_OF_RESOURCES;
    goto Exit;
  }

  while (BytePos < MsgByteLen) {
    UINTN StartB = BytePos;
    UINT32 Cp = 0U;
    if (!DecodeUtf8Next (TargetMenu->Msg, &BytePos, MsgByteLen, &Cp)) {
      break;
    }
    CpByteStart[CpCount] = StartB;
    CodePoints[CpCount] = Cp;
    CpCount++;
  }
  CpByteStart[CpCount] = MsgByteLen;

  if ((Spans != NULL) && (SpanCount > 0U)) {
    UINTN SpanIdx;
    for (SpanIdx = 0U;
         (SpanIdx < SpanCount) && (ResolvedCount < MAX_MENU_COLOR_SPANS);
         SpanIdx++) {
      if ((Spans[SpanIdx].Word != NULL) && (Spans[SpanIdx].Word[0] != '\0')) {
        CONST CHAR8 *MatchPtr = AsciiStrStr (TargetMenu->Msg, Spans[SpanIdx].Word);
        if (MatchPtr != NULL) {
          UINTN StartByte = (UINTN)(MatchPtr - TargetMenu->Msg);
          UINTN EndByte = StartByte + AsciiStrLen (Spans[SpanIdx].Word);
          UINTN StartCp = 0U;
          UINTN EndCp = 0U;
          while ((StartCp < CpCount) && (CpByteStart[StartCp] < StartByte)) {
            StartCp++;
          }
          EndCp = StartCp;
          while ((EndCp < CpCount) && (CpByteStart[EndCp] < EndByte)) {
            EndCp++;
          }
          if (EndCp > StartCp) {
            Resolved[ResolvedCount].StartCp = StartCp;
            Resolved[ResolvedCount].CpLen = EndCp - StartCp;
            Resolved[ResolvedCount].StartRgb = Spans[SpanIdx].StartRgb;
            Resolved[ResolvedCount].EndRgb = Spans[SpanIdx].EndRgb;
            ResolvedCount++;
          }
        }
      }
    }
  }

  for (i = 0U; i < CpCount; i++) {
    UINT32 Cp = CodePoints[i];
    UINT32 CharCols;

    if (Cp == '\r') {
      continue;
    }
    if (Cp == '\n') {
      Lines[RowCount].StartCp = LineStart;
      Lines[RowCount].EndCp = i;
      Lines[RowCount].Cols = LineCols;
      RowCount++;
      LineStart = i + 1U;
      LineCols = 0U;
      JustCommittedNewline = TRUE;
      continue;
    }

    CharCols = (Cp < 0x80U) ? 1U : 2U;
    if ((LineCols + CharCols > MaxCols) && (LineCols > 0U)) {
      Lines[RowCount].StartCp = LineStart;
      Lines[RowCount].EndCp = i;
      Lines[RowCount].Cols = LineCols;
      RowCount++;
      LineStart = i;
      LineCols = 0U;
    }

    LineCols += CharCols;
    JustCommittedNewline = FALSE;
  }

  if (!JustCommittedNewline || (RowCount == 0U)) {
    Lines[RowCount].StartCp = LineStart;
    Lines[RowCount].EndCp = CpCount;
    Lines[RowCount].Cols = LineCols;
    RowCount++;
  }

  for (i = 0U; i < RowCount; i++) {
    UINT32 RowY = TargetMenu->Location + (UINT32)(i * LineH);
    UINT32 StartX = 0U;

    if (RowY >= Height) {
      break;
    }

    if ((TargetMenu->Attribute == ALIGN_LEFT) ||
        (TargetMenu->Attribute == ALIGN_RIGHT) ||
        (TargetMenu->Attribute == OPTION_ITEM)) {
      UINT32 FillH = ((RowY + LineH) <= Height) ? LineH : (Height - RowY);
      GraphicsOutputProtocol->Blt (GraphicsOutputProtocol, &BgPixel, EfiBltVideoFill,
                                   0, 0, 0, RowY, Width, FillH, 0);
    }

    if (TargetMenu->Attribute == ALIGN_RIGHT) {
      if (MaxCols > Lines[i].Cols) {
        StartX = (MaxCols - Lines[i].Cols) * HalfW;
      }
    }

    RenderUtf8Line (BltBuffer, FontDisplayInfo, CodePoints,
                    Lines[i].StartCp, Lines[i].EndCp,
                    StartX, RowY, HalfW, FullW, LineH,
                    Width, Height, DefaultFg, BgPixel,
                    Resolved, ResolvedCount, RunBuf, CellBuf);
  }

  if (pHeight != NULL) {
    *pHeight = (UINT32)(RowCount * LineH);
  }

Exit:
  if (CellBuf != NULL) {
    FreePool (CellBuf);
  }
  if (RunBuf != NULL) {
    FreePool (RunBuf);
  }
  if (Lines != NULL) {
    FreePool (Lines);
  }
  if (CpByteStart != NULL) {
    FreePool (CpByteStart);
  }
  if (CodePoints != NULL) {
    FreePool (CodePoints);
  }
  if (BltBuffer != NULL) {
    FreePool (BltBuffer);
  }
  if (FontDisplayInfo != NULL) {
    FreePool (FontDisplayInfo);
  }
  return Status;
}

/**
  Draw menu on the screen
  @param[in] TargetMenu    The message info.
  @param[in, out] pHeight  The Pointer for increased height.
  @retval EFI_SUCCESS      The entry point is executed successfully.
  @retval other            Some error occurs when executing this entry point.
**/
EFI_STATUS
DrawMenu (MENU_MSG_INFO *TargetMenu, UINT32 *pHeight)
{
  return DrawMenuInternal (TargetMenu, NULL, 0, pHeight);
}

/**
  Draw menu on the screen with multiple per-character RGB color spans
  @param[in] TargetMenu    The message info.
  @param[in] Spans         Array of substring color spans.
  @param[in] SpanCount     Number of entries in Spans.
  @param[in, out] pHeight  The Pointer for increased height.
  @retval EFI_SUCCESS      The entry point is executed successfully.
  @retval other            Some error occurs when executing this entry point.
**/
EFI_STATUS
DrawMenuWithColorSpans (MENU_MSG_INFO *TargetMenu,
                        CONST MENU_COLOR_SPAN *Spans,
                        UINTN SpanCount,
                        UINT32 *pHeight)
{
  return DrawMenuInternal (TargetMenu, Spans, SpanCount, pHeight);
}

/**
  Draw menu on the screen with a per-character RGB gradient on HighlightWord
  @param[in] TargetMenu      The message info.
  @param[in] HighlightWord   Substring to overdraw with gradient.
  @param[in] StartRgb        Start color in 0x00RRGGBB format.
  @param[in] EndRgb          End color in 0x00RRGGBB format.
  @param[in, out] pHeight    The Pointer for increased height.
  @retval EFI_SUCCESS        The entry point is executed successfully.
  @retval other              Some error occurs when executing this entry point.
**/
EFI_STATUS
DrawMenuWithGradient (MENU_MSG_INFO *TargetMenu,
                      CONST CHAR8 *HighlightWord,
                      UINT32 StartRgb,
                      UINT32 EndRgb,
                      UINT32 *pHeight)
{
  MENU_COLOR_SPAN Span;

  Span.Word = HighlightWord;
  Span.StartRgb = StartRgb;
  Span.EndRgb = EndRgb;
  return DrawMenuInternal (TargetMenu, &Span, 1, pHeight);
}

/**
  Draw a horizontally centered UTF-8 banner directly on screen with optional
  multi-line wrapping when the text exceeds screen width or contains newlines.
  Does not modify LogoBlt backup buffer.
**/
EFI_STATUS
DrawCenteredBootBanner (IN CONST CHAR8 *Msg,
                        IN UINT32 ScaleFactorType,
                        IN UINT32 FgColor,
                        IN UINT32 BgColor,
                        IN UINT32 PosY)
{
  EFI_STATUS Status = EFI_SUCCESS;
  EFI_FONT_DISPLAY_INFO *FontDisplayInfo = NULL;
  EFI_IMAGE_OUTPUT *BltBuffer = NULL;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL *CellBuf = NULL;
  UINT32 *CodePoints = NULL;
  RENDER_LINE_SPAN *Lines = NULL;
  CHAR16 *RunBuf = NULL;
  UINT32 Width = GetResolutionWidth ();
  UINT32 Height = GetResolutionHeight ();
  UINT32 BaseW = EFI_GLYPH_WIDTH;
  UINT32 BaseH = EFI_GLYPH_HEIGHT;
  UINT32 ScaleFactor;
  UINT32 HalfW;
  UINT32 FullW;
  UINT32 LineH;
  UINT32 MaxCols;
  UINTN MsgByteLen;
  UINTN CpCount = 0U;
  UINTN BytePos = 0U;
  UINTN SingleLineCols = 0U;
  BOOLEAN HasNewline = FALSE;
  UINTN RowCount = 0U;
  UINTN i;

  if (Msg == NULL || Msg[0] == '\0' || Width == 0 || Height == 0 || PosY >= Height) {
    return EFI_INVALID_PARAMETER;
  }
  if (FgColor >= ARRAY_SIZE (mColors) || BgColor >= ARRAY_SIZE (mColors)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = EnsureGraphicsOutput ();
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = EnsureHiiFont ();
  if (EFI_ERROR (Status)) {
    return Status;
  }

  GetBaseGlyphMetrics (&BaseW, &BaseH);
  if ((GetDisplayMode () == HORIZONTAL_MODE) && (Width >= 2560U) &&
      (ScaleFactorType == COMMON_FACTOR)) {
    ScaleFactor = 3U;
  } else {
    ScaleFactor = GetFontScaleFactor (ScaleFactorType);
  }
  HalfW = BaseW * ScaleFactor;
  FullW = HalfW * 2U;
  LineH = BaseH * ScaleFactor;
  MaxCols = (HalfW > 0U) ? (Width / HalfW) : 1U;
  if (MaxCols == 0U) {
    MaxCols = 1U;
  }

  MsgByteLen = AsciiStrLen (Msg);
  BltBuffer = AllocateZeroPool (sizeof (EFI_IMAGE_OUTPUT));
  FontDisplayInfo = AllocateZeroPool (sizeof (EFI_FONT_DISPLAY_INFO) + 100U);
  CodePoints = AllocateZeroPool ((MsgByteLen + 1U) * sizeof (UINT32));
  Lines = AllocateZeroPool ((MsgByteLen + 2U) * sizeof (RENDER_LINE_SPAN));
  RunBuf = AllocateZeroPool ((MsgByteLen + 2U) * sizeof (CHAR16));
  CellBuf = AllocateZeroPool ((UINTN)FullW * (UINTN)LineH * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if ((BltBuffer == NULL) || (FontDisplayInfo == NULL) || (CodePoints == NULL) ||
      (Lines == NULL) || (RunBuf == NULL) || (CellBuf == NULL)) {
    Status = EFI_OUT_OF_RESOURCES;
    goto Exit;
  }

  SetBltBuffer (BltBuffer);
  SetDisplayInfoWithScale (FgColor, BgColor, ScaleFactor, FontDisplayInfo);

  while (BytePos < MsgByteLen) {
    UINT32 Cp = 0U;
    if (!DecodeUtf8Next (Msg, &BytePos, MsgByteLen, &Cp)) {
      break;
    }
    if (Cp == (UINT32)'\r') {
      continue;
    }
    CodePoints[CpCount++] = Cp;
    if (Cp == (UINT32)'\n') {
      HasNewline = TRUE;
    } else {
      SingleLineCols += (Cp < 0x80U) ? 1U : 2U;
    }
  }

  if (!HasNewline && (SingleLineCols <= (UINTN)MaxCols)) {
    Lines[0].StartCp = 0U;
    Lines[0].EndCp = CpCount;
    Lines[0].Cols = (UINT32)SingleLineCols;
    RowCount = 1U;
  } else {
    UINT32 WrapCols = (MaxCols > 4U) ? (MaxCols - 2U) : MaxCols;
    i = 0U;
    while (i < CpCount) {
      UINTN LineStart;
      UINTN j;
      UINT32 LineCols = 0U;
      BOOLEAN HitOverflow = FALSE;
      BOOLEAN HasBreak = FALSE;
      UINTN BreakEnd;
      UINT32 BreakCols = 0U;
      UINTN BreakNext;
      UINTN EndCp;
      UINT32 FinalCols;
      UINTN NextIdx;

      while ((i < CpCount) && (CodePoints[i] == (UINT32)' ')) {
        i++;
      }
      if (i >= CpCount) {
        break;
      }

      if (CodePoints[i] == (UINT32)'\n') {
        Lines[RowCount].StartCp = i;
        Lines[RowCount].EndCp = i;
        Lines[RowCount].Cols = 0U;
        RowCount++;
        i++;
        continue;
      }

      LineStart = i;
      j = i;
      BreakEnd = i;
      BreakNext = i;

      while (j < CpCount) {
        UINT32 Cp = CodePoints[j];
        UINT32 CharCols;

        if (Cp == (UINT32)'\n') {
          break;
        }

        CharCols = (Cp < 0x80U) ? 1U : 2U;
        if ((LineCols + CharCols > WrapCols) && (LineCols > 0U)) {
          HitOverflow = TRUE;
          break;
        }

        LineCols += CharCols;
        if (Cp == (UINT32)' ') {
          HasBreak = TRUE;
          BreakEnd = j;
          BreakCols = LineCols - 1U;
          BreakNext = j + 1U;
        } else if ((Cp == 0xFF0CU) || (Cp == 0x3002U) ||
                   (Cp == 0xFF1BU) || (Cp == 0x3001U)) {
          HasBreak = TRUE;
          BreakEnd = j + 1U;
          BreakCols = LineCols;
          BreakNext = j + 1U;
        }
        j++;
      }

      if (HitOverflow && HasBreak && (BreakEnd > LineStart) &&
          (BreakCols >= (WrapCols / 3U))) {
        EndCp = BreakEnd;
        FinalCols = BreakCols;
        NextIdx = BreakNext;
      } else {
        EndCp = j;
        FinalCols = LineCols;
        NextIdx = ((j < CpCount) && (CodePoints[j] == (UINT32)'\n')) ? (j + 1U) : j;
      }

      while ((EndCp > LineStart) && (CodePoints[EndCp - 1U] == (UINT32)' ')) {
        EndCp--;
        if (FinalCols > 0U) {
          FinalCols--;
        }
      }

      Lines[RowCount].StartCp = LineStart;
      Lines[RowCount].EndCp = EndCp;
      Lines[RowCount].Cols = FinalCols;
      RowCount++;

      if (NextIdx <= i) {
        NextIdx = i + 1U;
      }
      i = NextIdx;
    }
  }

  if ((LogoBlt == NULL) && (RowCount > 0U) && (PosY < Height)) {
    UINT64 BandH = MultU64x64 (RowCount, LineH);
    if (BandH > (UINT64)(Height - PosY)) {
      BandH = (UINT64)(Height - PosY);
    }
    if (BandH > 0ULL) {
      BackUpBootLogoBand (PosY, (UINT32)BandH);
    }
  }

  for (i = 0U; i < RowCount; i++) {
    UINT32 RowY = PosY + (UINT32)(i * LineH);
    UINTN LineWidth;
    UINT32 BltX;

    if (RowY >= Height) {
      break;
    }
    if (Lines[i].EndCp <= Lines[i].StartCp) {
      continue;
    }

    LineWidth = (UINTN)Lines[i].Cols * (UINTN)HalfW;
    BltX = (Width > LineWidth) ? (UINT32)((Width - LineWidth) / 2U) : 0U;

    Status = RenderUtf8Line (BltBuffer, FontDisplayInfo, CodePoints,
                             Lines[i].StartCp, Lines[i].EndCp, BltX, RowY,
                             HalfW, FullW, LineH, Width, Height,
                             mColors[FgColor], mColors[BgColor],
                             NULL, 0U, RunBuf, CellBuf);
    if (EFI_ERROR (Status)) {
      break;
    }
  }

Exit:
  if (CellBuf != NULL) {
    FreePool (CellBuf);
  }
  if (RunBuf != NULL) {
    FreePool (RunBuf);
  }
  if (Lines != NULL) {
    FreePool (Lines);
  }
  if (CodePoints != NULL) {
    FreePool (CodePoints);
  }
  if (BltBuffer != NULL) {
    FreePool (BltBuffer);
  }
  if (FontDisplayInfo != NULL) {
    FreePool (FontDisplayInfo);
  }
  return Status;
}

EFI_STATUS
DrawCenteredBootBannerAtPct (IN CONST CHAR8 *Msg,
                             IN UINT32 ScaleFactorType,
                             IN UINT32 FgColor,
                             IN UINT32 BgColor,
                             IN UINT32 PosYPct,
                             OUT UINT32 *OutPosY OPTIONAL)
{
  UINT32 Height = GetResolutionHeight ();
  UINT32 PosY;

  if (Height == 0 || PosYPct >= 100U) {
    return EFI_INVALID_PARAMETER;
  }
  PosY = (UINT32)(((UINT64)Height * PosYPct) / 100ULL);
  if (OutPosY != NULL) {
    *OutPosY = PosY;
  }
  return DrawCenteredBootBanner (Msg, ScaleFactorType, FgColor, BgColor, PosY);
}

/**
  Set the message info
  @param[in]  Msg              Message.
  @param[in]  ScaleFactorType  The scale factor type of the message.
  @param[in]  FgColor          The foreground color of the message.
  @param[in]  BgColor          The background color of the message.
  @param[in]  Attribute        The attribute of the message.
  @param[in]  Location         The location of the message.
  @param[in]  Action           The action of the message.
  @param[out] MenuMsgInfo      The message info.
**/
VOID
SetMenuMsgInfo (MENU_MSG_INFO *MenuMsgInfo,
                CHAR8 *Msg,
                UINT32 ScaleFactorType,
                UINT32 FgColor,
                UINT32 BgColor,
                UINT32 Attribute,
                UINT32 Location,
                UINT32 Action)
{
  AsciiStrnCpyS (MenuMsgInfo->Msg, sizeof (MenuMsgInfo->Msg),
                 (Msg != NULL) ? Msg : "", sizeof (MenuMsgInfo->Msg) - 1U);
  MenuMsgInfo->ScaleFactorType = ScaleFactorType;
  MenuMsgInfo->FgColor = FgColor;
  MenuMsgInfo->BgColor = BgColor;
  MenuMsgInfo->Attribute = Attribute;
  MenuMsgInfo->Location = Location;
  MenuMsgInfo->Action = Action;
}

/**
  Update the background color of the message
  @param[in]  MenuMsgInfo The message info.
  @param[in]  NewBgColor  The new background color of the message.
  @retval EFI_SUCCESS     The entry point is executed successfully.
  @retval other           Some error occurs when executing this entry point.
**/
EFI_STATUS
UpdateMsgBackground (MENU_MSG_INFO *MenuMsgInfo, UINT32 NewBgColor)
{
  MENU_MSG_INFO *target_msg_info = NULL;

  target_msg_info = AllocateZeroPool (sizeof (MENU_MSG_INFO));
  if (target_msg_info == NULL) {
    DEBUG ((EFI_D_ERROR, "Failed to allocate zero pool for message info.\n"));
    return EFI_OUT_OF_RESOURCES;
  }

  SetMenuMsgInfo (target_msg_info, MenuMsgInfo->Msg,
                  MenuMsgInfo->ScaleFactorType, MenuMsgInfo->FgColor,
                  NewBgColor, MenuMsgInfo->Attribute, MenuMsgInfo->Location,
                  MenuMsgInfo->Action);
  DrawMenu (target_msg_info, NULL);

  FreePool (target_msg_info);
  target_msg_info = NULL;

  return EFI_SUCCESS;
}

VOID DrawMenuInit (VOID)
{
  EFI_STATUS Status = EFI_SUCCESS;

  /* Backup the boot logo blt buffer before the screen gets changed */
  Status = BackUpBootLogoBltBuffer ();
  if (Status != EFI_SUCCESS)
    DEBUG ((EFI_D_VERBOSE, "Backup the boot logo blt buffer failed: %r\n",
            Status));

  /* Clear the screen before start drawing menu */
  gST->ConOut->ClearScreen (gST->ConOut);
}
