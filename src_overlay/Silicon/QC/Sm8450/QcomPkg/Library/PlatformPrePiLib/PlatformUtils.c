#include <PiPei.h>

#include <Library/IoLib.h>
#include <Library/PlatformPrePiLib.h>

/* Post-ABL: keep stock ABL SMMU mappings intact (matches Sm8550/Sm8750/Sm8850). */
VOID PlatformInitialize(VOID) {}
