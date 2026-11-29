/*
 * mp3_class.h - MPEG audio soundtrack.mediatype (mpega.library backend).
 */

#ifndef MP3_CLASS_H
#define MP3_CLASS_H

#include <dos/dos.h>
#include <utility/hooks.h>
#include <intuition/classes.h>
#include <libraries/mediatypes.h>
#include <libraries/mtclassinfo.h>
#include <libraries/soundtrackclass.h>
#include <libraries/mtpcm.h>
#include <libraries/mpega.h>

#ifndef MTI_IDENTITY
#define MTI_IDENTITY        (1L<<0)
#define MTI_SOURCE          (1L<<1)
#define MTI_METADATA        (1L<<2)
#define MTI_TIMELINE        (1L<<5)
#endif

#define MP3_SPOOL_MAX       (8UL * 1024UL * 1024UL)

struct Mp3Inst
{
    MPEGA_STREAM       *mi_Stream;
    MPEGA_CTRL          mi_Ctrl;
    struct Hook         mi_BsHook;
    UBYTE              *mi_Spool;
    ULONG               mi_SpoolLen;
    ULONG               mi_SpoolPos;
    STRPTR              mi_Path;        /* borrowed MTA_Name if any */
    ULONG               mi_Flags;       /* SOUNDTRACKF_* */
    ULONG               mi_DurationMs;
    ULONG               mi_PositionMs;
    LONG                mi_SampleRate;
    WORD                mi_Channels;
    WORD                mi_Bitrate;
    WORD                mi_Layer;
    WORD                mi_PcmL[MPEGA_PCM_SIZE];
    WORD                mi_PcmR[MPEGA_PCM_SIZE];
    LONG                mi_PendingSamples; /* leftover from last frame */
    LONG                mi_PendingPos;     /* next sample index to copy */
    BOOL                mi_Opened;
    BOOL                mi_OwnSpool;
    BOOL                mi_Eof;
};

Class *Mp3MakeClass(void);
VOID Mp3FreeClass(void);
struct MTClassInfo *Mp3ClassInfo(void);

LONG Mp3EnsureOpen(Object *obj, struct Mp3Inst *inst);
VOID Mp3Close(struct Mp3Inst *inst);
LONG Mp3DecodeFrame(struct Mp3Inst *inst, LONG *out_samples);
LONG Mp3DecodeIntoPcm(struct Mp3Inst *inst, struct MTPcm *pcm,
    ULONG max_frames, ULONG *got_frames);

extern Class *Mp3Class;
extern struct Library *MediaTypesBase;
extern struct Library *MPEGABase;

#endif
