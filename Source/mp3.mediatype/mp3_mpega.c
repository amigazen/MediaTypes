/*
 * mp3_mpega.c - mpega.library open / bitstream Hook / decode / seek.
 *
 * Prefer MTA_Name → native MPEGA_open(path).  Otherwise spool MTSource
 * into a heap buffer and feed mpega via bs_access (OPEN/READ/SEEK/CLOSE).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <string.h>

#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <utility/hooks.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/mtsource.h>
#include <libraries/mtpcm.h>
#include <libraries/mpega.h>
#include <proto/mpega.h>
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include "mp3_class.h"

struct Library *MPEGABase;

/*
 * Hook runs inside mpega (CALLHOOK: a0=Hook, a2=object, a1=MPEGA_ACCESS).
 * We return the Mp3Inst* as the "fh" object on OPEN.
 */
static ULONG __ASM__ __SAVE_DS__
mp3_bs_hook(
    __REG__(a0, struct Hook *hook),
    __REG__(a2, APTR object),
    __REG__(a1, MPEGA_ACCESS *access))
{
    struct Mp3Inst *inst;

    (void)hook;
    inst = (struct Mp3Inst *)object;

    if (access == NULL) {
        return 0;
    }

    switch (access->func) {
    case MPEGA_BSFUNC_OPEN:
        /*
         * First OPEN: object is NULL; return inst as handle.
         * stream_name is ignored — bytes come from mi_Spool.
         */
        inst = (struct Mp3Inst *)hook->h_Data;
        if (inst == NULL || inst->mi_Spool == NULL) {
            return 0;
        }
        access->data.open.stream_size = (LONG)inst->mi_SpoolLen;
        access->data.open.buffer_size = 0;
        inst->mi_SpoolPos = 0;
        return (ULONG)inst;

    case MPEGA_BSFUNC_READ:
        if (inst == NULL || inst->mi_Spool == NULL) {
            return 0;
        }
        {
            LONG n;
            LONG left;

            n = access->data.read.num_bytes;
            left = (LONG)(inst->mi_SpoolLen - inst->mi_SpoolPos);
            if (n > left) {
                n = left;
            }
            if (n <= 0) {
                return 0;
            }
            CopyMem(inst->mi_Spool + inst->mi_SpoolPos,
                access->data.read.buffer, (ULONG)n);
            inst->mi_SpoolPos += (ULONG)n;
            return (ULONG)n;
        }

    case MPEGA_BSFUNC_SEEK:
        if (inst == NULL) {
            return (ULONG)-1;
        }
        {
            LONG pos;

            pos = access->data.seek.abs_byte_seek_pos;
            if (pos < 0) {
                pos = 0;
            }
            if ((ULONG)pos > inst->mi_SpoolLen) {
                pos = (LONG)inst->mi_SpoolLen;
            }
            inst->mi_SpoolPos = (ULONG)pos;
            return 0;
        }

    case MPEGA_BSFUNC_CLOSE:
        return 0;

    default:
        return 0;
    }
}

static VOID
mp3_init_ctrl(struct Mp3Inst *inst, BOOL use_hook)
{
    memset(&inst->mi_Ctrl, 0, sizeof(inst->mi_Ctrl));
    inst->mi_Ctrl.check_mpeg = 1;
    inst->mi_Ctrl.stream_buffer_size = 0;
    inst->mi_Ctrl.layer_1_2.force_mono = 0;
    inst->mi_Ctrl.layer_1_2.stereo.freq_div = 1;
    inst->mi_Ctrl.layer_1_2.stereo.quality = MPEGA_QUALITY_HIGH;
    inst->mi_Ctrl.layer_1_2.stereo.freq_max = 48000;
    inst->mi_Ctrl.layer_1_2.mono = inst->mi_Ctrl.layer_1_2.stereo;
    inst->mi_Ctrl.layer_3 = inst->mi_Ctrl.layer_1_2;

    if (use_hook) {
        inst->mi_BsHook.h_Entry = (ULONG (*)())mp3_bs_hook;
        inst->mi_BsHook.h_SubEntry = NULL;
        inst->mi_BsHook.h_Data = inst;
        inst->mi_Ctrl.bs_access = &inst->mi_BsHook;
    } else {
        inst->mi_Ctrl.bs_access = NULL;
    }
}

static LONG
mp3_spool_source(struct Mp3Inst *inst, struct MTSource *src)
{
    UBYTE *spool;
    ULONG cap;
    ULONG used;
    ULONG avail;
    APTR win;

    cap = 65536;
    spool = (UBYTE *)AllocVec(cap, MEMF_PUBLIC);
    if (spool == NULL) {
        return FALSE;
    }
    used = 0;
    for (;;) {
        win = PeekMTSource(src, &avail);
        if (win == NULL || avail == 0) {
            break;
        }
        if (used + avail > MP3_SPOOL_MAX) {
            avail = MP3_SPOOL_MAX - used;
            if (avail == 0) {
                break;
            }
        }
        if (used + avail > cap) {
            UBYTE *nbuf;
            ULONG ncap;

            ncap = cap * 2;
            if (ncap < used + avail) {
                ncap = used + avail;
            }
            if (ncap > MP3_SPOOL_MAX) {
                ncap = MP3_SPOOL_MAX;
            }
            nbuf = (UBYTE *)AllocVec(ncap, MEMF_PUBLIC);
            if (nbuf == NULL) {
                FreeVec(spool);
                return FALSE;
            }
            if (used > 0) {
                CopyMem(spool, nbuf, used);
            }
            FreeVec(spool);
            spool = nbuf;
            cap = ncap;
            if (used + avail > cap) {
                avail = cap - used;
            }
        }
        CopyMem(win, spool + used, avail);
        used += avail;
        ConsumeMTSource(src, avail);
        if (used >= MP3_SPOOL_MAX) {
            break;
        }
    }
    inst->mi_Spool = spool;
    inst->mi_SpoolLen = used;
    inst->mi_SpoolPos = 0;
    inst->mi_OwnSpool = TRUE;
    return (used >= 4) ? TRUE : FALSE;
}

static VOID
mp3_fill_stream_info(struct Mp3Inst *inst)
{
    if (inst->mi_Stream == NULL) {
        return;
    }
    inst->mi_DurationMs = inst->mi_Stream->ms_duration;
    inst->mi_SampleRate = inst->mi_Stream->frequency;
    inst->mi_Channels = inst->mi_Stream->channels;
    inst->mi_Bitrate = inst->mi_Stream->bitrate;
    inst->mi_Layer = inst->mi_Stream->layer;
}

LONG
Mp3EnsureOpen(Object *obj, struct Mp3Inst *inst)
{
    ULONG storage;
    STRPTR name;
    struct MTSource *src;
    MPEGA_STREAM *st;

    if (inst == NULL) {
        return FALSE;
    }
    if (inst->mi_Opened && inst->mi_Stream != NULL) {
        return TRUE;
    }
    if (MPEGABase == NULL) {
        return FALSE;
    }

    name = NULL;
    storage = 0;
    if (GetAttr(MTA_Name, obj, &storage) && storage != 0) {
        name = (STRPTR)storage;
    }

    /* Path open — mpega reads the file itself. */
    if (name != NULL && name[0] != '\0') {
        mp3_init_ctrl(inst, FALSE);
        st = MPEGA_open(name, &inst->mi_Ctrl);
        if (st != NULL) {
            inst->mi_Stream = st;
            inst->mi_Path = name;
            inst->mi_Opened = TRUE;
            mp3_fill_stream_info(inst);
            return TRUE;
        }
    }

    /* Fallback: spool MTSource and hook. */
    src = NULL;
    storage = 0;
    if (MediaTypesBase != NULL &&
        GetAttr(MTA_MTSource, obj, &storage) && storage != 0) {
        src = (struct MTSource *)storage;
    }
    if (src == NULL) {
        return FALSE;
    }
    if (!mp3_spool_source(inst, src)) {
        return FALSE;
    }
    mp3_init_ctrl(inst, TRUE);
    /*
     * Filename ignored when bs_access is set; pass a dummy name.
     */
    st = MPEGA_open((char *)"mt:source", &inst->mi_Ctrl);
    if (st == NULL) {
        return FALSE;
    }
    inst->mi_Stream = st;
    inst->mi_Opened = TRUE;
    mp3_fill_stream_info(inst);
    return TRUE;
}

VOID
Mp3Close(struct Mp3Inst *inst)
{
    if (inst == NULL) {
        return;
    }
    if (inst->mi_Stream != NULL && MPEGABase != NULL) {
        MPEGA_close(inst->mi_Stream);
        inst->mi_Stream = NULL;
    }
    if (inst->mi_OwnSpool && inst->mi_Spool != NULL) {
        FreeVec(inst->mi_Spool);
        inst->mi_Spool = NULL;
        inst->mi_OwnSpool = FALSE;
    }
    inst->mi_SpoolLen = 0;
    inst->mi_SpoolPos = 0;
    inst->mi_Opened = FALSE;
}

LONG
Mp3DecodeFrame(struct Mp3Inst *inst, LONG *out_samples)
{
    WORD *pcm[MPEGA_MAX_CHANNELS];
    LONG n;
    ULONG ms;

    if (inst == NULL || inst->mi_Stream == NULL || MPEGABase == NULL) {
        return -1;
    }
    pcm[0] = inst->mi_PcmL;
    pcm[1] = inst->mi_PcmR;
    n = MPEGA_decode_frame(inst->mi_Stream, pcm);
    if (n > 0) {
        inst->mi_PendingSamples = n;
        inst->mi_PendingPos = 0;
        inst->mi_Eof = FALSE;
        if (MPEGA_time(inst->mi_Stream, &ms) == 0) {
            inst->mi_PositionMs = ms;
        }
    } else {
        inst->mi_PendingSamples = 0;
        inst->mi_PendingPos = 0;
        if (n <= 0) {
            inst->mi_Eof = TRUE;
        }
    }
    if (out_samples != NULL) {
        *out_samples = n;
    }
    return n;
}

/*
 * Copy up to max_frames of interleaved S16 into pcm starting at pcm->Frames.
 * Pulls new mpega frames as needed.
 */
LONG
Mp3DecodeIntoPcm(struct Mp3Inst *inst, struct MTPcm *pcm, ULONG max_frames,
    ULONG *got_frames)
{
    ULONG got;
    ULONG ch;
    ULONG room;

    if (got_frames != NULL) {
        *got_frames = 0;
    }
    if (inst == NULL || pcm == NULL || pcm->mtpcm_Data == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (inst->mi_Stream == NULL) {
        return MTERROR_NOTREADY;
    }

    ch = inst->mi_Channels;
    if (ch < 1) {
        ch = 1;
    }
    if (ch > 2) {
        ch = 2;
    }
    if (pcm->mtpcm_Channels == 0) {
        pcm->mtpcm_Channels = (UWORD)ch;
    }
    if (pcm->mtpcm_SampleRate == 0) {
        pcm->mtpcm_SampleRate = (ULONG)inst->mi_SampleRate;
    }
    pcm->mtpcm_Format = MTPCM_FMT_S16;

    got = 0;
    room = 0;
    if (pcm->mtpcm_Capacity > pcm->mtpcm_Frames) {
        room = pcm->mtpcm_Capacity - pcm->mtpcm_Frames;
    }
    if (max_frames < room) {
        room = max_frames;
    }

    while (got < room) {
        LONG need;
        LONG avail;
        LONG i;
        WORD *dst;

        if (inst->mi_PendingPos >= inst->mi_PendingSamples) {
            LONG n;

            n = Mp3DecodeFrame(inst, NULL);
            if (n <= 0) {
                pcm->mtpcm_Flags |= MTPCMF_EOF;
                if (got == 0) {
                    return MTERROR_NOT_ENOUGH_DATA;
                }
                break;
            }
        }

        avail = inst->mi_PendingSamples - inst->mi_PendingPos;
        need = (LONG)(room - got);
        if (need > avail) {
            need = avail;
        }

        dst = pcm->mtpcm_Data + (pcm->mtpcm_Frames + got) * pcm->mtpcm_Channels;
        for (i = 0; i < need; i++) {
            LONG s;

            s = inst->mi_PendingPos + i;
            if (pcm->mtpcm_Channels == 1) {
                dst[i] = inst->mi_PcmL[s];
            } else {
                dst[i * 2] = inst->mi_PcmL[s];
                dst[i * 2 + 1] = (inst->mi_Channels > 1)
                    ? inst->mi_PcmR[s] : inst->mi_PcmL[s];
            }
        }
        inst->mi_PendingPos += need;
        got += (ULONG)need;
    }

    pcm->mtpcm_Frames += got;
    if (got_frames != NULL) {
        *got_frames = got;
    }
    return MTERROR_OK;
}
