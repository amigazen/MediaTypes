/*
 * png_class.c - BOOPSI png.mediatype class.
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

#include "png.h"
#include "png_class.h"

static struct MTImage *
png_ensure_image(Object *obj)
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
Class *PngClass;

static CONST_STRPTR png_mimes[] = {
    "image/png",
    "image/x-png",
    NULL
};

static struct MTClassEntry png_entries[1];
/* Named to avoid clashing with libpng's typedef png_info. */
static struct MTClassInfo png_mtcinfo;

extern struct MTDecoderIface *PngCreateDecoder(struct MTSource *src, struct MTImage *img);
extern VOID PngFreeDecoder(struct MTDecoderIface *iface);

static MT_BOOPSI_DISPATCH(png_dispatch);

static char png_class_id[] = "png.mediatype";

static LONG __STDARGS__ __SAVE_DS__
png_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "libpng";
    info->mengi_Version = PNG_LIBPNG_VER_STRING;
    info->mengi_Vendor = "PNG Reference Library Authors";
    info->mengi_Flags = 0;
    info->mengi_Copyright =
        "Copyright (c) 1995-2024 The PNG Reference Library Authors; "
        "Cosmin Truta; Glenn Randers-Pehrson; Andreas Dilger; "
        "Guy Eric Schalnat, Group 42, Inc.";
    info->mengi_SourceURL = "https://github.com/pnggroup/libpng";
    info->mengi_License = "PNG Reference Library License version 2";
    return MTERROR_OK;
}

static struct MTEngineIface png_eng_iface = {
    {
        MTIID_ENGINE,
        MTIV_ENGINE,
        (UWORD)sizeof(struct MTEngineIface),
        "engine",
        MIFF_NATIVE,
        NULL
    },
    png_eng_getinfo
};

Class *
PngMakeClass(void)
{
    Class *cl;

    if (PngClass != NULL) {
        return PngClass;
    }
    /*
     * Flat hierarchy: format class → mediatypesclass (not picture.mediatype).
     * Remap / DestBitMap live in library DrawMTImageA (picture.datatype
     * pattern without an extra BOOPSI hop). See mediatypes-codec-guide.md.
     */
    cl = MakeClass(png_class_id, "mediatypesclass", NULL, 0, 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = png_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)png_dispatch;
    AddClass(cl);
    PngClass = cl;

    png_entries[0].mce_Class = cl;
    png_entries[0].mce_SuperName = "mediatypesclass";
    png_entries[0].mce_MIMEList = png_mimes;
    png_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_PRESENTATION | MTI_METADATA;
    png_entries[0].mce_Flags = MTCF_THREADSAFE_DECODER;
    png_entries[0].mce_Capabilities = NULL;

    png_mtcinfo.mci_Version = 1;
    png_mtcinfo.mci_LibVersion = 51;
    png_mtcinfo.mci_GearAttnFlags = 0;
    png_mtcinfo.mci_GearName = "68000";
    png_mtcinfo.mci_NumClasses = 1;
    png_mtcinfo.mci_Classes = png_entries;
    return cl;
}

VOID
PngFreeClass(void)
{
    if (PngClass != NULL) {
        RemoveClass(PngClass);
        FreeClass(PngClass);
        PngClass = NULL;
    }
}

struct MTClassInfo *
PngClassInfo(void)
{
    return &png_mtcinfo;
}

static MT_BOOPSI_DISPATCH(png_dispatch)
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
            /* Pull source/image from object attrs if possible. */
            if (GetAttr(MTA_MTSource, obj, &storage)) {
                src = (struct MTSource *)storage;
            }
            if (GetAttr(MTA_MTImage, obj, &storage)) {
                img = (struct MTImage *)storage;
            }
        }
        if (obt->mtod_AttrList != NULL) {
            /* reserved for future overrides */
        }
        iface = PngCreateDecoder(src, img);
        if (obt->mtod_Storage != NULL) {
            *obt->mtod_Storage = iface;
        }
        return (ULONG)iface;

    case MTM_RELEASEDECODER:
        rel = (struct mtReleaseDecoder *)msg;
        PngFreeDecoder(rel->mtrd_Iface);
        return 0;

    case MTM_WRITE:
        {
            struct mtWrite *wr = (struct mtWrite *)msg;
            struct MTImage *img;
            LONG erc;

            if (wr == NULL || wr->mtw_FileHandle == 0) {
                return 0;
            }
            img = png_ensure_image(obj);
            if (img == NULL || img->mti_Master == NULL) {
                return 0;
            }
            erc = PngEncodeImageA(img, wr->mtw_FileHandle, wr->mtw_AttrList);
            return (ULONG)(erc == MTERROR_OK);
        }

    case MTM_GETINTERFACE:
        {
            struct mtGetInterface *gi = (struct mtGetInterface *)msg;

            if (gi->mtgi_ID == MTIID_ENGINE &&
                gi->mtgi_Version <= MTIV_ENGINE) {
                if (gi->mtgi_Storage != NULL) {
                    *gi->mtgi_Storage = &png_eng_iface.meng_If;
                }
                return (ULONG)&png_eng_iface.meng_If;
            }
            return DoSuperMethodA(cl, obj, msg);
        }

    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
