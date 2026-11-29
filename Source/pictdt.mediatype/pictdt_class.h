#ifndef PICTDT_CLASS_H
#define PICTDT_CLASS_H

#include <dos/dos.h>
#include <intuition/classes.h>
#include <libraries/mediatypes.h>
#include <libraries/mtclassinfo.h>
#include <libraries/mtimage.h>

#ifndef MTI_IDENTITY
#define MTI_IDENTITY        (1L<<0)
#define MTI_SOURCE          (1L<<1)
#define MTI_METADATA        (1L<<2)
#define MTI_PRESENTATION    (1L<<3)
#endif

Class *PictdtMakeClass(void);
LONG PictdtFreeClass(void);   /* FALSE if objects still exist */
struct MTClassInfo *PictdtClassInfo(void);

extern Class *PictdtClass;
extern struct Library *MediaTypesBase;
extern struct Library *DataTypesBase;

#endif
