/*
 * gif_class.c - BOOPSI gif.mediatype class.
 *
 * Flat hierarchy: gif.mediatype → mediatypesclass.  Decode engine from
 * AWebGifAPL/gifsource.c (LZW) writes Fast RGB24/RGBA32 into MTImage.
 * Multi-frame canvases live in GifInst for MTM_GOTO_FRAME.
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

#include <mediatypes/mt_amiga.h>
#include "gif_class.h"

struct Library *MediaTypesBase;
Class *GifClass;

static CONST_STRPTR gif_mimes[] = {
    "image/gif",
    NULL
};

static struct MTClassEntry gif_entries[1];
/* Named to avoid clashing with any future gif_info typedef. */
static struct MTClassInfo gif_mtcinfo;

extern struct MTDecoderIface *GifCreateDecoder(struct MTSource *src,
    struct MTImage *img);
extern VOID GifFreeDecoder(struct MTDecoderIface *iface);

static MT_BOOPSI_DISPATCH(gif_dispatch);

static char gif_class_id[] = "gif.mediatype";

static LONG __STDARGS__ __SAVE_DS__
gif_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "AWeb GIF LZW";
    info->mengi_Version = "51.8";
    info->mengi_Vendor = "amigazen project / Yvon Rozijn";
    info->mengi_Flags = 0;
    info->mengi_Copyright =
        "Copyright (C) 2002 Yvon Rozijn; "
        "Changes Copyright (C) 2025-2026 amigazen project";
    info->mengi_SourceURL =
        "https://github.com/amigazen-project (AWebGifAPL)";
    info->mengi_License = "AWeb Public License";
    return MTERROR_OK;
}

static struct MTEngineIface gif_eng_iface = {
    {
        MTIID_ENGINE,
        MTIV_ENGINE,
        (UWORD)sizeof(struct MTEngineIface),
        "engine",
        MIFF_NATIVE,
        NULL
    },
    gif_eng_getinfo
};

Class *
GifMakeClass(void)
{
    Class *cl;

    if (GifClass != NULL) {
        return GifClass;
    }
    cl = MakeClass(gif_class_id, "mediatypesclass", NULL,
        sizeof(struct GifInst), 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_ID = gif_class_id;
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)gif_dispatch;
    AddClass(cl);
    GifClass = cl;

    gif_entries[0].mce_Class = cl;
    gif_entries[0].mce_SuperName = "mediatypesclass";
    gif_entries[0].mce_MIMEList = gif_mimes;
    gif_entries[0].mce_Interfaces =
        MTI_IDENTITY | MTI_SOURCE | MTI_PRESENTATION | MTI_METADATA;
    gif_entries[0].mce_Flags = MTCF_THREADSAFE_DECODER;
    gif_entries[0].mce_Capabilities = NULL;

    gif_mtcinfo.mci_Version = 1;
    gif_mtcinfo.mci_LibVersion = 51;
    gif_mtcinfo.mci_GearAttnFlags = 0;
    gif_mtcinfo.mci_GearName = "68000";
    gif_mtcinfo.mci_NumClasses = 1;
    gif_mtcinfo.mci_Classes = gif_entries;
    return cl;
}

VOID
GifFreeClass(void)
{
    if (GifClass != NULL) {
        RemoveClass(GifClass);
        FreeClass(GifClass);
        GifClass = NULL;
    }
}

struct MTClassInfo *
GifClassInfo(void)
{
    return &gif_mtcinfo;
}

static LONG
gif_goto_frame(Object *obj, ULONG frame)
{
    struct GifInst *inst;
    struct GifFrame *gf;
    struct MTImage *img;
    ULONG storage;
    ULONG y;
    ULONG bpr;
    ULONG nbytes;

    if (GifClass == NULL || MediaTypesBase == NULL) {
        return 0;
    }
    inst = INST_DATA(GifClass, obj);
    if (inst->gi_Frames == NULL || frame >= inst->gi_FrameCount) {
        return 0;
    }
    gf = &inst->gi_Frames[frame];
    if (gf->gf_Pixels == NULL) {
        return 0;
    }

    storage = 0;
    if (!GetAttr(MTA_MTImage, obj, &storage) || storage == 0) {
        return 0;
    }
    img = (struct MTImage *)storage;
    bpr = inst->gi_Width * inst->gi_Bpp;
    nbytes = bpr * inst->gi_Height;

    ObtainSemaphore(&img->mti_Lock);
    if (img->mti_Master != NULL && img->mti_MasterSize >= nbytes &&
        img->mti_Width == inst->gi_Width &&
        img->mti_Height == inst->gi_Height) {
        CopyMem(gf->gf_Pixels, img->mti_Master, nbytes);
        img->mti_ReadyRows = img->mti_Height;
        img->mti_CurrentFrame = frame;
        img->mti_FrameDelay = gf->gf_DelayCs;
        ReleaseSemaphore(&img->mti_Lock);
        return 1;
    }
    ReleaseSemaphore(&img->mti_Lock);

    /* Fallback: row writer (reallocates master if needed). */
    for (y = 0; y < inst->gi_Height; y++) {
        if (WriteMTImageRowsA(img, y, y + 1,
            gf->gf_Pixels + y * bpr, bpr) != MTERROR_OK) {
            return 0;
        }
    }
    ObtainSemaphore(&img->mti_Lock);
    img->mti_CurrentFrame = frame;
    img->mti_FrameDelay = gf->gf_DelayCs;
    ReleaseSemaphore(&img->mti_Lock);
    return 1;
}

static MT_BOOPSI_DISPATCH(gif_dispatch)
{
    struct mtObtainDecoder *obt;
    struct mtReleaseDecoder *rel;
    struct MTDecoderIface *iface;
    struct MTSource *src;
    struct MTImage *img;
    struct GifInst *inst;
    ULONG storage;
    Object *newobj;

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
        GifFreeFrames(inst);
        return DoSuperMethodA(cl, obj, msg);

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
        iface = GifCreateDecoder(src, img);
        if (obt->mtod_Storage != NULL) {
            *obt->mtod_Storage = iface;
        }
        return (ULONG)iface;

    case MTM_RELEASEDECODER:
        rel = (struct mtReleaseDecoder *)msg;
        GifFreeDecoder(rel->mtrd_Iface);
        return 0;

    case MTM_GOTO_FRAME:
        return (ULONG)gif_goto_frame(obj,
            ((struct mtGotoFrame *)msg)->mtgf_Frame);

    case MTM_GETINTERFACE:
        {
            struct mtGetInterface *gi = (struct mtGetInterface *)msg;

            if (gi->mtgi_ID == MTIID_ENGINE &&
                gi->mtgi_Version <= MTIV_ENGINE) {
                if (gi->mtgi_Storage != NULL) {
                    *gi->mtgi_Storage = &gif_eng_iface.meng_If;
                }
                return (ULONG)&gif_eng_iface.meng_If;
            }
            return DoSuperMethodA(cl, obj, msg);
        }

    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
