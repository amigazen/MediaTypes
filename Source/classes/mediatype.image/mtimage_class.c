/*
 * mtimage_class.c - mediatype.image BOOPSI class (static IM_DRAW rendering).
 *
 * Subclasses imageclass. Loads via mediatypes.library and paints with
 * DrawMTImageA, aspect-fitted into the image frame (bitmap.image style).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/imageclass.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/alib.h>

#include <images/mediatype.h>
#include <mediatypes/compiler.h>

#include <mtview_common.h>
#include "mtimage_class.h"

#define I(o) ((struct Image *)(o))

struct MTImageInst
{
    struct MTViewContent mii_Content;
    struct Screen       *mii_Screen;
};

static Class *MTImageClass;
static MT_BOOPSI_DISPATCH(mtimage_dispatch);

static VOID
mtimage_sync_size(Object *obj, struct MTImageInst *inst)
{
    struct MTImage *img;

    img = inst->mii_Content.mvc_Image;
    if (img != NULL && img->mti_Width > 0 && img->mti_Height > 0) {
        I(obj)->Width = (WORD)img->mti_Width;
        I(obj)->Height = (WORD)img->mti_Height;
    }
}

static ULONG
mtimage_set(Class *cl, Object *obj, struct opSet *ops, LONG initial)
{
    struct MTImageInst *inst;
    struct TagItem *tstate;
    struct TagItem *tag;
    ULONG redraw;
    STRPTR path;
    Object *mto;
    struct MTImage *mti;
    APTR addr;
    ULONG size;
    LONG haveFile;
    LONG haveObj;
    LONG haveImg;
    LONG haveMem;

    inst = (struct MTImageInst *)INST_DATA(cl, obj);
    redraw = 0;
    path = NULL;
    mto = NULL;
    mti = NULL;
    addr = NULL;
    size = 0;
    haveFile = FALSE;
    haveObj = FALSE;
    haveImg = FALSE;
    haveMem = FALSE;

    tstate = ops->ops_AttrList;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        switch (tag->ti_Tag) {
        case MTIMAGE_SourceFile:
            path = (STRPTR)tag->ti_Data;
            haveFile = TRUE;
            redraw = 1;
            break;
        case MTIMAGE_Object:
            mto = (Object *)tag->ti_Data;
            haveObj = TRUE;
            redraw = 1;
            break;
        case MTIMAGE_MTImage:
            mti = (struct MTImage *)tag->ti_Data;
            haveImg = TRUE;
            redraw = 1;
            break;
        case MTIMAGE_SourceAddress:
            addr = (APTR)tag->ti_Data;
            haveMem = TRUE;
            redraw = 1;
            break;
        case MTIMAGE_SourceSize:
            size = (ULONG)tag->ti_Data;
            haveMem = TRUE;
            redraw = 1;
            break;
        case MTIMAGE_Screen:
            inst->mii_Screen = (struct Screen *)tag->ti_Data;
            redraw = 1;
            break;
        default:
            break;
        }
    }

    if (haveFile && path != NULL) {
        MTViewLoadFile(&inst->mii_Content, path);
        mtimage_sync_size(obj, inst);
    } else if (haveImg && mti != NULL) {
        MTViewAttachImage(&inst->mii_Content, mti);
        mtimage_sync_size(obj, inst);
    } else if (haveObj && mto != NULL) {
        MTViewAttachObject(&inst->mii_Content, mto);
        mtimage_sync_size(obj, inst);
    } else if (haveMem && addr != NULL && size > 0) {
        MTViewLoadMemory(&inst->mii_Content, addr, size, NULL, TRUE);
        mtimage_sync_size(obj, inst);
    }

    if (!initial) {
        redraw |= DoSuperMethodA(cl, obj, (Msg)ops);
    }
    return redraw;
}

static ULONG
mtimage_new(Class *cl, Object *obj, struct opSet *ops)
{
    struct MTImageInst *inst;
    Object *newobj;

    newobj = (Object *)DoSuperMethodA(cl, obj, (Msg)ops);
    if (newobj == NULL) {
        return 0;
    }
    inst = (struct MTImageInst *)INST_DATA(cl, newobj);
    MTViewInit(&inst->mii_Content);
    inst->mii_Screen = NULL;
    mtimage_set(cl, newobj, ops, TRUE);
    return (ULONG)newobj;
}

static ULONG
mtimage_dispose(Class *cl, Object *obj, Msg msg)
{
    struct MTImageInst *inst;

    inst = (struct MTImageInst *)INST_DATA(cl, obj);
    MTViewUnload(&inst->mii_Content);
    return DoSuperMethodA(cl, obj, msg);
}

static ULONG
mtimage_get(Class *cl, Object *obj, struct opGet *opg)
{
    struct MTImageInst *inst;
    struct MTImage *img;

    inst = (struct MTImageInst *)INST_DATA(cl, obj);
    img = inst->mii_Content.mvc_Image;

    switch (opg->opg_AttrID) {
    case MTIMAGE_Object:
        *opg->opg_Storage = (ULONG)inst->mii_Content.mvc_Object;
        return 1;
    case MTIMAGE_MTImage:
        *opg->opg_Storage = (ULONG)img;
        return 1;
    case MTIMAGE_Screen:
        *opg->opg_Storage = (ULONG)inst->mii_Screen;
        return 1;
    case MTIMAGE_Width:
        *opg->opg_Storage = img != NULL ? img->mti_Width : 0;
        return 1;
    case MTIMAGE_Height:
        *opg->opg_Storage = img != NULL ? img->mti_Height : 0;
        return 1;
    default:
        break;
    }
    return DoSuperMethodA(cl, obj, (Msg)opg);
}

static ULONG
mtimage_draw(Class *cl, Object *obj, struct impDraw *imp)
{
    struct MTImageInst *inst;
    LONG left;
    LONG top;
    LONG width;
    LONG height;

    inst = (struct MTImageInst *)INST_DATA(cl, obj);

    left = (LONG)imp->imp_Offset.X + (LONG)I(obj)->LeftEdge;
    top = (LONG)imp->imp_Offset.Y + (LONG)I(obj)->TopEdge;

    if (imp->MethodID == IM_DRAWFRAME) {
        width = (LONG)imp->imp_Dimensions.Width;
        height = (LONG)imp->imp_Dimensions.Height;
    } else {
        width = (LONG)I(obj)->Width;
        height = (LONG)I(obj)->Height;
    }
    if (width < 1) {
        width = 1;
    }
    if (height < 1) {
        height = 1;
    }

    /* Static image always aspect-fits into the draw frame. */
    inst->mii_Content.mvc_ZoomMode = MTVC_ZOOM_FIT;
    inst->mii_Content.mvc_PanX = 0;
    inst->mii_Content.mvc_PanY = 0;

    MTViewPaint(imp->imp_RPort, &inst->mii_Content,
        left, top, width, height, inst->mii_Screen, FALSE);
    return 1;
}

static ULONG __ASM__ __SAVE_DS__
mtimage_dispatch(__REG__(a0, Class *cl),
    __REG__(a2, Object *obj),
    __REG__(a1, Msg msg))
{
    switch (msg->MethodID) {
    case OM_NEW:
        return mtimage_new(cl, obj, (struct opSet *)msg);
    case OM_DISPOSE:
        return mtimage_dispose(cl, obj, msg);
    case OM_SET:
    case OM_UPDATE:
        return mtimage_set(cl, obj, (struct opSet *)msg, FALSE);
    case OM_GET:
        return mtimage_get(cl, obj, (struct opGet *)msg);
    case IM_DRAW:
    case IM_DRAWFRAME:
        return mtimage_draw(cl, obj, (struct impDraw *)msg);
    default:
        break;
    }
    return DoSuperMethodA(cl, obj, msg);
}

Class *
MTImageMakeClass(void)
{
    Class *cl;

    if (MTImageClass != NULL) {
        return MTImageClass;
    }
    cl = MakeClass(MEDIATYPEIMAGECLASS, IMAGECLASS, NULL,
        sizeof(struct MTImageInst), 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)mtimage_dispatch;
    AddClass(cl);
    MTImageClass = cl;
    return cl;
}

VOID
MTImageFreeClass(void)
{
    if (MTImageClass != NULL) {
        RemoveClass(MTImageClass);
        FreeClass(MTImageClass);
        MTImageClass = NULL;
    }
}
