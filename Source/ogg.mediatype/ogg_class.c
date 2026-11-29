/*
 * ogg_class.c - BOOPSI ogg.mediatype (Ogg container MVP).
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
#include "ogg_class.h"

struct Library *MediaTypesBase;
Class *OggClass;

static CONST_STRPTR ogg_mimes[] = {
    "application/ogg",
    "audio/ogg",
    "video/ogg",
    NULL
};

static struct MTClassEntry ogg_entries[1];
static struct MTClassInfo ogg_mtcinfo;
static MT_BOOPSI_DISPATCH(ogg_dispatch);
static char ogg_class_id[] = "ogg.mediatype";

static LONG __STDARGS__ __SAVE_DS__
ogg_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "Ogg container enumerator";
    info->mengi_Version = "51.0";
    info->mengi_Vendor = "amigazen project";
    info->mengi_Flags = 0;
    info->mengi_Copyright = "Copyright (C) 2026 amigazen project";
    info->mengi_SourceURL = "https://github.com/amigazen-project";
    info->mengi_License = "AWeb Public License";
    return MTERROR_OK;
}

static struct MTEngineIface ogg_eng_iface = {
    { MTIID_ENGINE, MTIV_ENGINE, (UWORD)sizeof(struct MTEngineIface),
      "engine", MIFF_NATIVE, NULL },
    ogg_eng_getinfo
};

Class *
OggMakeClass(void)
{
    Class *cl;

    if (OggClass != NULL) {
        return OggClass;
    }
    cl = MakeClass(ogg_class_id, CONTAINERMEDIATYPECLASS, NULL,
        sizeof(struct OggInst), 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = ogg_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)ogg_dispatch;
    AddClass(cl);
    OggClass = cl;

    ogg_entries[0].mce_Class = cl;
    ogg_entries[0].mce_SuperName = CONTAINERMEDIATYPECLASS;
    ogg_entries[0].mce_MIMEList = ogg_mimes;
    ogg_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_CONTAINER;
    ogg_entries[0].mce_Flags = 0;
    ogg_entries[0].mce_Capabilities = NULL;

    ogg_mtcinfo.mci_Version = 1;
    ogg_mtcinfo.mci_LibVersion = 51;
    ogg_mtcinfo.mci_GearAttnFlags = 0;
    ogg_mtcinfo.mci_GearName = "68000";
    ogg_mtcinfo.mci_NumClasses = 1;
    ogg_mtcinfo.mci_Classes = ogg_entries;
    return cl;
}

VOID
OggFreeClass(void)
{
    if (OggClass != NULL) {
        RemoveClass(OggClass);
        FreeClass(OggClass);
        OggClass = NULL;
    }
}

struct MTClassInfo *
OggClassInfo(void)
{
    return &ogg_mtcinfo;
}

static ULONG
ogg_fill_track_attrs(struct OggTrack *tr, ULONG index, struct TagItem *attrs)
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

static MT_BOOPSI_DISPATCH(ogg_dispatch)
{
    struct OggInst *inst;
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
        OggFreeInst(inst);
        return DoSuperMethodA(cl, obj, msg);
    case OM_GET:
        opg = (struct opGet *)msg;
        inst = INST_DATA(cl, obj);
        switch (opg->opg_AttrID) {
        case MTA_ContainerHandle:
            if (!OggEnsureParsed(obj, inst)) {
                *opg->opg_Storage = 0;
                return 0;
            }
            *opg->opg_Storage = (ULONG)&inst->mi_Handle;
            return 1;
        case MTA_ContainerCount:
            if (!OggEnsureParsed(obj, inst)) {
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
        if (!OggEnsureParsed(obj, inst) ||
            gci->mgci_Index >= inst->mi_TrackCount) {
            return 0;
        }
        return ogg_fill_track_attrs(&inst->mi_Tracks[gci->mgci_Index],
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
                    *gi->mtgi_Storage = &ogg_eng_iface.meng_If;
                return (ULONG)&ogg_eng_iface.meng_If;
            }
            return DoSuperMethodA(cl, obj, msg);
        }
    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
