/*
 * svg_class.c - BOOPSI svg.mediatype class.
 *
 * Copyright (C) 2026 amigazen project.  BSD license.
 *
 * Flat hierarchy: svg.mediatype → mediatypesclass.  Decode engine is the
 * in-house fixed-point SVG rasterizer (svg_render.c) writing Fast RGB24
 * into MTImage.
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
#include <libraries/mtdecoder.h>
#include <libraries/mtimage.h>
#include <libraries/capabilityclass.h>
#include <libraries/mtinterface.h>
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include "svg_class.h"

struct Library *MediaTypesBase;
Class *SvgClass;

static CONST_STRPTR svg_mimes[] = {
    "image/svg+xml",
    "image/svg",
    NULL
};

static struct MTClassEntry svg_entries[1];
static struct MTClassInfo svg_mtcinfo;

extern struct MTDecoderIface *SvgCreateDecoder(struct MTSource *src,
    struct MTImage *img);
extern VOID SvgFreeDecoder(struct MTDecoderIface *iface);

static MT_BOOPSI_DISPATCH(svg_dispatch);

static char svg_class_id[] = "svg.mediatype";

static LONG __STDARGS__ __SAVE_DS__
svg_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "svg.mediatype rasterizer";
    info->mengi_Version = "51.0";
    info->mengi_Vendor = "amigazen project";
    info->mengi_Flags = 0;
    info->mengi_Copyright = "Copyright (C) 2026 amigazen project";
    info->mengi_SourceURL = "https://github.com/amigazen-project";
    info->mengi_License = "BSD";
    return MTERROR_OK;
}

static struct MTEngineIface svg_eng_iface = {
    {
        MTIID_ENGINE,
        MTIV_ENGINE,
        (UWORD)sizeof(struct MTEngineIface),
        "engine",
        MIFF_NATIVE,
        NULL
    },
    svg_eng_getinfo
};

Class *
SvgMakeClass(void)
{
    Class *cl;

    if (SvgClass != NULL) {
        return SvgClass;
    }
    cl = MakeClass(svg_class_id, "mediatypesclass", NULL, 0, 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = svg_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)svg_dispatch;
    AddClass(cl);
    SvgClass = cl;

    svg_entries[0].mce_Class = cl;
    svg_entries[0].mce_SuperName = "mediatypesclass";
    svg_entries[0].mce_MIMEList = svg_mimes;
    svg_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_PRESENTATION | MTI_METADATA;
    svg_entries[0].mce_Flags = MTCF_THREADSAFE_DECODER | MTCF_SCALABLE;
    svg_entries[0].mce_Capabilities = NULL;

    svg_mtcinfo.mci_Version = 1;
    svg_mtcinfo.mci_LibVersion = 51;
    svg_mtcinfo.mci_GearAttnFlags = 0;
    svg_mtcinfo.mci_GearName = "68020";
    svg_mtcinfo.mci_NumClasses = 1;
    svg_mtcinfo.mci_Classes = svg_entries;
    return cl;
}

VOID
SvgFreeClass(void)
{
    if (SvgClass != NULL) {
        RemoveClass(SvgClass);
        FreeClass(SvgClass);
        SvgClass = NULL;
    }
}

struct MTClassInfo *
SvgClassInfo(void)
{
    return &svg_mtcinfo;
}

static MT_BOOPSI_DISPATCH(svg_dispatch)
{
    struct mtObtainDecoder *obt;
    struct mtReleaseDecoder *rel;
    struct MTDecoderIface *iface;
    struct MTSource *src;
    struct MTImage *img;
    ULONG storage;

    switch (msg->MethodID) {
    case MTM_OBTAINDECODER:
        obt = (struct mtObtainDecoder *)msg;
        src = NULL;
        img = NULL;
        if (MediaTypesBase != NULL) {
            if (GetAttr(MTA_MTSource, obj, &storage)) {
                src = (struct MTSource *)storage;
            }
            if (GetAttr(MTA_MTImage, obj, &storage)) {
                img = (struct MTImage *)storage;
            }
        }
        iface = SvgCreateDecoder(src, img);
        if (obt->mtod_Storage != NULL) {
            *obt->mtod_Storage = iface;
        }
        return (ULONG)iface;

    case MTM_RELEASEDECODER:
        rel = (struct mtReleaseDecoder *)msg;
        SvgFreeDecoder(rel->mtrd_Iface);
        return 0;

    case MTM_GETINTERFACE:
        {
            struct mtGetInterface *gi = (struct mtGetInterface *)msg;

            if (gi->mtgi_ID == MTIID_ENGINE &&
                gi->mtgi_Version <= MTIV_ENGINE) {
                if (gi->mtgi_Storage != NULL) {
                    *gi->mtgi_Storage = &svg_eng_iface.meng_If;
                }
                return (ULONG)&svg_eng_iface.meng_If;
            }
            return DoSuperMethodA(cl, obj, msg);
        }

    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
