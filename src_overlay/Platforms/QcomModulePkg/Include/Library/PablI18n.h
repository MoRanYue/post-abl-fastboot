#ifndef __PABL_I18N_H__
#define __PABL_I18N_H__

#include <Uefi.h>
#include <Library/PablI18nIds.h>

#define PABL_UI_LANG_EN   0U
#define PABL_UI_LANG_ZH   1U
#define PABL_UI_LANG_MAX  2U

#define PABL_FONT24_DIM   24U
#define PABL_FONT24_BYTES 72U

UINT8
PablI18nGetLanguage (
  VOID
  );

VOID
PablI18nSetLanguage (
  IN UINT8 Lang
  );

CONST CHAR8 *
PablI18nGetLangCode (
  IN UINT8 Lang
  );

CONST CHAR8 *
PablStr (
  IN PABL_STR_ID Id
  );

CONST CHAR8 *
PablStrForLang (
  IN UINT8       Lang,
  IN PABL_STR_ID Id
  );

CONST UINT8 *
PablFont24LookupGlyph (
  IN UINT32 CodePoint
  );

UINTN
PablFont24GetGlyphCount (
  VOID
  );

#endif /* __PABL_I18N_H__ */
