/*
 * ogg_class.h - Ogg container.mediatype MVP (BOS bitstream enum).
 */

#ifndef OGG_CLASS_H
#define OGG_CLASS_H

#include <dos/dos.h>
#include <intuition/classes.h>
#include <libraries/mediatypes.h>
#include <libraries/mtclassinfo.h>
#include <libraries/containerclass.h>

#ifndef MTI_IDENTITY
#define MTI_IDENTITY        (1L<<0)
#define MTI_SOURCE          (1L<<1)
#define MTI_METADATA        (1L<<2)
#define MTI_CONTAINER       (1L<<6)
#endif

#define OGG_SPOOL_MAX       (1UL * 1024UL * 1024UL)
#define OGG_MAX_TRACKS      16
#define OGG_NAME_LEN        48
#define OGG_MIME_LEN        40

struct OggTrack
{
    ULONG   mt_TrackID;     /* stream serial number */
    ULONG   mt_Handler;
    ULONG   mt_Codec;
    ULONG   mt_Width;
    ULONG   mt_Height;
    ULONG   mt_Timescale;
    ULONG   mt_Duration;
    char    mt_Name[OGG_NAME_LEN];
    char    mt_Mime[OGG_MIME_LEN];
};

struct OggInst
{
    struct MediaContainerHandle mi_Handle;
    struct OggTrack            *mi_Tracks;
    ULONG                       mi_TrackCount;
    UBYTE                      *mi_Spool;
    ULONG                       mi_SpoolLen;
    BOOL                        mi_Parsed;
    BOOL                        mi_ParseFailed;
    BOOL                        mi_HaveBos;
};

Class *OggMakeClass(void);
VOID OggFreeClass(void);
struct MTClassInfo *OggClassInfo(void);
LONG OggEnsureParsed(Object *obj, struct OggInst *inst);
VOID OggFreeInst(struct OggInst *inst);

extern Class *OggClass;
extern struct Library *MediaTypesBase;

#endif
