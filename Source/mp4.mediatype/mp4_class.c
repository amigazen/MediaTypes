/*
 * mp4_class.c - BOOPSI mp4.mediatype (container.mediatype subclass).
 *
 * Reference multiplex container: sniff ISO BMFF, enumerate trak via
 * MTM_GETCONTAINERINFO / MTA_ContainerCount.  No sample demux, no
 * decoder, no FastForward clock — those plug in later against the
 * MediaContainerHandle this class publishes.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/alib.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <intuition/gadgetclass.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/containerclass.h>
#include <libraries/mtdecoder.h>
#include <libraries/capabilityclass.h>
#include <libraries/mtinterface.h>
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#include "mp4_class.h"

struct Library *MediaTypesBase;
Class *Mp4Class;

static CONST_STRPTR mp4_mimes[] = {
    "video/mp4",
    "audio/mp4",
    "application/mp4",
    "video/quicktime",
    NULL
};

static struct MTClassEntry mp4_entries[1];
static struct MTClassInfo mp4_mtcinfo;

static MT_BOOPSI_DISPATCH(mp4_dispatch);

static char mp4_class_id[] = "mp4.mediatype";

static LONG __STDARGS__ __SAVE_DS__
mp4_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "ISO BMFF container enumerator";
    info->mengi_Version = "51.0";
    info->mengi_Vendor = "amigazen project";
    info->mengi_Flags = 0;
    info->mengi_Copyright =
        "Copyright (C) 2026 amigazen project";
    info->mengi_SourceURL =
        "https://github.com/amigazen-project";
    info->mengi_License = "AWeb Public License";
    return MTERROR_OK;
}

static struct MTEngineIface mp4_eng_iface = {
    {
        MTIID_ENGINE,
        MTIV_ENGINE,
        (UWORD)sizeof(struct MTEngineIface),
        "engine",
        MIFF_NATIVE,
        NULL
    },
    mp4_eng_getinfo
};

Class *
Mp4MakeClass(void)
{
    Class *cl;

    if (Mp4Class != NULL) {
        return Mp4Class;
    }
    /*
     * Derive from container.mediatype (library root registers the
     * abstract base).  Instance data is Mp4Inst after the super.
     */
    cl = MakeClass(mp4_class_id, CONTAINERMEDIATYPECLASS, NULL,
        sizeof(struct Mp4Inst), 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = mp4_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)mp4_dispatch;
    AddClass(cl);
    Mp4Class = cl;

    mp4_entries[0].mce_Class = cl;
    mp4_entries[0].mce_SuperName = CONTAINERMEDIATYPECLASS;
    mp4_entries[0].mce_MIMEList = mp4_mimes;
    mp4_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_CONTAINER;
    mp4_entries[0].mce_Flags = 0;
    mp4_entries[0].mce_Capabilities = NULL;

    mp4_mtcinfo.mci_Version = 1;
    mp4_mtcinfo.mci_LibVersion = 51;
    mp4_mtcinfo.mci_GearAttnFlags = 0;
    mp4_mtcinfo.mci_GearName = "68000";
    mp4_mtcinfo.mci_NumClasses = 1;
    mp4_mtcinfo.mci_Classes = mp4_entries;
    return cl;
}

VOID
Mp4FreeClass(void)
{
    if (Mp4Class != NULL) {
        RemoveClass(Mp4Class);
        FreeClass(Mp4Class);
        Mp4Class = NULL;
    }
}

struct MTClassInfo *
Mp4ClassInfo(void)
{
    return &mp4_mtcinfo;
}

static ULONG
mp4_fill_track_attrs(struct Mp4Track *tr, ULONG index, struct TagItem *attrs)
{
    struct TagItem *tstate;
    struct TagItem *tag;

    if (tr == NULL) {
        return 0;
    }
    if (attrs == NULL) {
        return 1; /* index exists; caller asked for no fields */
    }
    tstate = attrs;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        switch (tag->ti_Tag) {
        case MCTA_StreamIndex:
            /* Index is an input (value), not a storage pointer. */
            break;
        case MCTA_Path:
            if (tag->ti_Data) {
                *((STRPTR *)tag->ti_Data) = tr->mt_Name;
            }
            break;
        case MCTA_Mime:
            if (tag->ti_Data) {
                *((STRPTR *)tag->ti_Data) = tr->mt_Mime;
            }
            break;
        case MCTA_HandlerType:
            if (tag->ti_Data) {
                *((ULONG *)tag->ti_Data) = tr->mt_Handler;
            }
            break;
        case MCTA_Codec:
            if (tag->ti_Data) {
                *((ULONG *)tag->ti_Data) = tr->mt_Codec;
            }
            break;
        case MCTA_Width:
            if (tag->ti_Data) {
                *((ULONG *)tag->ti_Data) = tr->mt_Width;
            }
            break;
        case MCTA_Height:
            if (tag->ti_Data) {
                *((ULONG *)tag->ti_Data) = tr->mt_Height;
            }
            break;
        case MCTA_Timescale:
            if (tag->ti_Data) {
                *((ULONG *)tag->ti_Data) = tr->mt_Timescale;
            }
            break;
        case MCTA_Duration:
            if (tag->ti_Data) {
                *((ULONG *)tag->ti_Data) = tr->mt_Duration;
            }
            break;
        case MCTA_TrackID:
            if (tag->ti_Data) {
                *((ULONG *)tag->ti_Data) = tr->mt_TrackID;
            }
            break;
        case MCTA_Size:
            if (tag->ti_Data) {
                *((ULONG *)tag->ti_Data) = 0; /* unknown until demux */
            }
            break;
        default:
            break;
        }
    }
    (void)index;
    return 1;
}

static MT_BOOPSI_DISPATCH(mp4_dispatch)
{
    struct Mp4Inst *inst;
    Object *newobj;
    struct mtGetContainerInfo *gci;
    struct opGet *opg;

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
        Mp4FreeInst(inst);
        return DoSuperMethodA(cl, obj, msg);

    case OM_GET:
        opg = (struct opGet *)msg;
        inst = INST_DATA(cl, obj);
        switch (opg->opg_AttrID) {
        case MTA_ContainerHandle:
            if (!Mp4EnsureParsed(obj, inst)) {
                *opg->opg_Storage = 0;
                return 0;
            }
            *opg->opg_Storage = (ULONG)&inst->mi_Handle;
            return 1;
        case MTA_ContainerCount:
            if (!Mp4EnsureParsed(obj, inst)) {
                *opg->opg_Storage = 0;
                return 0;
            }
            *opg->opg_Storage = inst->mi_TrackCount;
            return 1;
        case MTA_PartialReady:
            *opg->opg_Storage = (inst->mi_Parsed && !inst->mi_ParseFailed)
                ? TRUE : FALSE;
            return 1;
        case MTA_SupportedInterfaces:
            *opg->opg_Storage =
                MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_CONTAINER;
            return 1;
        default:
            return DoSuperMethodA(cl, obj, msg);
        }

    case MTM_GETCONTAINERINFO:
        gci = (struct mtGetContainerInfo *)msg;
        inst = INST_DATA(cl, obj);
        if (!Mp4EnsureParsed(obj, inst)) {
            return 0;
        }
        if (gci->mgci_Index >= inst->mi_TrackCount) {
            return 0;
        }
        return mp4_fill_track_attrs(&inst->mi_Tracks[gci->mgci_Index],
            gci->mgci_Index, gci->mgci_Attrs);

    case MTM_OBTAINDECODER:
        /*
         * Container is not a codec.  Track sample decode is FastForward /
         * a future codec.mediatype against NewMTSubstreamObjectA children.
         */
        {
            struct mtObtainDecoder *obt = (struct mtObtainDecoder *)msg;

            if (obt->mtod_Storage != NULL) {
                *obt->mtod_Storage = NULL;
            }
        }
        return 0;

    case MTM_GETINTERFACE:
        {
            struct mtGetInterface *gi = (struct mtGetInterface *)msg;

            if (gi->mtgi_ID == MTIID_ENGINE &&
                gi->mtgi_Version <= MTIV_ENGINE) {
                if (gi->mtgi_Storage != NULL) {
                    *gi->mtgi_Storage = &mp4_eng_iface.meng_If;
                }
                return (ULONG)&mp4_eng_iface.meng_If;
            }
            return DoSuperMethodA(cl, obj, msg);
        }

    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
