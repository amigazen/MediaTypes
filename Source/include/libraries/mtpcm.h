/*
 * mtpcm.h - Canonical PCM buffer for soundtrack.mediatype (V51).
 *
 * Analogue of MTImage for audio: decode / convert / preview-host paths
 * share one interleaved signed-16 layout.  Hold a few seconds of frames
 * (MTPA_Capacity); drain, reset mtpcm_Frames, refill — do not size this
 * to the whole track.  AHI / FastForward sinks pull frames; they do not
 * own the codec.
 */

#ifndef LIBRARIES_MTPCM_H
#define LIBRARIES_MTPCM_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef EXEC_SEMAPHORES_H
#include <exec/semaphores.h>
#endif
#ifndef EXEC_TASKS_H
#include <exec/tasks.h>
#endif
#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif
#ifndef INTUITION_CLASSUSR_H
#include <intuition/classusr.h>
#endif

/* Interleaved native-endian signed 16-bit (Amiga WORD). */
#define MTPCM_FMT_S16       1

#define MTPCMF_COMPLETE     (1L<<0)  /* buffer filled to end-of-stream */
#define MTPCMF_EOF          (1L<<1)

struct MTPcm
{
    struct SignalSemaphore mtpcm_Lock;
    LONG                   mtpcm_RefCount;
    struct Task           *mtpcm_Owner;
    ULONG                  mtpcm_SampleRate;
    UWORD                  mtpcm_Channels;   /* 1 or 2 */
    UWORD                  mtpcm_Format;     /* MTPCM_FMT_* */
    ULONG                  mtpcm_Frames;     /* frames currently valid */
    ULONG                  mtpcm_Capacity;   /* allocated frames */
    ULONG                  mtpcm_Flags;      /* MTPCMF_* */
    WORD                  *mtpcm_Data;       /* interleaved: L,R,L,R,… */
    ULONG                  mtpcm_Bytes;      /* Capacity * Channels * 2 */
    Object                *mtpcm_Object;     /* may be NULL */
};

#define MTPA_Dummy          (TAG_USER+0x2800)
#define MTPA_SampleRate     (MTPA_Dummy+1)   /* ULONG */
#define MTPA_Channels       (MTPA_Dummy+2)   /* ULONG 1..2 */
#define MTPA_Capacity       (MTPA_Dummy+3)   /* ULONG frames */
#define MTPA_Object         (MTPA_Dummy+4)   /* Object * */

#endif /* LIBRARIES_MTPCM_H */
