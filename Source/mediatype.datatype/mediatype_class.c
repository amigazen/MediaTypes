/*
 * mediatype_class.c - wraps mediatypes.library objects for datatypes API.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/alib.h>

#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <datatypes/datatypesclass.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>

#include "mtwrap.h"

struct Library *MediaTypesBase = NULL;

static struct Library *mt_open(void)
{
    if (MediaTypesBase == NULL) {
        MediaTypesBase = OpenLibrary(MEDIATYPESNAME, 50);
    }
    return MediaTypesBase;
}

ULONG
MTWrap_New(Class *cl, Object *obj, struct opSet *ops)
{
    struct MTWrapInst *inst;
    struct TagItem *tags;
    Object *mtobj;
    struct Library *mtl;

    /* OM_NEW: allocate instance via superclass before INST_DATA. */
    obj = (Object *)DoSuperMethodA(cl, obj, (Msg)ops);
    if (obj == NULL) {
        return 0;
    }
    inst = (struct MTWrapInst *)INST_DATA(cl, obj);
    inst->mwi_MTObject = NULL;
    mtl = mt_open();
    if (mtl == NULL) {
        CoerceMethod(cl, obj, OM_DISPOSE);
        return 0;
    }
    tags = ops->ops_AttrList;
    mtobj = ((Object *(*)(APTR, struct TagItem *))((char *)mtl - 72))(
        (APTR)GetTagData(DTA_Name, 0UL, tags), tags);
    if (mtobj == NULL) {
        CoerceMethod(cl, obj, OM_DISPOSE);
        return 0;
    }
    inst->mwi_MTObject = mtobj;
    return (ULONG)obj;
}

ULONG
MTWrap_Dispose(Class *cl, Object *obj, struct opSet *ops)
{
    struct MTWrapInst *inst;
    struct Library *mtl;
    VOID (*dispose)(Object *);

    inst = (struct MTWrapInst *)INST_DATA(cl, obj);
    mtl = mt_open();
    if (inst->mwi_MTObject != NULL && mtl != NULL) {
        dispose = (VOID (*)(Object *))((char *)mtl - 84);
        dispose(inst->mwi_MTObject);
        inst->mwi_MTObject = NULL;
    }
    return DoSuperMethod(cl, obj, OM_DISPOSE, ops);
}

ULONG
MTWrap_Set(Class *cl, Object *obj, struct opSet *ops)
{
    struct MTWrapInst *inst;

    inst = (struct MTWrapInst *)INST_DATA(cl, obj);
    if (inst->mwi_MTObject != NULL) {
        SetGadgetAttrsA((struct Gadget *)inst->mwi_MTObject, NULL, NULL,
            ops->ops_AttrList);
    }
    return DoSuperMethod(cl, obj, OM_SET, ops);
}

ULONG
MTWrap_Get(Class *cl, Object *obj, struct opGet *opg)
{
    struct MTWrapInst *inst;

    inst = (struct MTWrapInst *)INST_DATA(cl, obj);
    if (inst->mwi_MTObject != NULL) {
        GetAttr(opg->opg_AttrID, inst->mwi_MTObject, opg->opg_Storage);
        return 1;
    }
    return DoSuperMethod(cl, obj, OM_GET, opg);
}

ULONG
MTWrap_Method(Class *cl, Object *obj, Msg msg)
{
    struct MTWrapInst *inst;
    struct Library *mtl;
    ULONG (*dom)(Object *, struct Window *, struct Requester *, Msg);

    inst = (struct MTWrapInst *)INST_DATA(cl, obj);
    if (inst->mwi_MTObject == NULL) {
        return DoSuperMethodA(cl, obj, msg);
    }
    mtl = mt_open();
    if (mtl == NULL) {
        return 0;
    }
    dom = (ULONG (*)(Object *, struct Window *, struct Requester *, Msg))
        ((char *)mtl - 144);
    return dom(inst->mwi_MTObject, NULL, NULL, msg);
}
