/*
 * mpegts_class.c - BOOPSI mpegts.mediatype (Matroska/WebM container MVP).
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
#include <libraries/containerclass.h>
#include <libraries/mtdecoder.h>
#include <libraries/capabilityclass.h>
#include <libraries/mtinterface.h>
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#include "mpegts_class.h"

struct Library *MediaTypesBase;
Class *MpegtsClass;

static CONST_STRPTR mpegts_mimes[] = {
    "video/mp2t",
    "video/MP2T",
    "video/mpegts",
    NULL
};

static struct MTClassEntry mpegts_entries[1];
static struct MTClassInfo mpegts_mtcinfo;
static MT_BOOPSI_DISPATCH(mpegts_dispatch);
static char mpegts_class_id[] = "mpegts.mediatype";

static LONG __STDARGS__ __SAVE_DS__
mpegts_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "MPEG-TS container enumerator";
    info->mengi_Version = "51.0";
    info->mengi_Vendor = "amigazen project";
    info->mengi_Flags = 0;
    info->mengi_Copyright = "Copyright (C) 2026 amigazen project";
    info->mengi_SourceURL = "https://github.com/amigazen-project";
    info->mengi_License = "AWeb Public License";
    return MTERROR_OK;
}

static struct MTEngineIface mpegts_eng_iface = {
    { MTIID_ENGINE, MTIV_ENGINE, (UWORD)sizeof(struct MTEngineIface),
      "engine", MIFF_NATIVE, NULL },
    mpegts_eng_getinfo
};

Class *
MpegtsMakeClass(void)
{
    Class *cl;

    if (MpegtsClass != NULL) {
        return MpegtsClass;
    }
    cl = MakeClass(mpegts_class_id, CONTAINERMEDIATYPECLASS, NULL,
        sizeof(struct TsInst), 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = mpegts_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)mpegts_dispatch;
    AddClass(cl);
    MpegtsClass = cl;

    mpegts_entries[0].mce_Class = cl;
    mpegts_entries[0].mce_SuperName = CONTAINERMEDIATYPECLASS;
    mpegts_entries[0].mce_MIMEList = mpegts_mimes;
    mpegts_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_CONTAINER;
    mpegts_entries[0].mce_Flags = 0;
    mpegts_entries[0].mce_Capabilities = NULL;

    mpegts_mtcinfo.mci_Version = 1;
    mpegts_mtcinfo.mci_LibVersion = 51;
    mpegts_mtcinfo.mci_GearAttnFlags = 0;
    mpegts_mtcinfo.mci_GearName = "68000";
    mpegts_mtcinfo.mci_NumClasses = 1;
    mpegts_mtcinfo.mci_Classes = mpegts_entries;
    return cl;
}

VOID
MpegtsFreeClass(void)
{
    if (MpegtsClass != NULL) {
        RemoveClass(MpegtsClass);
        FreeClass(MpegtsClass);
        MpegtsClass = NULL;
    }
}

struct MTClassInfo *
MpegtsClassInfo(void)
{
    return &mpegts_mtcinfo;
}

static ULONG
mpegts_fill_track_attrs(struct TsTrack *tr, ULONG index, struct TagItem *attrs)
{
    struct TagItem *tstate;
    struct TagItem *tag;

    if (tr == NULL) {
        return 0;
    }
    if (attrs == NULL) {
        return 1;
    }
    tstate = attrs;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        switch (tag->ti_Tag) {
        case MCTA_Path:
            if (tag->ti_Data) *((STRPTR *)tag->ti_Data) = tr->mt_Name;
            break;
        case MCTA_Mime:
            if (tag->ti_Data) *((STRPTR *)tag->ti_Data) = tr->mt_Mime;
            break;
        case MCTA_HandlerType:
            if (tag->ti_Data) *((ULONG *)tag->ti_Data) = tr->mt_Handler;
            break;
        case MCTA_Codec:
            if (tag->ti_Data) *((ULONG *)tag->ti_Data) = tr->mt_Codec;
            break;
        case MCTA_Width:
            if (tag->ti_Data) *((ULONG *)tag->ti_Data) = tr->mt_Width;
            break;
        case MCTA_Height:
            if (tag->ti_Data) *((ULONG *)tag->ti_Data) = tr->mt_Height;
            break;
        case MCTA_Timescale:
            if (tag->ti_Data) *((ULONG *)tag->ti_Data) = tr->mt_Timescale;
            break;
        case MCTA_Duration:
            if (tag->ti_Data) *((ULONG *)tag->ti_Data) = tr->mt_Duration;
            break;
        case MCTA_TrackID:
            if (tag->ti_Data) *((ULONG *)tag->ti_Data) = tr->mt_TrackID;
            break;
        case MCTA_Size:
            if (tag->ti_Data) *((ULONG *)tag->ti_Data) = 0;
            break;
        default:
            break;
        }
    }
    (void)index;
    return 1;
}

static MT_BOOPSI_DISPATCH(mpegts_dispatch)
{
    struct TsInst *inst;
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
        MpegtsFreeInst(inst);
        return DoSuperMethodA(cl, obj, msg);
    case OM_GET:
        opg = (struct opGet *)msg;
        inst = INST_DATA(cl, obj);
        switch (opg->opg_AttrID) {
        case MTA_ContainerHandle:
            if (!MpegtsEnsureParsed(obj, inst)) {
                *opg->opg_Storage = 0;
                return 0;
            }
            *opg->opg_Storage = (ULONG)&inst->mi_Handle;
            return 1;
        case MTA_ContainerCount:
            if (!MpegtsEnsureParsed(obj, inst)) {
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
        if (!MpegtsEnsureParsed(obj, inst) ||
            gci->mgci_Index >= inst->mi_TrackCount) {
            return 0;
        }
        return mpegts_fill_track_attrs(&inst->mi_Tracks[gci->mgci_Index],
            gci->mgci_Index, gci->mgci_Attrs);
    case MTM_OBTAINDECODER:
        {
            struct mtObtainDecoder *obt = (struct mtObtainDecoder *)msg;
            if (obt->mtod_Storage != NULL) *obt->mtod_Storage = NULL;
        }
        return 0;
    case MTM_GETINTERFACE:
        {
            struct mtGetInterface *gi = (struct mtGetInterface *)msg;
            if (gi->mtgi_ID == MTIID_ENGINE &&
                gi->mtgi_Version <= MTIV_ENGINE) {
                if (gi->mtgi_Storage != NULL)
                    *gi->mtgi_Storage = &mpegts_eng_iface.meng_If;
                return (ULONG)&mpegts_eng_iface.meng_If;
            }
            return DoSuperMethodA(cl, obj, msg);
        }
    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
