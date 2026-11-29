/*
 * mtgadget_class.c - mediatype.gadget BOOPSI class (interactive embedding).
 *
 * Subclasses gadgetclass. Mirrors picture.datatype gadget behaviour for
 * Reaction layouts: GM_DOMAIN / GM_LAYOUT / GM_RENDER / GM_HITTEST /
 * GM_GOACTIVE / GM_HANDLEINPUT (drag-pan) / GM_HANDLESCROLL (zoom).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/graphics.h>
#include <proto/alib.h>

#include <gadgets/mediatype.h>
#include <mediatypes/compiler.h>

#include <mtview_common.h>
#include "mtgadget_class.h"

#define G(o) ((struct Gadget *)(o))

struct MTGadgetInst
{
    struct MTViewContent mgi_Content;
    struct Screen       *mgi_Screen;
    struct Window       *mgi_Window; /* last known window for refresh */
    WORD                 mgi_MinWidth;
    WORD                 mgi_MinHeight;
    LONG                 mgi_Transparent;
    LONG                 mgi_Dragging;
    WORD                 mgi_LastX;
    WORD                 mgi_LastY;
};

static Class *MTGadgetClass;
static MT_BOOPSI_DISPATCH(mtgadget_dispatch);

static VOID
mtgadget_remember_gi(struct MTGadgetInst *inst, struct GadgetInfo *gi)
{
    if (inst != NULL && gi != NULL) {
        if (gi->gi_Window != NULL) {
            inst->mgi_Window = gi->gi_Window;
        }
        if (inst->mgi_Screen == NULL && gi->gi_Screen != NULL) {
            inst->mgi_Screen = gi->gi_Screen;
        }
    }
}

static VOID
mtgadget_refresh(Class *cl, Object *obj, struct GadgetInfo *gi)
{
    struct MTGadgetInst *inst;
    struct RastPort *rp;
    struct Window *win;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    mtgadget_remember_gi(inst, gi);

    win = NULL;
    if (gi != NULL) {
        win = gi->gi_Window;
    }
    if (win == NULL) {
        win = inst->mgi_Window;
    }
    if (win == NULL) {
        return;
    }

    if (gi != NULL) {
        rp = ObtainGIRPort(gi);
        if (rp != NULL) {
            DoGadgetMethod((struct Gadget *)obj, win, NULL,
                GM_RENDER, gi, rp, GREDRAW_REDRAW);
            ReleaseGIRPort(rp);
            return;
        }
    }
    RefreshGList((struct Gadget *)obj, win, NULL, 1L);
}

static ULONG
mtgadget_notify_zoom(Class *cl, Object *obj, struct GadgetInfo *gi)
{
    struct MTGadgetInst *inst;
    struct TagItem notes[3];

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    notes[0].ti_Tag = MTGADGET_ZoomMode;
    notes[0].ti_Data = (ULONG)inst->mgi_Content.mvc_ZoomMode;
    notes[1].ti_Tag = MTGADGET_ZoomPct;
    notes[1].ti_Data = (ULONG)inst->mgi_Content.mvc_ZoomPct;
    notes[2].ti_Tag = TAG_END;
    notes[2].ti_Data = 0;
    DoSuperMethod(cl, obj, OM_NOTIFY, notes, gi, 0);
    return 0;
}

static ULONG
mtgadget_set(Class *cl, Object *obj, struct opSet *ops, LONG initial)
{
    struct MTGadgetInst *inst;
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
    LONG zoomChanged;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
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
    zoomChanged = FALSE;

    tstate = ops->ops_AttrList;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        switch (tag->ti_Tag) {
        case MTGADGET_SourceFile:
            path = (STRPTR)tag->ti_Data;
            haveFile = TRUE;
            redraw = 1;
            break;
        case MTGADGET_Object:
            mto = (Object *)tag->ti_Data;
            haveObj = TRUE;
            redraw = 1;
            break;
        case MTGADGET_MTImage:
            mti = (struct MTImage *)tag->ti_Data;
            haveImg = TRUE;
            redraw = 1;
            break;
        case MTGADGET_SourceAddress:
            addr = (APTR)tag->ti_Data;
            haveMem = TRUE;
            redraw = 1;
            break;
        case MTGADGET_SourceSize:
            size = (ULONG)tag->ti_Data;
            haveMem = TRUE;
            redraw = 1;
            break;
        case MTGADGET_Screen:
            inst->mgi_Screen = (struct Screen *)tag->ti_Data;
            redraw = 1;
            break;
        case MTGADGET_ZoomMode:
            inst->mgi_Content.mvc_ZoomMode = (LONG)tag->ti_Data;
            zoomChanged = TRUE;
            redraw = 1;
            break;
        case MTGADGET_ZoomPct:
            inst->mgi_Content.mvc_ZoomPct = (LONG)tag->ti_Data;
            MTViewClampZoom(&inst->mgi_Content);
            zoomChanged = TRUE;
            redraw = 1;
            break;
        case MTGADGET_PanX:
            inst->mgi_Content.mvc_PanX = (LONG)tag->ti_Data;
            redraw = 1;
            break;
        case MTGADGET_PanY:
            inst->mgi_Content.mvc_PanY = (LONG)tag->ti_Data;
            redraw = 1;
            break;
        case MTGADGET_MinWidth:
            inst->mgi_MinWidth = (WORD)tag->ti_Data;
            break;
        case MTGADGET_MinHeight:
            inst->mgi_MinHeight = (WORD)tag->ti_Data;
            break;
        case MTGADGET_Transparent:
            inst->mgi_Transparent = (LONG)tag->ti_Data;
            redraw = 1;
            break;
        default:
            break;
        }
    }

    if (haveFile && path != NULL) {
        MTViewLoadFile(&inst->mgi_Content, path);
    } else if (haveImg && mti != NULL) {
        MTViewAttachImage(&inst->mgi_Content, mti);
    } else if (haveObj && mto != NULL) {
        MTViewAttachObject(&inst->mgi_Content, mto);
    } else if (haveMem && addr != NULL && size > 0) {
        MTViewLoadMemory(&inst->mgi_Content, addr, size, NULL, TRUE);
    }

    if (!initial) {
        redraw |= DoSuperMethodA(cl, obj, (Msg)ops);
        if (redraw) {
            mtgadget_refresh(cl, obj, ops->ops_GInfo);
        }
        if (zoomChanged) {
            mtgadget_notify_zoom(cl, obj, ops->ops_GInfo);
        }
    }
    return redraw;
}

static ULONG
mtgadget_new(Class *cl, Object *obj, struct opSet *ops)
{
    struct MTGadgetInst *inst;
    Object *newobj;

    newobj = (Object *)DoSuperMethodA(cl, obj, (Msg)ops);
    if (newobj == NULL) {
        return 0;
    }
    inst = (struct MTGadgetInst *)INST_DATA(cl, newobj);
    MTViewInit(&inst->mgi_Content);
    inst->mgi_Screen = NULL;
    inst->mgi_Window = NULL;
    inst->mgi_MinWidth = 64;
    inst->mgi_MinHeight = 64;
    inst->mgi_Transparent = FALSE;
    inst->mgi_Dragging = FALSE;
    inst->mgi_LastX = 0;
    inst->mgi_LastY = 0;

    /* Interactive by default — RelVerify so apps see activate/release. */
    G(newobj)->Activation |= GACT_RELVERIFY | GACT_IMMEDIATE;

    mtgadget_set(cl, newobj, ops, TRUE);
    return (ULONG)newobj;
}

static ULONG
mtgadget_dispose(Class *cl, Object *obj, Msg msg)
{
    struct MTGadgetInst *inst;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    MTViewUnload(&inst->mgi_Content);
    return DoSuperMethodA(cl, obj, msg);
}

static ULONG
mtgadget_get(Class *cl, Object *obj, struct opGet *opg)
{
    struct MTGadgetInst *inst;
    struct MTImage *img;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    img = inst->mgi_Content.mvc_Image;

    switch (opg->opg_AttrID) {
    case MTGADGET_Object:
        *opg->opg_Storage = (ULONG)inst->mgi_Content.mvc_Object;
        return 1;
    case MTGADGET_MTImage:
        *opg->opg_Storage = (ULONG)img;
        return 1;
    case MTGADGET_Screen:
        *opg->opg_Storage = (ULONG)inst->mgi_Screen;
        return 1;
    case MTGADGET_ZoomMode:
        *opg->opg_Storage = (ULONG)inst->mgi_Content.mvc_ZoomMode;
        return 1;
    case MTGADGET_ZoomPct:
        *opg->opg_Storage = (ULONG)inst->mgi_Content.mvc_ZoomPct;
        return 1;
    case MTGADGET_PanX:
        *opg->opg_Storage = (ULONG)inst->mgi_Content.mvc_PanX;
        return 1;
    case MTGADGET_PanY:
        *opg->opg_Storage = (ULONG)inst->mgi_Content.mvc_PanY;
        return 1;
    case MTGADGET_MinWidth:
        *opg->opg_Storage = (ULONG)inst->mgi_MinWidth;
        return 1;
    case MTGADGET_MinHeight:
        *opg->opg_Storage = (ULONG)inst->mgi_MinHeight;
        return 1;
    case MTGADGET_Width:
        *opg->opg_Storage = img != NULL ? img->mti_Width : 0;
        return 1;
    case MTGADGET_Height:
        *opg->opg_Storage = img != NULL ? img->mti_Height : 0;
        return 1;
    case MTGADGET_Transparent:
        *opg->opg_Storage = (ULONG)inst->mgi_Transparent;
        return 1;
    default:
        break;
    }
    return DoSuperMethodA(cl, obj, (Msg)opg);
}

static ULONG
mtgadget_domain(Class *cl, Object *obj, struct gpDomain *gpd)
{
    struct MTGadgetInst *inst;
    struct MTImage *img;
    LONG w;
    LONG h;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    img = inst->mgi_Content.mvc_Image;

    w = (LONG)inst->mgi_MinWidth;
    h = (LONG)inst->mgi_MinHeight;
    if (img != NULL && img->mti_Width > 0 && img->mti_Height > 0) {
        if (gpd->gpd_Which == GDOMAIN_NOMINAL ||
            gpd->gpd_Which == GDOMAIN_MAXIMUM) {
            w = (LONG)img->mti_Width;
            h = (LONG)img->mti_Height;
        }
    }
    if (w < (LONG)inst->mgi_MinWidth) {
        w = (LONG)inst->mgi_MinWidth;
    }
    if (h < (LONG)inst->mgi_MinHeight) {
        h = (LONG)inst->mgi_MinHeight;
    }
    if (gpd->gpd_Which == GDOMAIN_MAXIMUM) {
        w = 0x7FFF;
        h = 0x7FFF;
    }

    gpd->gpd_Domain.Left = 0;
    gpd->gpd_Domain.Top = 0;
    gpd->gpd_Domain.Width = (WORD)w;
    gpd->gpd_Domain.Height = (WORD)h;
    return 1;
}

static ULONG
mtgadget_render(Class *cl, Object *obj, struct gpRender *gpr)
{
    struct MTGadgetInst *inst;
    struct Screen *scr;
    LONG left;
    LONG top;
    LONG width;
    LONG height;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    mtgadget_remember_gi(inst, gpr->gpr_GInfo);

    left = (LONG)G(obj)->LeftEdge;
    top = (LONG)G(obj)->TopEdge;
    width = (LONG)G(obj)->Width;
    height = (LONG)G(obj)->Height;
    if (width < 1 || height < 1 || gpr->gpr_RPort == NULL) {
        return 0;
    }

    scr = inst->mgi_Screen;
    if (scr == NULL && gpr->gpr_GInfo != NULL) {
        scr = gpr->gpr_GInfo->gi_Screen;
    }

    MTViewPaint(gpr->gpr_RPort, &inst->mgi_Content,
        left, top, width, height, scr, inst->mgi_Transparent);
    return 1;
}

static ULONG
mtgadget_hittest(Class *cl, Object *obj, struct gpHitTest *gpht)
{
    /* Entire gadget domain is hot — picture.datatype style. */
    if (gpht->gpht_Mouse.X >= 0 &&
        gpht->gpht_Mouse.Y >= 0 &&
        gpht->gpht_Mouse.X < G(obj)->Width &&
        gpht->gpht_Mouse.Y < G(obj)->Height) {
        return GMR_GADGETHIT;
    }
    return 0;
}

static ULONG
mtgadget_goactive(Class *cl, Object *obj, struct gpInput *gpi)
{
    struct MTGadgetInst *inst;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    mtgadget_remember_gi(inst, gpi->gpi_GInfo);
    inst->mgi_Dragging = TRUE;
    inst->mgi_LastX = gpi->gpi_Mouse.X;
    inst->mgi_LastY = gpi->gpi_Mouse.Y;
    return GMR_MEACTIVE;
}

static ULONG
mtgadget_handleinput(Class *cl, Object *obj, struct gpInput *gpi)
{
    struct MTGadgetInst *inst;
    struct InputEvent *ie;
    LONG dx;
    LONG dy;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    ie = gpi->gpi_IEvent;

    if (ie == NULL) {
        return GMR_MEACTIVE;
    }

    if (ie->ie_Class == IECLASS_RAWMOUSE) {
        if (ie->ie_Code == SELECTUP) {
            inst->mgi_Dragging = FALSE;
            *gpi->gpi_Termination = G(obj)->GadgetID;
            return GMR_NOREUSE | GMR_VERIFY;
        }
        if (ie->ie_Code == IECODE_NOBUTTON ||
            (ie->ie_Code & IECODE_UP_PREFIX) == 0) {
            if (inst->mgi_Dragging &&
                inst->mgi_Content.mvc_ZoomMode != MTVC_ZOOM_FIT) {
                dx = (LONG)gpi->gpi_Mouse.X - (LONG)inst->mgi_LastX;
                dy = (LONG)gpi->gpi_Mouse.Y - (LONG)inst->mgi_LastY;
                if (dx != 0 || dy != 0) {
                    inst->mgi_Content.mvc_PanX += dx;
                    inst->mgi_Content.mvc_PanY += dy;
                    inst->mgi_LastX = gpi->gpi_Mouse.X;
                    inst->mgi_LastY = gpi->gpi_Mouse.Y;
                    mtgadget_refresh(cl, obj, gpi->gpi_GInfo);
                } else {
                    inst->mgi_LastX = gpi->gpi_Mouse.X;
                    inst->mgi_LastY = gpi->gpi_Mouse.Y;
                }
            } else {
                inst->mgi_LastX = gpi->gpi_Mouse.X;
                inst->mgi_LastY = gpi->gpi_Mouse.Y;
            }
        }
    }
    return GMR_MEACTIVE;
}

static ULONG
mtgadget_goinactive(Class *cl, Object *obj, struct gpGoInactive *gpgi)
{
    struct MTGadgetInst *inst;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    inst->mgi_Dragging = FALSE;
    return 0;
}

static ULONG
mtgadget_handlescroll(Class *cl, Object *obj, struct gpInput *gpi)
{
    struct MTGadgetInst *inst;
    struct InputEvent *ie;
    WORD wheel;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    mtgadget_remember_gi(inst, gpi->gpi_GInfo);
    ie = gpi->gpi_IEvent;
    /* GM_HANDLESCROLL (V47) — wheel delta is in ie_Y when present. */
    wheel = 0;
    if (ie != NULL) {
        wheel = ie->ie_Y;
    }
    if (wheel < 0) {
        MTViewZoomIn(&inst->mgi_Content);
    } else if (wheel > 0) {
        MTViewZoomOut(&inst->mgi_Content);
    } else {
        return GMR_REUSE;
    }
    mtgadget_refresh(cl, obj, gpi->gpi_GInfo);
    mtgadget_notify_zoom(cl, obj, gpi->gpi_GInfo);
    return GMR_NOREUSE;
}

static ULONG
mtgadget_method(Class *cl, Object *obj, Msg msg)
{
    struct MTGadgetInst *inst;

    inst = (struct MTGadgetInst *)INST_DATA(cl, obj);
    /* Custom MTGM_* messages may be MethodID-only (DoMethod) or packed by
     * DoGadgetMethod. Always refresh via remembered window when GInfo is
     * not available. */

    switch (msg->MethodID) {
    case MTGM_ZOOMIN:
        MTViewZoomIn(&inst->mgi_Content);
        mtgadget_refresh(cl, obj, NULL);
        mtgadget_notify_zoom(cl, obj, NULL);
        return 1;
    case MTGM_ZOOMOUT:
        MTViewZoomOut(&inst->mgi_Content);
        mtgadget_refresh(cl, obj, NULL);
        mtgadget_notify_zoom(cl, obj, NULL);
        return 1;
    case MTGM_FIT:
        MTViewFit(&inst->mgi_Content);
        mtgadget_refresh(cl, obj, NULL);
        mtgadget_notify_zoom(cl, obj, NULL);
        return 1;
    case MTGM_ACTUAL:
        MTViewActual(&inst->mgi_Content);
        mtgadget_refresh(cl, obj, NULL);
        mtgadget_notify_zoom(cl, obj, NULL);
        return 1;
    case MTGM_REFRESH:
        mtgadget_refresh(cl, obj, NULL);
        return 1;
    default:
        break;
    }
    return 0;
}

static ULONG __ASM__ __SAVE_DS__
mtgadget_dispatch(__REG__(a0, Class *cl),
    __REG__(a2, Object *obj),
    __REG__(a1, Msg msg))
{
    switch (msg->MethodID) {
    case OM_NEW:
        return mtgadget_new(cl, obj, (struct opSet *)msg);
    case OM_DISPOSE:
        return mtgadget_dispose(cl, obj, msg);
    case OM_SET:
    case OM_UPDATE:
        return mtgadget_set(cl, obj, (struct opSet *)msg, FALSE);
    case OM_GET:
        return mtgadget_get(cl, obj, (struct opGet *)msg);
    case GM_DOMAIN:
        return mtgadget_domain(cl, obj, (struct gpDomain *)msg);
    case GM_LAYOUT:
        /* Absolute size already written by layout / Intuition into Gadget. */
        return 1;
    case GM_RENDER:
        return mtgadget_render(cl, obj, (struct gpRender *)msg);
    case GM_HITTEST:
        return mtgadget_hittest(cl, obj, (struct gpHitTest *)msg);
    case GM_GOACTIVE:
        return mtgadget_goactive(cl, obj, (struct gpInput *)msg);
    case GM_HANDLEINPUT:
        return mtgadget_handleinput(cl, obj, (struct gpInput *)msg);
    case GM_GOINACTIVE:
        return mtgadget_goinactive(cl, obj, (struct gpGoInactive *)msg);
    case GM_HANDLESCROLL:
        return mtgadget_handlescroll(cl, obj, (struct gpInput *)msg);
    case MTGM_ZOOMIN:
    case MTGM_ZOOMOUT:
    case MTGM_FIT:
    case MTGM_ACTUAL:
    case MTGM_REFRESH:
        return mtgadget_method(cl, obj, msg);
    default:
        break;
    }
    return DoSuperMethodA(cl, obj, msg);
}

Class *
MTGadgetMakeClass(void)
{
    Class *cl;

    if (MTGadgetClass != NULL) {
        return MTGadgetClass;
    }
    cl = MakeClass(MEDIATYPEGADGETCLASS, GADGETCLASS, NULL,
        sizeof(struct MTGadgetInst), 0);
    if (cl == NULL) {
        return NULL;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)mtgadget_dispatch;
    AddClass(cl);
    MTGadgetClass = cl;
    return cl;
}

VOID
MTGadgetFreeClass(void)
{
    if (MTGadgetClass != NULL) {
        RemoveClass(MTGadgetClass);
        FreeClass(MTGadgetClass);
        MTGadgetClass = NULL;
    }
}
