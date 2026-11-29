/*
 * pictdt_class.c - BOOPSI pictdt.mediatype class.
 *
 * Flat hierarchy: pictdt.mediatype → mediatypesclass.  Spools the
 * MTSource, runs picture.datatype (any GID_PICTURE subclass), and
 * publishes Fast RGB24/RGBA32 into MTImage via PDTM_READPIXELARRAY.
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

#include "pictdt_class.h"

struct Library *MediaTypesBase;
struct Library *DataTypesBase;
Class *PictdtClass;

static CONST_STRPTR pictdt_mimes[] = {
    "image/x-ilbm",
    "image/iff",
    "image/bmp",
    "image/x-bmp",
    "image/x-pcx",
    "image/x-targa",
    NULL
};

static struct MTClassEntry pictdt_entries[1];
static struct MTClassInfo pictdt_mtcinfo;

extern struct MTDecoderIface *PictdtCreateDecoder(struct MTSource *src,
    struct MTImage *img);
extern VOID PictdtFreeDecoder(struct MTDecoderIface *iface);

static MT_BOOPSI_DISPATCH(pictdt_dispatch);

static char pictdt_class_id[] = "pictdt.mediatype";

static LONG __STDARGS__ __SAVE_DS__
pictdt_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    /* Decode engine is Commodore picture.datatype via datatypes.library. */
    info->mengi_Name = "picture.datatype";
    info->mengi_Version = "39";
    info->mengi_Vendor = "Commodore-Amiga, Inc.";
    info->mengi_Flags = 0;
    info->mengi_Copyright =
        "Copyright (C) 1992-1993 Commodore-Amiga, Inc.";
    info->mengi_SourceURL =
        "SYS:Classes/DataTypes/picture.datatype";
    info->mengi_License = "AmigaOS";
    return MTERROR_OK;
}

static struct MTEngineIface pictdt_eng_iface = {
    {
        MTIID_ENGINE,
        MTIV_ENGINE,
        (UWORD)sizeof(struct MTEngineIface),
        "engine",
        MIFF_NATIVE,
        NULL
    },
    pictdt_eng_getinfo
};

Class *
PictdtMakeClass(void)
{
    Class *cl;

    if (PictdtClass != NULL) {
        return PictdtClass;
    }
    cl = MakeClass(pictdt_class_id, "mediatypesclass", NULL, 0, 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = pictdt_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)pictdt_dispatch;
    AddClass(cl);
    PictdtClass = cl;

    pictdt_entries[0].mce_Class = cl;
    pictdt_entries[0].mce_SuperName = "mediatypesclass";
    pictdt_entries[0].mce_MIMEList = pictdt_mimes;
    pictdt_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_PRESENTATION | MTI_METADATA;
    /* Not thread-safe across processes — datatypes owns the dto. */
    pictdt_entries[0].mce_Flags = 0;
    pictdt_entries[0].mce_Capabilities = NULL;

    pictdt_mtcinfo.mci_Version = 1;
    pictdt_mtcinfo.mci_LibVersion = 51;
    pictdt_mtcinfo.mci_GearAttnFlags = 0;
    pictdt_mtcinfo.mci_GearName = "68000";
    pictdt_mtcinfo.mci_NumClasses = 1;
    pictdt_mtcinfo.mci_Classes = pictdt_entries;
    return cl;
}

LONG
PictdtFreeClass(void)
{
    if (PictdtClass == NULL) {
        return TRUE;
    }
    /* Live objects or subclasses → Expunge must abort. */
    if (PictdtClass->cl_ObjectCount != 0 ||
        PictdtClass->cl_SubclassCount != 0) {
        return FALSE;
    }
    RemoveClass(PictdtClass);
    FreeClass(PictdtClass);
    PictdtClass = NULL;
    return TRUE;
}

struct MTClassInfo *
PictdtClassInfo(void)
{
    return &pictdt_mtcinfo;
}

static MT_BOOPSI_DISPATCH(pictdt_dispatch)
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
        iface = PictdtCreateDecoder(src, img);
        if (obt->mtod_Storage != NULL) {
            *obt->mtod_Storage = iface;
        }
        return (ULONG)iface;

    case MTM_RELEASEDECODER:
        rel = (struct mtReleaseDecoder *)msg;
        PictdtFreeDecoder(rel->mtrd_Iface);
        return 0;

    case MTM_GETINTERFACE:
        {
            struct mtGetInterface *gi = (struct mtGetInterface *)msg;

            if (gi->mtgi_ID == MTIID_ENGINE &&
                gi->mtgi_Version <= MTIV_ENGINE) {
                if (gi->mtgi_Storage != NULL) {
                    *gi->mtgi_Storage = &pictdt_eng_iface.meng_If;
                }
                return (ULONG)&pictdt_eng_iface.meng_If;
            }
            return DoSuperMethodA(cl, obj, msg);
        }

    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
