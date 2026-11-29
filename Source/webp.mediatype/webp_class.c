/*
 * webp_class.c - BOOPSI webp.mediatype class.
 *
 * Flat hierarchy: webp.mediatype → mediatypesclass.  Decode engine is
 * libwebp 0.2.0 (AWebWebpAPL/webplib) writing Fast RGB24/RGBA32 into MTImage.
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

#include "webp_class.h"

struct Library *MediaTypesBase;
Class *WebpClass;

static CONST_STRPTR webp_mimes[] = {
    "image/webp",
    NULL
};

static struct MTClassEntry webp_entries[1];
static struct MTClassInfo webp_mtcinfo;

extern struct MTDecoderIface *WebpCreateDecoder(struct MTSource *src,
    struct MTImage *img);
extern VOID WebpFreeDecoder(struct MTDecoderIface *iface);

static MT_BOOPSI_DISPATCH(webp_dispatch);

static char webp_class_id[] = "webp.mediatype";

static LONG __STDARGS__ __SAVE_DS__
webp_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "libwebp";
    info->mengi_Version = "0.2.0";
    info->mengi_Vendor = "Google / amigazen project";
    info->mengi_Flags = 0;
    info->mengi_Copyright =
        "Copyright 2010 Google Inc.; "
        "Amiga port Copyright (C) 2026 amigazen project";
    info->mengi_SourceURL =
        "https://github.com/amigazen-project (AWebWebpAPL/webplib)";
    info->mengi_License = "BSD (WebM) / AWeb Public License (plugin)";
    return MTERROR_OK;
}

static struct MTEngineIface webp_eng_iface = {
    {
        MTIID_ENGINE,
        MTIV_ENGINE,
        (UWORD)sizeof(struct MTEngineIface),
        "engine",
        MIFF_NATIVE,
        NULL
    },
    webp_eng_getinfo
};

Class *
WebpMakeClass(void)
{
    Class *cl;

    if (WebpClass != NULL) {
        return WebpClass;
    }
    cl = MakeClass(webp_class_id, "mediatypesclass", NULL, 0, 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = webp_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)webp_dispatch;
    AddClass(cl);
    WebpClass = cl;

    webp_entries[0].mce_Class = cl;
    webp_entries[0].mce_SuperName = "mediatypesclass";
    webp_entries[0].mce_MIMEList = webp_mimes;
    webp_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_PRESENTATION | MTI_METADATA;
    webp_entries[0].mce_Flags = MTCF_THREADSAFE_DECODER;
    webp_entries[0].mce_Capabilities = NULL;

    webp_mtcinfo.mci_Version = 1;
    webp_mtcinfo.mci_LibVersion = 51;
    webp_mtcinfo.mci_GearAttnFlags = 0;
    webp_mtcinfo.mci_GearName = "68020";
    webp_mtcinfo.mci_NumClasses = 1;
    webp_mtcinfo.mci_Classes = webp_entries;
    return cl;
}

VOID
WebpFreeClass(void)
{
    if (WebpClass != NULL) {
        RemoveClass(WebpClass);
        FreeClass(WebpClass);
        WebpClass = NULL;
    }
}

struct MTClassInfo *
WebpClassInfo(void)
{
    return &webp_mtcinfo;
}

static MT_BOOPSI_DISPATCH(webp_dispatch)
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
        iface = WebpCreateDecoder(src, img);
        if (obt->mtod_Storage != NULL) {
            *obt->mtod_Storage = iface;
        }
        return (ULONG)iface;

    case MTM_RELEASEDECODER:
        rel = (struct mtReleaseDecoder *)msg;
        WebpFreeDecoder(rel->mtrd_Iface);
        return 0;

    case MTM_GETINTERFACE:
        {
            struct mtGetInterface *gi = (struct mtGetInterface *)msg;

            if (gi->mtgi_ID == MTIID_ENGINE &&
                gi->mtgi_Version <= MTIV_ENGINE) {
                if (gi->mtgi_Storage != NULL) {
                    *gi->mtgi_Storage = &webp_eng_iface.meng_If;
                }
                return (ULONG)&webp_eng_iface.meng_If;
            }
            return DoSuperMethodA(cl, obj, msg);
        }

    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
