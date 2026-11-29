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

/*
 * Encoded bitwindow — ~4s at 128 kbps.  Never grows to whole-file size.
 * mpega.library stream_buffer_size uses the same bound on path opens.
 */
#define MP3_ENC_WINDOW          (64UL * 1024UL)
/* Default PCM hold: a few seconds; hosts drain/reset Frames and refill. */
#define MP3_PCM_DEFAULT_SECS    2UL
#define MP3_PCM_MAX_DEFAULT     (48000UL * MP3_PCM_DEFAULT_SECS)

struct Mp3Inst
{
    MPEGA_STREAM       *mi_Stream;
    MPEGA_CTRL          mi_Ctrl;
    struct Hook         mi_BsHook;
    struct MTSource    *mi_Source;      /* progressive Peek/Consume path */
    UBYTE              *mi_Win;         /* fixed MP3_ENC_WINDOW (or caller mem) */
    ULONG               mi_WinCap;      /* allocated / referenced capacity */
    ULONG               mi_WinStart;    /* absolute stream offset of mi_Win[0] */
    ULONG               mi_WinLen;      /* valid bytes in window */
    ULONG               mi_AbsPos;      /* next absolute byte mpega will read */
    ULONG               mi_StreamSize;  /* 0 if unknown (live stream) */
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
    BOOL                mi_OwnWin;      /* FreeVec mi_Win on close */
    BOOL                mi_SrcEof;      /* MTSource reached EOF */
    BOOL                mi_Eof;         /* decoder EOF */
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
