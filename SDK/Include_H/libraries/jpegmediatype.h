/*
 * jpegmediatype.h - format-specific tags for jpeg.mediatype (V51).
 *
 * These ride on mpic_Decode / MTM_WRITE / SubmitMTJob tag lists.  Unknown
 * tags are ignored by other codecs.  They never expose libjpeg structures.
 */

#ifndef LIBRARIES_JPEGMEDIATYPE_H
#define LIBRARIES_JPEGMEDIATYPE_H

#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#define MTJPEG_Dummy        (TAG_USER + 0x2800)

/* Decode: DCT scale (also honour MTDecodeRequest mdr_OutWidth/Height). */
#define MTJPEG_ScaleNum     (MTJPEG_Dummy + 1)  /* ULONG, default 1 */
#define MTJPEG_ScaleDenom   (MTJPEG_Dummy + 2)  /* ULONG, default 1 */

/* Decode: JDCT_ISLOW / JDCT_IFAST / JDCT_FLOAT as ULONG; default IFAST. */
#define MTJPEG_DCTMethod    (MTJPEG_Dummy + 3)

/* Encode (MTM_WRITE / mdi_Encode): 1..100 (default 75) */
#define MTJPEG_Quality      (MTJPEG_Dummy + 4)

/* Encode: BOOL progressive JPEG */
#define MTJPEG_Progressive  (MTJPEG_Dummy + 5)

#endif /* LIBRARIES_JPEGMEDIATYPE_H */
