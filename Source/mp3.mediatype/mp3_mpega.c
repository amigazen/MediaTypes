/*
 * mp3_mpega.c - mpega.library open / bitstream Hook / decode / seek.
 *
 * Prefer MTA_Name → native MPEGA_open(path) with a bounded stream buffer.
 * Otherwise feed mpega via bs_access from a fixed-size encoded window
 * filled progressively from MTSource (Peek/Consume/Wait) — never spool
 * the whole MP3 into a second heap buffer (datatypes-style).
 *
 * PCM path is frame-at-a-time into a host MTPcm of a few seconds; the
 * host drains and resets mtpcm_Frames rather than decoding the album
 * into one RAM buffer.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/utility.h>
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

#include <mediatypes/mt_amiga.h>
#include "mp3_class.h"

struct Library *MPEGABase;

/*
 * Pull more encoded bytes into the window until it covers [abs_need_end)
 * or EOF.  Slides the window forward so it never exceeds mi_WinCap.
 */
static LONG
mp3_win_fill(struct Mp3Inst *inst, ULONG abs_need_end)
{
    ULONG drop;
    ULONG room;
    ULONG avail;
    APTR win;
    ULONG got;
    ULONG want;

    if (inst == NULL || inst->mi_Win == NULL || inst->mi_Source == NULL) {
        return FALSE;
    }

    /* Drop bytes already behind the read cursor to make room. */
    if (inst->mi_AbsPos > inst->mi_WinStart) {
        drop = inst->mi_AbsPos - inst->mi_WinStart;
        if (drop > inst->mi_WinLen) {
            drop = inst->mi_WinLen;
        }
        if (drop > 0) {
            if (drop < inst->mi_WinLen) {
                CopyMem(inst->mi_Win + drop, inst->mi_Win,
                    inst->mi_WinLen - drop);
            }
            inst->mi_WinStart += drop;
            inst->mi_WinLen -= drop;
        }
    }

    while (inst->mi_WinStart + inst->mi_WinLen < abs_need_end) {
        if (inst->mi_SrcEof) {
            break;
        }
        room = inst->mi_WinCap - inst->mi_WinLen;
        if (room == 0) {
            /*
             * Need data past a full window that still starts at AbsPos —
             * slide one MPEG frame-ish chunk even if AbsPos == WinStart
             * (mpega sometimes peeks ahead).  Keep at least half.
             */
            drop = inst->mi_WinCap / 2;
            if (drop == 0) {
                return FALSE;
            }
            CopyMem(inst->mi_Win + drop, inst->mi_Win, inst->mi_WinLen - drop);
            inst->mi_WinStart += drop;
            inst->mi_WinLen -= drop;
            room = inst->mi_WinCap - inst->mi_WinLen;
        }

        want = room;
        if (MediaTypesBase == NULL) {
            return FALSE;
        }
        if (WaitMTSource(inst->mi_Source, 1, MTWAIT_CAN_BLOCK) < 0) {
            inst->mi_SrcEof = TRUE;
            break;
        }
        win = PeekMTSource(inst->mi_Source, &avail);
        if (win == NULL || avail == 0) {
            inst->mi_SrcEof = TRUE;
            break;
        }
        got = avail;
        if (got > want) {
            got = want;
        }
        CopyMem(win, inst->mi_Win + inst->mi_WinLen, got);
        ConsumeMTSource(inst->mi_Source, got);
        inst->mi_WinLen += got;
    }

    return (inst->mi_WinStart + inst->mi_WinLen > inst->mi_AbsPos)
        ? TRUE : FALSE;
}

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
         * Bytes come from the sliding window / caller memory view.
         */
        inst = (struct Mp3Inst *)hook->h_Data;
        if (inst == NULL || inst->mi_Win == NULL) {
            return 0;
        }
        access->data.open.stream_size = (LONG)inst->mi_StreamSize;
        access->data.open.buffer_size = (LONG)MP3_ENC_WINDOW;
        inst->mi_AbsPos = 0;
        return (ULONG)inst;

    case MPEGA_BSFUNC_READ:
        if (inst == NULL || inst->mi_Win == NULL) {
            return 0;
        }
        {
            LONG n;
            LONG left;
            ULONG end;
            ULONG off;

            n = access->data.read.num_bytes;
            if (n <= 0) {
                return 0;
            }
            end = inst->mi_AbsPos + (ULONG)n;
            if (inst->mi_Source != NULL) {
                if (!mp3_win_fill(inst, end)) {
                    /* May still have a partial window. */
                }
            }
            if (inst->mi_AbsPos < inst->mi_WinStart) {
                return 0;
            }
            off = inst->mi_AbsPos - inst->mi_WinStart;
            if (off >= inst->mi_WinLen) {
                return 0;
            }
            left = (LONG)(inst->mi_WinLen - off);
            if (n > left) {
                n = left;
            }
            if (n <= 0) {
                return 0;
            }
            CopyMem(inst->mi_Win + off, access->data.read.buffer, (ULONG)n);
            inst->mi_AbsPos += (ULONG)n;
            return (ULONG)n;
        }

    case MPEGA_BSFUNC_SEEK:
        if (inst == NULL) {
            return (ULONG)-1;
        }
        {
            LONG pos;
            ULONG upos;

            pos = access->data.seek.abs_byte_seek_pos;
            if (pos < 0) {
                pos = 0;
            }
            upos = (ULONG)pos;
            if (inst->mi_StreamSize != 0 && upos > inst->mi_StreamSize) {
                upos = inst->mi_StreamSize;
            }

            /*
             * Forward seek or within window: set AbsPos and fill.
             * Backward seek past the window start is only possible when
             * mi_Win covers the whole stream (caller memory view).
             */
            if (upos < inst->mi_WinStart) {
                if (inst->mi_Source != NULL) {
                    /* Progressive stream — cannot rewind MTSource. */
                    return (ULONG)-1;
                }
                /* Whole-buffer view (MTST_MEMORY): just reposition. */
                inst->mi_AbsPos = upos;
                return 0;
            }
            inst->mi_AbsPos = upos;
            if (inst->mi_Source != NULL) {
                if (!mp3_win_fill(inst, upos + 1)) {
                    /* EOF seek is ok — AbsPos at end. */
                }
            }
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
    MT_Clear(&inst->mi_Ctrl, sizeof(inst->mi_Ctrl));
    inst->mi_Ctrl.check_mpeg = 1;
    /* Bound mpega's own read-ahead — do not leave 0 (implementation-defined). */
    inst->mi_Ctrl.stream_buffer_size = (LONG)MP3_ENC_WINDOW;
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

/*
 * Prepare encoded input for the hook without duplicating a whole file:
 *  - If MTSource already shows the full blob in one Peek (typical
 *    MTST_MEMORY), reference that view — no second AllocVec copy.
 *  - Else allocate a fixed MP3_ENC_WINDOW and pull on demand.
 */
static LONG
mp3_prepare_window(Object *obj, struct Mp3Inst *inst, struct MTSource *src)
{
    ULONG storage;
    ULONG stype;
    ULONG avail;
    APTR peek;

    inst->mi_Source = src;
    inst->mi_WinStart = 0;
    inst->mi_WinLen = 0;
    inst->mi_AbsPos = 0;
    inst->mi_SrcEof = FALSE;
    inst->mi_StreamSize = 0;

    stype = MTST_STREAM;
    storage = 0;
    if (GetAttr(MTA_SourceType, obj, &storage)) {
        stype = storage;
    }
    storage = 0;
    if (GetAttr(MTA_TotalSize, obj, &storage) && storage != 0) {
        inst->mi_StreamSize = storage;
    }
    storage = 0;
    if (GetAttr(MTA_SourceSize, obj, &storage) && storage != 0 &&
        inst->mi_StreamSize == 0) {
        inst->mi_StreamSize = storage;
    }

    peek = NULL;
    avail = 0;
    if (src != NULL && MediaTypesBase != NULL) {
        peek = PeekMTSource(src, &avail);
    }

    /*
     * Full contiguous view already in caller/MTSource memory — use it in
     * place.  Do not AllocVec a second whole-file spool.  PCM still
     * streams in a few-second MTPcm via DecodeFrames.
     */
    if (peek != NULL && avail >= 4 &&
        (stype == MTST_MEMORY ||
         (inst->mi_StreamSize != 0 && avail >= inst->mi_StreamSize))) {
        if (inst->mi_StreamSize == 0) {
            inst->mi_StreamSize = avail;
        }
        inst->mi_Win = (UBYTE *)peek;
        inst->mi_WinCap = avail;
        inst->mi_WinLen = (avail < inst->mi_StreamSize)
            ? avail : inst->mi_StreamSize;
        inst->mi_WinStart = 0;
        inst->mi_OwnWin = FALSE;
        inst->mi_Source = NULL; /* no Consume; random-access in place */
        return TRUE;
    }

    if (src == NULL) {
        return FALSE;
    }

    inst->mi_Win = (UBYTE *)AllocVec(MP3_ENC_WINDOW, MEMF_PUBLIC | MEMF_CLEAR);
    if (inst->mi_Win == NULL) {
        return FALSE;
    }
    inst->mi_WinCap = MP3_ENC_WINDOW;
    inst->mi_OwnWin = TRUE;
    inst->mi_Source = src;

    /* Prefill a little so MPEGA_open can sniff headers. */
    if (!mp3_win_fill(inst, 4096UL)) {
        if (inst->mi_WinLen < 4) {
            FreeVec(inst->mi_Win);
            inst->mi_Win = NULL;
            inst->mi_OwnWin = FALSE;
            return FALSE;
        }
    }
    return TRUE;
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

    /* Path open — mpega reads the file with a bounded stream buffer. */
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

    /* Progressive / memory: fixed window + bs_access Hook. */
    src = NULL;
    storage = 0;
    if (MediaTypesBase != NULL &&
        GetAttr(MTA_MTSource, obj, &storage) && storage != 0) {
        src = (struct MTSource *)storage;
    }
    if (src == NULL) {
        return FALSE;
    }
    if (!mp3_prepare_window(obj, inst, src)) {
        return FALSE;
    }
    mp3_init_ctrl(inst, TRUE);
    /*
     * Filename ignored when bs_access is set; pass a dummy name.
     */
    st = MPEGA_open((char *)"mt:source", &inst->mi_Ctrl);
    if (st == NULL) {
        if (inst->mi_OwnWin && inst->mi_Win != NULL) {
            FreeVec(inst->mi_Win);
            inst->mi_Win = NULL;
            inst->mi_OwnWin = FALSE;
        }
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
    if (inst->mi_OwnWin && inst->mi_Win != NULL) {
        FreeVec(inst->mi_Win);
    }
    inst->mi_Win = NULL;
    inst->mi_OwnWin = FALSE;
    inst->mi_WinCap = 0;
    inst->mi_WinLen = 0;
    inst->mi_WinStart = 0;
    inst->mi_AbsPos = 0;
    inst->mi_Source = NULL;
    inst->mi_StreamSize = 0;
    inst->mi_SrcEof = FALSE;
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
 * Pulls new mpega frames as needed.  Does not grow PCM — host uses a few
 * seconds of Capacity, drains, sets Frames=0, and calls again.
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
