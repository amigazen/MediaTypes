#ifndef GIF_CLASS_H
#define GIF_CLASS_H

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

/* One fully composited canvas (disposal already applied at decode time). */
struct GifFrame
{
    UBYTE  *gf_Pixels;      /* width*height*bpp */
    ULONG   gf_DelayCs;     /* centiseconds; 0 treated as 10 by pulse */
};

/* Subclass instance data (after mediatypesclass). */
struct GifInst
{
    struct GifFrame *gi_Frames;
    ULONG            gi_FrameCount;
    ULONG            gi_LoopCount;  /* NETSCAPE loops; 0 = forever */
    ULONG            gi_Width;
    ULONG            gi_Height;
    ULONG            gi_Bpp;
};

Class *GifMakeClass(void);
VOID GifFreeClass(void);
struct MTClassInfo *GifClassInfo(void);

VOID GifFreeFrames(struct GifInst *inst);

extern Class *GifClass;
extern struct Library *MediaTypesBase;

#endif
