#ifndef GADGETS_MEDIATYPE_H
#define GADGETS_MEDIATYPE_H
/*
** Definitions for the mediatype.gadget BOOPSI class — interactive embedding of
** a rendered mediatypes.library picture (Reaction analogue of picture.datatype
** as a gadget: GM_LAYOUT / GM_RENDER / GM_HITTEST / GM_HANDLEINPUT).
*/

#ifndef REACTION_REACTION_H
#include <reaction/reaction.h>
#endif

#ifndef INTUITION_GADGETCLASS_H
#include <intuition/gadgetclass.h>
#endif

/*****************************************************************************/

#define MEDIATYPEGADGETCLASS  "mediatype.gadget"

#define MTGADGET_Dummy        (REACTION_Dummy + 0x5A100)

#define MTGADGET_SourceFile   (MTGADGET_Dummy + 1)
   /* (STRPTR) Path loaded via MTST_MEMORY + sync decode.
    * (OM_NEW, OM_SET) */

#define MTGADGET_Object       (MTGADGET_Dummy + 2)
   /* (Object *) Existing mediatype object (not owned).
    * (OM_NEW, OM_SET, OM_GET) */

#define MTGADGET_MTImage      (MTGADGET_Dummy + 3)
   /* (struct MTImage *) Pre-decoded image (not owned).
    * (OM_NEW, OM_SET, OM_GET) */

#define MTGADGET_Screen       (MTGADGET_Dummy + 4)
   /* (struct Screen *) Remap target for DrawMTImageA.
    * (OM_NEW, OM_SET, OM_GET) */

#define MTGADGET_SourceAddress (MTGADGET_Dummy + 5)
   /* (APTR) Memory buffer; pair with MTGADGET_SourceSize.
    * (OM_NEW, OM_SET) */

#define MTGADGET_SourceSize   (MTGADGET_Dummy + 6)
   /* (ULONG) Byte length of MTGADGET_SourceAddress.
    * (OM_NEW, OM_SET) */

#define MTGADGET_ZoomMode     (MTGADGET_Dummy + 7)
   /* (LONG) MTGZM_FIT / MTGZM_ACTUAL / MTGZM_CUSTOM.
    * (OM_NEW, OM_SET, OM_GET, OM_NOTIFY) */

#define MTGADGET_ZoomPct      (MTGADGET_Dummy + 8)
   /* (LONG) 25..800 percent when mode is CUSTOM (or ACTUAL→100).
    * (OM_NEW, OM_SET, OM_GET, OM_NOTIFY) */

#define MTGADGET_PanX         (MTGADGET_Dummy + 9)
   /* (LONG) Horizontal pan offset in destination pixels.
    * (OM_NEW, OM_SET, OM_GET) */

#define MTGADGET_PanY         (MTGADGET_Dummy + 10)
   /* (LONG) Vertical pan offset in destination pixels.
    * (OM_NEW, OM_SET, OM_GET) */

#define MTGADGET_MinWidth     (MTGADGET_Dummy + 11)
   /* (WORD) Preferred minimum width for GM_DOMAIN. Default 64.
    * (OM_NEW, OM_SET, OM_GET) */

#define MTGADGET_MinHeight    (MTGADGET_Dummy + 12)
   /* (WORD) Preferred minimum height for GM_DOMAIN. Default 64.
    * (OM_NEW, OM_SET, OM_GET) */

#define MTGADGET_Width        (MTGADGET_Dummy + 13)
   /* (LONG) Natural image width (OM_GET). */

#define MTGADGET_Height       (MTGADGET_Dummy + 14)
   /* (LONG) Natural image height (OM_GET). */

#define MTGADGET_Transparent  (MTGADGET_Dummy + 15)
   /* (BOOL) Skip EraseRect before redraw when TRUE.
    * (OM_NEW, OM_SET, OM_GET) */

/* Zoom modes (Preview-style). */
#define MTGZM_FIT             0
#define MTGZM_ACTUAL          1
#define MTGZM_CUSTOM          2

#define MTGZM_ZOOM_MIN        25L
#define MTGZM_ZOOM_MAX        800L
#define MTGZM_ZOOM_STEP       25L

/*****************************************************************************/

/* Custom methods (DoGadgetMethod / DoMethod). */
#define MTGM_ZOOMIN           (0x5A1001L)
#define MTGM_ZOOMOUT          (0x5A1002L)
#define MTGM_FIT              (0x5A1003L)
#define MTGM_ACTUAL           (0x5A1004L)
#define MTGM_REFRESH          (0x5A1005L)

/*****************************************************************************/

/* Prefer GetClass() after OpenLibrary; NULL+ID also works once AddClass ran. */
struct IClass *MEDIATYPEGADGET_GetClass(void);

#define MediaTypeGadgetObject NewObject( NULL, MEDIATYPEGADGETCLASS
#define MediaTypeGadgetEnd    End

#endif /* GADGETS_MEDIATYPE_H */
