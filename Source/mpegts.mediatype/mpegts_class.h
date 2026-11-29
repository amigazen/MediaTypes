/*
 * mpegts_class.h - MPEG-TS container.mediatype MVP (PAT/PMT PID enum).
 */

#ifndef MPEGTS_CLASS_H
#define MPEGTS_CLASS_H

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

#define TS_SPOOL_MAX        (512UL * 1024UL)
#define TS_MAX_TRACKS       32
#define TS_PKT              188
#define TS_NAME_LEN         48
#define TS_MIME_LEN         40

struct TsTrack
{
    ULONG   mt_TrackID;     /* PID */
    ULONG   mt_Handler;
    ULONG   mt_Codec;       /* stream_type */
    ULONG   mt_Width;
    ULONG   mt_Height;
    ULONG   mt_Timescale;
    ULONG   mt_Duration;
    ULONG   mt_Program;
    char    mt_Name[TS_NAME_LEN];
    char    mt_Mime[TS_MIME_LEN];
};

struct TsInst
{
    struct MediaContainerHandle mi_Handle;
    struct TsTrack             *mi_Tracks;
    ULONG                       mi_TrackCount;
    UBYTE                      *mi_Spool;
    ULONG                       mi_SpoolLen;
    BOOL                        mi_Parsed;
    BOOL                        mi_ParseFailed;
    BOOL                        mi_HavePmt;
};

Class *MpegtsMakeClass(void);
VOID MpegtsFreeClass(void);
struct MTClassInfo *MpegtsClassInfo(void);
LONG MpegtsEnsureParsed(Object *obj, struct TsInst *inst);
VOID MpegtsFreeInst(struct TsInst *inst);

extern Class *MpegtsClass;
extern struct Library *MediaTypesBase;

#endif
