#include <Library/BaseLib.h>
#include <Library/PablI18n.h>
#include "PablI18nData.h"

STATIC UINT8 mCurrentUiLang = PABL_UI_LANG_EN;

UINT8
PablI18nGetLanguage (
  VOID
  )
{
  return mCurrentUiLang;
}

VOID
PablI18nSetLanguage (
  IN UINT8 Lang
  )
{
  if (Lang >= PABL_UI_LANG_MAX) {
    mCurrentUiLang = PABL_UI_LANG_EN;
  } else {
    mCurrentUiLang = Lang;
  }
}

CONST CHAR8 *
PablI18nGetLangCode (
  IN UINT8 Lang
  )
{
  switch (Lang) {
  case PABL_UI_LANG_ZH:
    return "zh";
  case PABL_UI_LANG_EN:
  default:
    return "en";
  }
}

CONST CHAR8 *
PablStrForLang (
  IN UINT8       Lang,
  IN PABL_STR_ID Id
  )
{
  if ((UINTN)Id >= (UINTN)PABL_STR_ID_MAX) {
    return "";
  }

  if (Lang == PABL_UI_LANG_ZH) {
    return mPablStringsZh[Id];
  }
  return mPablStringsEn[Id];
}

CONST CHAR8 *
PablStr (
  IN PABL_STR_ID Id
  )
{
  return PablStrForLang (mCurrentUiLang, Id);
}

CONST UINT8 *
PablFont24LookupGlyph (
  IN UINT32 CodePoint
  )
{
  UINTN Lo = 0U;
  UINTN Hi = ARRAY_SIZE (mPablFont24Glyphs);

  while (Lo < Hi) {
    UINTN Mid = Lo + ((Hi - Lo) / 2U);
    UINT32 MidCp = mPablFont24Glyphs[Mid].CodePoint;
    if (MidCp == CodePoint) {
      return mPablFont24Glyphs[Mid].Bitmap;
    }
    if (MidCp < CodePoint) {
      Lo = Mid + 1U;
    } else {
      Hi = Mid;
    }
  }

  return NULL;
}

UINTN
PablFont24GetGlyphCount (
  VOID
  )
{
  return ARRAY_SIZE (mPablFont24Glyphs);
}
