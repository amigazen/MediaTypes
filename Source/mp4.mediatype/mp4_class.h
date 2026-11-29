/*
 * mp4_class.h - ISO BMFF container.mediatype reference (enumerate only).
 *
 * Demux clocks / sample decode stay in FastForward; this class owns the
 * ftyp/moov/trak walk and MTM_GETCONTAINERINFO answers.
 */

#ifndef MP4_CLASS_H
#define MP4_CLASS_H

#include <dos/dos.h>
#include <intuition/classes.h>
#include <libraries/mediatypes.h>
#include <libraries/mtclassinfo.h>
#include <libraries/containerclass.h>

#ifndef MTI_IDENTITY
#define MTI_IDENTITY        (1L<<0)
#define MTI_SOURCE          (1L<<1)
#define MTI_METADATA        (1L<<2)
#define MTI_PRESENTATION    (1L<<3)
#define MTI_CONTAINER       (1L<<6)
#endif

/* Cap spool so moov-at-end files still fit Amiga heap budgets. */
#define MP4_SPOOL_MAX       (4UL * 1024UL * 1024UL)
#define MP4_MAX_TRACKS      32
#define MP4_NAME_LEN        48
#define MP4_MIME_LEN        40

struct Mp4Track
{
    ULONG   mt_TrackID;
    ULONG   mt_Handler;     /* 'vide' / 'soun' / 'sbtl' / … */
    ULONG   mt_Codec;       /* first stsd sample-entry fourcc */
    ULONG   mt_Width;
    ULONG   mt_Height;
    ULONG   mt_Timescale;
    ULONG   mt_Duration;
    char    mt_Name[MP4_NAME_LEN];
    char    mt_Mime[MP4_MIME_LEN];
};

struct Mp4Inst
{
    struct MediaContainerHandle mi_Handle;
    struct Mp4Track            *mi_Tracks;   /* heap; mi_TrackCount entries */
    ULONG                       mi_TrackCount;
    ULONG                       mi_MajorBrand;
    ULONG                       mi_MinorVersion;
    ULONG                       mi_MovieTimescale;
    ULONG                       mi_MovieDuration;
    UBYTE                      *mi_Spool;    /* private copy when source is FILE */
    ULONG                       mi_SpoolLen;
    BOOL                        mi_Parsed;
    BOOL                        mi_ParseFailed;
    BOOL                        mi_HaveMoov; /* TRUE once a moov box was walked */
};

Class *Mp4MakeClass(void);
VOID Mp4FreeClass(void);
struct MTClassInfo *Mp4ClassInfo(void);

/* mp4_parse.c */
LONG Mp4EnsureParsed(Object *obj, struct Mp4Inst *inst);
VOID Mp4FreeInst(struct Mp4Inst *inst);

extern Class *Mp4Class;
extern struct Library *MediaTypesBase;

#endif /* MP4_CLASS_H */
