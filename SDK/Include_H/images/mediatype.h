#ifndef IMAGES_MEDIATYPE_H
#define IMAGES_MEDIATYPE_H
/*
** Definitions for the mediatype.image BOOPSI class — static rendering of a
** mediatypes.library object / MTImage (Reaction counterpart to bitmap.image).
*/

#ifndef REACTION_REACTION_H
#include <reaction/reaction.h>
#endif

#ifndef INTUITION_IMAGECLASS_H
#include <intuition/imageclass.h>
#endif

/*****************************************************************************/

#define MEDIATYPEIMAGECLASS   "mediatype.image"

#define MTIMAGE_Dummy         (REACTION_Dummy + 0x5A000)

#define MTIMAGE_SourceFile    (MTIMAGE_Dummy + 1)
   /* (STRPTR) Path loaded via MTST_MEMORY + sync decode.
    * (OM_NEW, OM_SET) */

#define MTIMAGE_Object        (MTIMAGE_Dummy + 2)
   /* (Object *) Existing mediatype object (not owned).
    * (OM_NEW, OM_SET, OM_GET) */

#define MTIMAGE_MTImage       (MTIMAGE_Dummy + 3)
   /* (struct MTImage *) Pre-decoded image (not owned).
    * (OM_NEW, OM_SET, OM_GET) */

#define MTIMAGE_Screen        (MTIMAGE_Dummy + 4)
   /* (struct Screen *) Remap target for DrawMTImageA.
    * (OM_NEW, OM_SET, OM_GET) */

#define MTIMAGE_SourceAddress (MTIMAGE_Dummy + 5)
   /* (APTR) Memory buffer; pair with MTIMAGE_SourceSize.
    * (OM_NEW, OM_SET) */

#define MTIMAGE_SourceSize    (MTIMAGE_Dummy + 6)
   /* (ULONG) Byte length of MTIMAGE_SourceAddress.
    * (OM_NEW, OM_SET) */

#define MTIMAGE_Width         (MTIMAGE_Dummy + 7)
   /* (LONG) Natural image width (OM_GET). */

#define MTIMAGE_Height        (MTIMAGE_Dummy + 8)
   /* (LONG) Natural image height (OM_GET). */

/*****************************************************************************/

/* Prefer GetClass() after OpenLibrary; NULL+ID also works once AddClass ran. */
struct IClass *MEDIATYPEIMAGE_GetClass(void);

#define MediaTypeImageObject  NewObject( NULL, MEDIATYPEIMAGECLASS
#define MediaTypeImageEnd     End

#endif /* IMAGES_MEDIATYPE_H */
