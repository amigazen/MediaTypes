/*
 * jpeg_class.c - BOOPSI jpeg.mediatype class.
 *
 * Flat hierarchy: jpeg.mediatype → mediatypesclass.  Picture/decoder/
 * metadata adapters come from the library; this class supplies a native
 * MTIID_ENGINE table identifying libjpeg.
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

/* JPEG_LIB_VERSION only — avoid pulling the full decompress API here. */
#define JPEG_LIB_VERSION 62

#include "jpeg_class.h"

static struct MTImage *
jpeg_ensure_image(Object *obj)
{
    struct MTImage *img;
    struct MTJob *job;
    ULONG storage;

    img = NULL;
    storage = 0;
    if (GetAttr(MTA_MTImage, obj, &storage)) {
        img = (struct MTImage *)storage;
    }
    if (img != NULL && img->mti_Master != NULL && img->mti_ReadyRows > 0) {
        return img;
    }
    if (MediaTypesBase == NULL) {
        return img;
    }
    job = SubmitMTJob(
        MTJA_Object, obj,
        MTJA_Sync, TRUE,
        TAG_END);
    if (job != NULL) {
        if (MediaTypesBase->lib_Version > 51 ||
            (MediaTypesBase->lib_Version == 51 &&
             MediaTypesBase->lib_Revision >= 1)) {
            FreeMTJob(job);
        }
    }
    storage = 0;
    if (GetAttr(MTA_MTImage, obj, &storage)) {
        img = (struct MTImage *)storage;
    }
    if (img == NULL) {
        img = ObtainMTImage(obj, TAG_END);
    }
    return img;
}

struct Library *MediaTypesBase;
Class *JpegClass;

static CONST_STRPTR jpeg_mimes[] = {
    "image/jpeg",
    "image/jpg",
    "image/pjpeg",
    NULL
};

static struct MTClassEntry jpeg_entries[1];
static struct MTClassInfo jpeg_info;

extern struct MTDecoderIface *JpegCreateDecoder(struct MTSource *src,
    struct MTImage *img);
extern VOID JpegFreeDecoder(struct MTDecoderIface *iface);

static MT_BOOPSI_DISPATCH(jpeg_dispatch);

static char jpeg_class_id[] = "jpeg.mediatype";

static LONG __STDARGS__ __SAVE_DS__
jpeg_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "libjpeg";
    /* JPEG_LIB_VERSION 62 == IJG release 6b. */
    info->mengi_Version = "6b";
    info->mengi_Vendor = "Independent JPEG Group";
    info->mengi_Flags = 0;
    info->mengi_Copyright = "Copyright (C) 1991-1998, Thomas G. Lane";
    info->mengi_SourceURL = "https://www.ijg.org/";
    info->mengi_License = "IJG License";
#if JPEG_LIB_VERSION != 62
#error jpeg.mediatype expects IJG libjpeg 6b (JPEG_LIB_VERSION 62)
#endif
    return MTERROR_OK;
}

static struct MTEngineIface jpeg_eng_iface = {
    {
        MTIID_ENGINE,
        MTIV_ENGINE,
        (UWORD)sizeof(struct MTEngineIface),
        "engine",
        MIFF_NATIVE,
        NULL
    },
    jpeg_eng_getinfo
};

Class *
JpegMakeClass(void)
{
    Class *cl;

    if (JpegClass != NULL) {
        return JpegClass;
    }
    cl = MakeClass(jpeg_class_id, "mediatypesclass", NULL, 0, 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = jpeg_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)jpeg_dispatch;
    AddClass(cl);
    JpegClass = cl;

    jpeg_entries[0].mce_Class = cl;
    jpeg_entries[0].mce_SuperName = "mediatypesclass";
    jpeg_entries[0].mce_MIMEList = jpeg_mimes;
    jpeg_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_PRESENTATION | MTI_METADATA;
    jpeg_entries[0].mce_Flags = MTCF_THREADSAFE_DECODER;
    jpeg_entries[0].mce_Capabilities = NULL;

    jpeg_info.mci_Version = 1;
    jpeg_info.mci_LibVersion = 51;
    jpeg_info.mci_GearAttnFlags = 0;
    jpeg_info.mci_GearName = "68020";
    jpeg_info.mci_NumClasses = 1;
    jpeg_info.mci_Classes = jpeg_entries;
    return cl;
}

VOID
JpegFreeClass(void)
{
    if (JpegClass != NULL) {
        RemoveClass(JpegClass);
        FreeClass(JpegClass);
        JpegClass = NULL;
    }
}

struct MTClassInfo *
JpegClassInfo(void)
{
    return &jpeg_info;
}

static MT_BOOPSI_DISPATCH(jpeg_dispatch)
{
    struct mtObtainDecoder *obt;
    struct mtReleaseDecoder *rel;
    struct mtGetInterface *gi;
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
        iface = JpegCreateDecoder(src, img);
        if (obt->mtod_Storage != NULL) {
            *obt->mtod_Storage = iface;
        }
        return (ULONG)iface;

    case MTM_RELEASEDECODER:
        rel = (struct mtReleaseDecoder *)msg;
        JpegFreeDecoder(rel->mtrd_Iface);
        return 0;

    case MTM_WRITE:
        {
            struct mtWrite *wr = (struct mtWrite *)msg;
            struct MTImage *img;
            LONG erc;

            if (wr == NULL || wr->mtw_FileHandle == 0) {
                return 0;
            }
            img = jpeg_ensure_image(obj);
            if (img == NULL || img->mti_Master == NULL) {
                return 0;
            }
            erc = JpegEncodeImageA(img, wr->mtw_FileHandle, wr->mtw_AttrList);
            return (ULONG)(erc == MTERROR_OK);
        }

    case MTM_GETINTERFACE:
        gi = (struct mtGetInterface *)msg;
        if (gi->mtgi_ID == MTIID_ENGINE &&
            gi->mtgi_Version <= MTIV_ENGINE) {
            if (gi->mtgi_Storage != NULL) {
                *gi->mtgi_Storage = &jpeg_eng_iface.meng_If;
            }
            return (ULONG)&jpeg_eng_iface.meng_If;
        }
        return DoSuperMethodA(cl, obj, msg);

    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
