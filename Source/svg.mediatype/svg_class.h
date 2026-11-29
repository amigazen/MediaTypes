#ifndef SVG_CLASS_H
#define SVG_CLASS_H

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

Class *SvgMakeClass(void);
VOID SvgFreeClass(void);
struct MTClassInfo *SvgClassInfo(void);

extern Class *SvgClass;
extern struct Library *MediaTypesBase;

#endif
