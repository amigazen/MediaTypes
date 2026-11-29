/*
 * mkv_class.h - Matroska/WebM container.mediatype MVP (enumerate only).
 */

#ifndef MKV_CLASS_H
#define MKV_CLASS_H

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

#define MKV_SPOOL_MAX       (4UL * 1024UL * 1024UL)
#define MKV_MAX_TRACKS      32
#define MKV_NAME_LEN        48
#define MKV_MIME_LEN        40
#define MKV_CODEC_LEN       32

struct MkvTrack
{
    ULONG   mt_TrackID;
    ULONG   mt_Handler;     /* 'vide' / 'soun' / 'sbtl' */
    ULONG   mt_Codec;       /* hashed fourcc-ish from CodecID prefix */
    ULONG   mt_Width;
    ULONG   mt_Height;
    ULONG   mt_Timescale;
    ULONG   mt_Duration;
    char    mt_CodecId[MKV_CODEC_LEN];
    char    mt_Name[MKV_NAME_LEN];
    char    mt_Mime[MKV_MIME_LEN];
};

struct MkvInst
{
    struct MediaContainerHandle mi_Handle;
    struct MkvTrack            *mi_Tracks;
    ULONG                       mi_TrackCount;
    UBYTE                      *mi_Spool;
    ULONG                       mi_SpoolLen;
    BOOL                        mi_Parsed;
    BOOL                        mi_ParseFailed;
    BOOL                        mi_HaveTracks;
};

Class *MkvMakeClass(void);
VOID MkvFreeClass(void);
struct MTClassInfo *MkvClassInfo(void);
LONG MkvEnsureParsed(Object *obj, struct MkvInst *inst);
VOID MkvFreeInst(struct MkvInst *inst);

extern Class *MkvClass;
extern struct Library *MediaTypesBase;

#endif
