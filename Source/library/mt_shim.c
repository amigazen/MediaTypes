/*
 * mt_shim.c - LegacyDTWrapperClass and transparent datatypes forwarding.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>

#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

extern Object *MTLegacyCreateDT(struct MediaTypesLib *mtl, APTR name, struct TagItem *tags);
extern void MTLegacyDisposeDT(struct MediaTypesLib *mtl, Object *o);
extern ULONG MTLegacySetAttrs(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, struct TagItem *tags);
extern ULONG MTLegacyGetAttrs(struct MediaTypesLib *mtl, Object *o, struct TagItem *tags);
extern ULONG MTLegacyDoMethod(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, Msg msg);

static STRPTR LegacyWrapClassName = "legacyDTWrapper.mediatype";

static MT_BOOPSI_DISPATCH(legacy_dispatch);
static ULONG legacy_new(Class *cl, Object *obj, struct opSet *ops);
static ULONG legacy_dispose(Class *cl, Object *obj, struct opSet *ops);
static ULONG legacy_get(Class *cl, Object *obj, struct opGet *opg);
static ULONG legacy_set(Class *cl, Object *obj, struct opSet *ops);
static ULONG legacy_domethod(Class *cl, Object *obj, Msg msg);

static Class *LegacyWrapClass = NULL;

Object *
MTLegacyWrapCreate(struct MediaTypesLib *mtl, struct MediaType *mtn, APTR name,
    struct TagItem *attrs, APTR handle, ULONG stype)
{
    struct TagItem dtlist[8];
    struct TagItem *tstate;
    struct TagItem *tag;
    ULONG ti;
    ULONG n;
    Object *wrap;
    Object *dto;
    Class *cl;

    cl = mtl->mtl_LegacyWrapClass;
    if (cl == NULL) {
        return NULL;
    }
    n = 0;
    dtlist[n].ti_Tag = DTA_Name;
    dtlist[n].ti_Data = (ULONG)name;
    n++;
    dtlist[n].ti_Tag = DTA_SourceType;
    dtlist[n].ti_Data = stype;
    n++;
    dtlist[n].ti_Tag = DTA_Handle;
    dtlist[n].ti_Data = (ULONG)handle;
    n++;
    if (mtn != NULL) {
        dtlist[n].ti_Tag = DTA_GroupID;
        if (mtn->mtn_Header != NULL) {
            dtlist[n].ti_Data = mtn->mtn_Header->mth_GroupID;
        } else {
            dtlist[n].ti_Data = 0;
        }
        n++;
    }
    dtlist[n].ti_Tag = TAG_MORE;
    dtlist[n].ti_Data = (ULONG)attrs;
    n++;
    dto = MTLegacyCreateDT(mtl, name, dtlist);
    if (dto == NULL) {
        return NULL;
    }
    wrap = NewObjectA(cl, NULL, TAG_END);
    if (wrap == NULL) {
        MTLegacyDisposeDT(mtl, dto);
        return NULL;
    }
    tstate = attrs;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        ti = tag->ti_Tag;
        if (ti == MTA_UserData || ti == GA_UserData || ti == GA_ID) {
            SetAttrs(wrap, ti, tag->ti_Data, TAG_END);
        }
    }
    SetAttrs(wrap, MTA_LegacyDTObject, (ULONG)dto, TAG_END);
    if (mtn != NULL && mtn->mtn_Header != NULL) {
        SetAttrs(wrap, MTA_BaseName, (ULONG)mtn->mtn_Header->mth_BaseName, TAG_END);
    }
    return wrap;
}

void
MTLegacyWrapClassInit(struct MediaTypesLib *mtl)
{
    Class *cl;

    if (mtl == NULL || LegacyWrapClass != NULL) {
        return;
    }
    cl = MakeClass(LegacyWrapClassName, MEDIATYPESCLASS, NULL,
        sizeof(struct LegacyWrapData), 0);
    if (cl == NULL) {
        return;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)legacy_dispatch;
    AddClass(cl);
    LegacyWrapClass = cl;
    mtl->mtl_LegacyWrapClass = cl;
}

void
MTLegacyWrapClassClear(void)
{
    /* Class pointer already FreeClass'd by MTClassExpunge. */
    LegacyWrapClass = NULL;
}

static MT_BOOPSI_DISPATCH(legacy_dispatch)
{
    ULONG rv;

    switch (msg->MethodID) {
        case OM_NEW:
            rv = legacy_new(cl, obj, (struct opSet *)msg);
            break;
        case OM_DISPOSE:
            rv = legacy_dispose(cl, obj, (struct opSet *)msg);
            break;
        case OM_SET:
            rv = legacy_set(cl, obj, (struct opSet *)msg);
            break;
        case OM_GET:
            rv = legacy_get(cl, obj, (struct opGet *)msg);
            break;
        default:
            if (msg->MethodID >= 0x600) {
                rv = legacy_domethod(cl, obj, msg);
            } else {
                rv = DoSuperMethodA(cl, obj, msg);
            }
            break;
    }
    return rv;
}

static ULONG
legacy_new(Class *cl, Object *obj, struct opSet *ops)
{
    struct LegacyWrapData *lwd;

    /* OM_NEW: allocate via superclass first, then touch INST_DATA. */
    obj = (Object *)DoSuperMethodA(cl, obj, (Msg)ops);
    if (obj == NULL) {
        return 0;
    }
    lwd = (struct LegacyWrapData *)INST_DATA(cl, obj);
    lwd->lwd_DTObject = NULL;
    lwd->lwd_BaseName = NULL;
    lwd->lwd_Flags = 0;
    return (ULONG)obj;
}

static ULONG
legacy_dispose(Class *cl, Object *obj, struct opSet *ops)
{
    struct LegacyWrapData *lwd;
    struct MediaTypesLib *mtl;

    lwd = (struct LegacyWrapData *)INST_DATA(cl, obj);
    mtl = MediaTypesBase;
    if (lwd->lwd_DTObject != NULL && mtl != NULL) {
        MTLegacyDisposeDT(mtl, lwd->lwd_DTObject);
        lwd->lwd_DTObject = NULL;
    }
    return DoSuperMethod(cl, obj, OM_DISPOSE, ops);
}

static ULONG
legacy_get(Class *cl, Object *obj, struct opGet *opg)
{
    struct LegacyWrapData *lwd;
    struct MediaTypesLib *mtl;
    struct TagItem tlist[3];
    ULONG rv;

    lwd = (struct LegacyWrapData *)INST_DATA(cl, obj);
    mtl = MediaTypesBase;
    if (opg->opg_AttrID == MTA_LegacyDTObject) {
        *(opg->opg_Storage) = (ULONG)lwd->lwd_DTObject;
        return 1;
    }
    if (lwd->lwd_DTObject != NULL && mtl != NULL) {
        tlist[0].ti_Tag = opg->opg_AttrID;
        tlist[0].ti_Data = (ULONG)opg->opg_Storage;
        tlist[1].ti_Tag = TAG_DONE;
        tlist[1].ti_Data = 0;
        rv = MTLegacyGetAttrs(mtl, lwd->lwd_DTObject, tlist);
        if (rv != 0) {
            return 1;
        }
    }
    return DoSuperMethod(cl, obj, OM_GET, opg);
}

static ULONG
legacy_set(Class *cl, Object *obj, struct opSet *ops)
{
    struct LegacyWrapData *lwd;
    struct MediaTypesLib *mtl;
    struct TagItem *tag;
    struct TagItem *tstate;
    ULONG tid;

    lwd = (struct LegacyWrapData *)INST_DATA(cl, obj);
    mtl = MediaTypesBase;
    tstate = ops->ops_AttrList;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        tid = tag->ti_Tag;
        if (tid == MTA_LegacyDTObject) {
            lwd->lwd_DTObject = (Object *)tag->ti_Data;
        }
    }
    if (lwd->lwd_DTObject != NULL && mtl != NULL) {
        MTLegacySetAttrs(mtl, lwd->lwd_DTObject, NULL, NULL, ops->ops_AttrList);
    }
    return DoSuperMethod(cl, obj, OM_SET, ops);
}

static ULONG
legacy_domethod(Class *cl, Object *obj, Msg msg)
{
    struct LegacyWrapData *lwd;
    struct MediaTypesLib *mtl;

    lwd = (struct LegacyWrapData *)INST_DATA(cl, obj);
    mtl = MediaTypesBase;
    if (lwd->lwd_DTObject != NULL && mtl != NULL) {
        return MTLegacyDoMethod(mtl, lwd->lwd_DTObject, NULL, NULL, msg);
    }
    return 0;
}

ULONG
MTLegacyForwardMethod(Object *wrap, Msg msg)
{
    struct LegacyWrapData *lwd;
    struct MediaTypesLib *mtl;

    if (wrap == NULL) {
        return 0;
    }
    lwd = (struct LegacyWrapData *)INST_DATA(LegacyWrapClass, wrap);
    mtl = MediaTypesBase;
    if (lwd == NULL || lwd->lwd_DTObject == NULL || mtl == NULL) {
        return 0;
    }
    return MTLegacyDoMethod(mtl, lwd->lwd_DTObject, NULL, NULL, msg);
}
