#ifndef PNG_CLASS_H
#define PNG_CLASS_H

#include <dos/dos.h>
#include <intuition/classes.h>
#include <libraries/mediatypes.h>
#include <libraries/mtclassinfo.h>
#include <libraries/mtimage.h>

/* MTI_* may live in capabilityclass.h */
#ifndef MTI_IDENTITY
#define MTI_IDENTITY        (1L<<0)
#define MTI_SOURCE          (1L<<1)
#define MTI_METADATA        (1L<<2)
#define MTI_PRESENTATION    (1L<<3)
#endif

Class *PngMakeClass(void);
VOID PngFreeClass(void);
struct MTClassInfo *PngClassInfo(void);

/* png_encode.c — MTImage → PNG file handle */
LONG PngEncodeImageA(struct MTImage *img, BPTR fh, struct TagItem *attrs);

extern Class *PngClass;
extern struct Library *MediaTypesBase;

#endif
