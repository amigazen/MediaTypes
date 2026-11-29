/*
 * mp3_class.c - BOOPSI mp3.mediatype (soundtrack + mpega.library).
 *
 * Catalog: duration / rate / channels / bitrate via OM_GET after open.
 * Decode: frame-at-a-time into a few-seconds MTPcm (host drains / resets
 * Frames).  Encoded side uses a bounded window — see mp3_mpega.c.
 * MTM_TRIGGER: PLAY/PAUSE/STOP/SEEK (seek via MPEGA_seek; no AHI clock).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/alib.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/soundtrackclass.h>
#include <libraries/capabilityclass.h>
#include <libraries/mtinterface.h>
#include <libraries/mtpcm.h>
#include <libraries/mpega.h>
#include <proto/mpega.h>
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#include "mp3_class.h"

struct Library *MediaTypesBase;
Class *Mp3Class;

/* ---- MTIID_SOUNDTRACK vectors ------------------------------------------- */

static LONG __STDARGS__ __SAVE_DS__
mp3_mts_open(struct MTSoundtrackIface *self, Object *o, struct TagItem *tags)
{
    struct Mp3Inst *inst;

    (void)self;
    (void)tags;
    if (Mp3Class == NULL || o == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    inst = INST_DATA(Mp3Class, o);
    if (!Mp3EnsureOpen(o, inst)) {
        return MTERROR_COULDNT_OPEN;
    }
    return MTERROR_OK;
}

static LONG __STDARGS__ __SAVE_DS__
mp3_mts_getinfo(struct MTSoundtrackIface *self, Object *o,
    struct MTSoundtrackInfo *info)
{
    struct Mp3Inst *inst;

    (void)self;
    if (info == NULL || o == NULL || Mp3Class == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    inst = INST_DATA(Mp3Class, o);
    if (!Mp3EnsureOpen(o, inst)) {
        return MTERROR_COULDNT_OPEN;
    }
    info->mtsi_SampleRate = (ULONG)inst->mi_SampleRate;
    info->mtsi_Channels = (UWORD)inst->mi_Channels;
    info->mtsi_Bits = 16;
    info->mtsi_DurationMs = inst->mi_DurationMs;
    info->mtsi_Bitrate = (ULONG)inst->mi_Bitrate;
    info->mtsi_Flags = inst->mi_Flags;
    info->mtsi_Format = MTPCM_FMT_S16;
    return MTERROR_OK;
}

static LONG __STDARGS__ __SAVE_DS__
mp3_mts_seek(struct MTSoundtrackIface *self, Object *o, ULONG ms)
{
    struct Mp3Inst *inst;

    (void)self;
    if (o == NULL || Mp3Class == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    inst = INST_DATA(Mp3Class, o);
    if (!Mp3EnsureOpen(o, inst) || inst->mi_Stream == NULL || MPEGABase == NULL) {
        return MTERROR_NOTREADY;
    }
    if (MPEGA_seek(inst->mi_Stream, ms) != 0) {
        return MTERROR_INVALID_DATA;
    }
    inst->mi_PositionMs = ms;
    inst->mi_PendingSamples = 0;
    inst->mi_PendingPos = 0;
    inst->mi_Eof = FALSE;
    return MTERROR_OK;
}

static LONG __STDARGS__ __SAVE_DS__
mp3_mts_decode_frames(struct MTSoundtrackIface *self, Object *o,
    struct MTPcm *pcm, ULONG max_frames, ULONG *got_frames)
{
    struct Mp3Inst *inst;

    (void)self;
    if (o == NULL || Mp3Class == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    inst = INST_DATA(Mp3Class, o);
    if (!Mp3EnsureOpen(o, inst)) {
        return MTERROR_COULDNT_OPEN;
    }
    return Mp3DecodeIntoPcm(inst, pcm, max_frames, got_frames);
}

static struct MTPcm * __STDARGS__ __SAVE_DS__
mp3_mts_obtain_pcm(struct MTSoundtrackIface *self, Object *o,
    struct TagItem *tags)
{
    struct Mp3Inst *inst;
    struct MTPcm *pcm;
    struct TagItem *ti;
    ULONG rate;
    ULONG ch;
    ULONG cap;
    ULONG defcap;
    ULONG bytes;

    (void)self;
    if (o == NULL || Mp3Class == NULL) {
        return NULL;
    }
    inst = INST_DATA(Mp3Class, o);
    if (!Mp3EnsureOpen(o, inst)) {
        return NULL;
    }

    rate = GetTagData(MTPA_SampleRate, (ULONG)inst->mi_SampleRate, tags);
    ch = GetTagData(MTPA_Channels, (ULONG)inst->mi_Channels, tags);
    if (rate < 8000UL) {
        rate = 44100UL;
    }
    /*
     * Default: a few seconds of interleaved S16 — enough for preview /
     * convert chunking.  Hosts that need a different hold size pass
     * MTPA_Capacity explicitly (still frame-stream; do not size to the
     * whole track unless the caller truly wants that).
     */
    defcap = rate * MP3_PCM_DEFAULT_SECS;
    if (defcap > MP3_PCM_MAX_DEFAULT) {
        defcap = MP3_PCM_MAX_DEFAULT;
    }
    ti = (tags != NULL) ? FindTagItem(MTPA_Capacity, tags) : NULL;
    if (ti != NULL) {
        cap = ti->ti_Data;
    } else {
        cap = defcap;
    }
    if (ch < 1) {
        ch = 1;
    }
    if (ch > 2) {
        ch = 2;
    }
    if (cap < 1) {
        cap = 1;
    }

    bytes = cap * ch * sizeof(WORD);
    pcm = (struct MTPcm *)AllocVec(sizeof(*pcm) + bytes, MEMF_PUBLIC | MEMF_CLEAR);
    if (pcm == NULL) {
        return NULL;
    }
    InitSemaphore(&pcm->mtpcm_Lock);
    pcm->mtpcm_RefCount = 1;
    pcm->mtpcm_Owner = FindTask(NULL);
    pcm->mtpcm_SampleRate = rate;
    pcm->mtpcm_Channels = (UWORD)ch;
    pcm->mtpcm_Format = MTPCM_FMT_S16;
    pcm->mtpcm_Capacity = cap;
    pcm->mtpcm_Frames = 0;
    pcm->mtpcm_Bytes = bytes;
    pcm->mtpcm_Data = (WORD *)(pcm + 1);
    pcm->mtpcm_Object = o;
    return pcm;
}

static VOID __STDARGS__ __SAVE_DS__
mp3_mts_release_pcm(struct MTSoundtrackIface *self, struct MTPcm *pcm)
{
    (void)self;
    if (pcm == NULL) {
        return;
    }
    FreeVec(pcm);
}

static LONG __STDARGS__ __SAVE_DS__
mp3_mts_preview_start(struct MTSoundtrackIface *self, Object *o,
    struct TagItem *tags)
{
    struct Mp3Inst *inst;
    LONG err;

    (void)tags;
    err = mp3_mts_seek(self, o, 0);
    if (err != MTERROR_OK) {
        return err;
    }
    inst = INST_DATA(Mp3Class, o);
    inst->mi_Flags |= SOUNDTRACKF_PLAYING;
    inst->mi_Flags &= ~SOUNDTRACKF_PAUSED;
    /*
     * Host drains mts_DecodeFrames to AHI (or a test sink).  Plugin does
     * not open ahi.device here — keeps soundtrack codecs device-agnostic.
     */
    return MTERROR_OK;
}

static LONG __STDARGS__ __SAVE_DS__
mp3_mts_preview_stop(struct MTSoundtrackIface *self, Object *o)
{
    struct Mp3Inst *inst;

    (void)self;
    if (o == NULL || Mp3Class == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    inst = INST_DATA(Mp3Class, o);
    inst->mi_Flags &= ~(SOUNDTRACKF_PLAYING | SOUNDTRACKF_PAUSED);
    return MTERROR_OK;
}

static struct MTSoundtrackIface mp3_snd_iface = {
    {
        MTIID_SOUNDTRACK,
        MTIV_SOUNDTRACK,
        (UWORD)sizeof(struct MTSoundtrackIface),
        "soundtrack",
        MIFF_NATIVE,
        NULL
    },
    mp3_mts_open,
    mp3_mts_getinfo,
    mp3_mts_seek,
    mp3_mts_decode_frames,
    mp3_mts_obtain_pcm,
    mp3_mts_release_pcm,
    mp3_mts_preview_start,
    mp3_mts_preview_stop
};

static CONST_STRPTR mp3_mimes[] = {
    "audio/mpeg",
    "audio/mp3",
    "audio/x-mpeg",
    "audio/mpeg3",
    NULL
};

static struct MTClassEntry mp3_entries[1];
static struct MTClassInfo mp3_mtcinfo;
static MT_BOOPSI_DISPATCH(mp3_dispatch);
static char mp3_class_id[] = "mp3.mediatype";

static LONG __STDARGS__ __SAVE_DS__
mp3_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "mpega.library MPEG audio";
    info->mengi_Version = "51.0";
    info->mengi_Vendor = "amigazen project / mpega.library";
    info->mengi_Flags = 0;
    info->mengi_Copyright =
        "mpega.library: Ján Zahurančík et al.; "
        "mediatype Copyright (C) 2026 amigazen project";
    info->mengi_SourceURL = "https://github.com/amigazen-project";
    info->mengi_License = "AWeb Public License";
    return MTERROR_OK;
}

static struct MTEngineIface mp3_eng_iface = {
    { MTIID_ENGINE, MTIV_ENGINE, (UWORD)sizeof(struct MTEngineIface),
      "engine", MIFF_NATIVE, NULL },
    mp3_eng_getinfo
};

Class *
Mp3MakeClass(void)
{
    Class *cl;

    if (Mp3Class != NULL) {
        return Mp3Class;
    }
    cl = MakeClass(mp3_class_id, SOUNDTRACKMEDIATYPECLASS, NULL,
        sizeof(struct Mp3Inst), 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = mp3_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)mp3_dispatch;
    AddClass(cl);
    Mp3Class = cl;

    mp3_entries[0].mce_Class = cl;
    mp3_entries[0].mce_SuperName = SOUNDTRACKMEDIATYPECLASS;
    mp3_entries[0].mce_MIMEList = mp3_mimes;
    mp3_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_TIMELINE;
    mp3_entries[0].mce_Flags = 0;
    mp3_entries[0].mce_Capabilities = NULL;

    mp3_mtcinfo.mci_Version = 1;
    mp3_mtcinfo.mci_LibVersion = 51;
    mp3_mtcinfo.mci_GearAttnFlags = 0;
    mp3_mtcinfo.mci_GearName = "68000";
    mp3_mtcinfo.mci_NumClasses = 1;
    mp3_mtcinfo.mci_Classes = mp3_entries;
    return cl;
}

VOID
Mp3FreeClass(void)
{
    if (Mp3Class != NULL) {
        RemoveClass(Mp3Class);
        FreeClass(Mp3Class);
        Mp3Class = NULL;
    }
}

struct MTClassInfo *
Mp3ClassInfo(void)
{
    return &mp3_mtcinfo;
}

static ULONG
mp3_trigger(Object *obj, struct Mp3Inst *inst, ULONG fn, APTR data)
{
    if (inst == NULL) {
        return 0;
    }
    if (!Mp3EnsureOpen(obj, inst)) {
        return 0;
    }
    switch (fn) {
    case MTM_PLAY:
        inst->mi_Flags |= SOUNDTRACKF_PLAYING;
        inst->mi_Flags &= ~SOUNDTRACKF_PAUSED;
        return 1;
    case MTM_PAUSE:
        inst->mi_Flags |= SOUNDTRACKF_PAUSED;
        return 1;
    case MTM_RESUME:
        inst->mi_Flags |= SOUNDTRACKF_PLAYING;
        inst->mi_Flags &= ~SOUNDTRACKF_PAUSED;
        return 1;
    case MTM_STOP:
        inst->mi_Flags &= ~(SOUNDTRACKF_PLAYING | SOUNDTRACKF_PAUSED);
        if (MPEGABase != NULL && inst->mi_Stream != NULL) {
            MPEGA_seek(inst->mi_Stream, 0);
        }
        inst->mi_PositionMs = 0;
        inst->mi_PendingSamples = 0;
        inst->mi_PendingPos = 0;
        inst->mi_Eof = FALSE;
        return 1;
    case MTM_SEEK:
        if (data != NULL && MPEGABase != NULL && inst->mi_Stream != NULL) {
            ULONG ms;

            ms = *((ULONG *)data);
            if (MPEGA_seek(inst->mi_Stream, ms) == 0) {
                inst->mi_PositionMs = ms;
                inst->mi_PendingSamples = 0;
                inst->mi_PendingPos = 0;
                inst->mi_Eof = FALSE;
                return 1;
            }
        }
        return 0;
    default:
        return 0;
    }
}

static MT_BOOPSI_DISPATCH(mp3_dispatch)
{
    struct Mp3Inst *inst;
    Object *newobj;
    struct opGet *opg;
    struct mtTrigger *tr;

    switch (msg->MethodID) {
    case OM_NEW:
        newobj = (Object *)DoSuperMethodA(cl, obj, msg);
        if (newobj != NULL) {
            inst = INST_DATA(cl, newobj);
            MT_Clear(inst, sizeof(*inst));
        }
        return (ULONG)newobj;

    case OM_DISPOSE:
        inst = INST_DATA(cl, obj);
        Mp3Close(inst);
        return DoSuperMethodA(cl, obj, msg);

    case OM_GET:
        opg = (struct opGet *)msg;
        inst = INST_DATA(cl, obj);
        if (!Mp3EnsureOpen(obj, inst)) {
            /* Still answer SupportedInterfaces without a stream. */
            if (opg->opg_AttrID == MTA_SupportedInterfaces) {
                *opg->opg_Storage =
                    MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_TIMELINE;
                return 1;
            }
            return DoSuperMethodA(cl, obj, msg);
        }
        switch (opg->opg_AttrID) {
        /* SDTA_* aliases MDTA_* — one case each (SAS/C rejects duplicates). */
        case SDTA_Duration:
            *opg->opg_Storage = inst->mi_DurationMs;
            return 1;
        case SDTA_CurrentPosition:
            *opg->opg_Storage = inst->mi_PositionMs;
            return 1;
        case SDTA_SampleRate:
            *opg->opg_Storage = (ULONG)inst->mi_SampleRate;
            return 1;
        case SDTA_Channels:
            *opg->opg_Storage = (ULONG)inst->mi_Channels;
            return 1;
        case SDTA_Bitrate:
            *opg->opg_Storage = (ULONG)inst->mi_Bitrate;
            return 1;
        case SDTA_Layer:
            *opg->opg_Storage = (ULONG)inst->mi_Layer;
            return 1;
        case SDTA_Flags:
            *opg->opg_Storage = inst->mi_Flags;
            return 1;
        case MTA_PartialReady:
            *opg->opg_Storage = inst->mi_Opened ? TRUE : FALSE;
            return 1;
        case MTA_SupportedInterfaces:
            *opg->opg_Storage =
                MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_TIMELINE;
            return 1;
        default:
            return DoSuperMethodA(cl, obj, msg);
        }

    case MTM_TRIGGER:
        tr = (struct mtTrigger *)msg;
        inst = INST_DATA(cl, obj);
        return mp3_trigger(obj, inst, tr->mtt_Function, tr->mtt_Data);

    case MTM_GETINTERFACE:
        {
            struct mtGetInterface *gi = (struct mtGetInterface *)msg;

            if (gi->mtgi_ID == MTIID_ENGINE &&
                gi->mtgi_Version <= MTIV_ENGINE) {
                if (gi->mtgi_Storage != NULL) {
                    *gi->mtgi_Storage = &mp3_eng_iface.meng_If;
                }
                return (ULONG)&mp3_eng_iface.meng_If;
            }
            if (gi->mtgi_ID == MTIID_SOUNDTRACK &&
                gi->mtgi_Version <= MTIV_SOUNDTRACK) {
                if (gi->mtgi_Storage != NULL) {
                    *gi->mtgi_Storage = &mp3_snd_iface.mts_If;
                }
                return (ULONG)&mp3_snd_iface.mts_If;
            }
            return DoSuperMethodA(cl, obj, msg);
        }

    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
