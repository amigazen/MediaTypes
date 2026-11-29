/*
 * mt_dtglue.c - dynamic calls into datatypes.library (LVO offsets).
 */

#include <exec/types.h>
#include <utility/tagitem.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>

#include <mediatypes/mt_internal.h>

typedef struct MediaType * (*PFN_ODT)(ULONG, APTR, struct TagItem *);
typedef void (*PFN_RDT)(struct MediaType *);
typedef Object * (*PFN_NDTO)(APTR, struct TagItem *);
typedef void (*PFN_DDTO)(Object *);
typedef ULONG (*PFN_SDTA)(Object *, struct Window *, struct Requester *, struct TagItem *);
typedef ULONG (*PFN_GDTA)(Object *, struct TagItem *);
typedef ULONG (*PFN_DMT)(Object *, struct Window *, struct Requester *, Msg);

static Object *
MTDT_NewObjectA(struct Library *dt, APTR name, struct TagItem *tags)
{
    PFN_NDTO fn;

    if (dt == NULL) {
        return NULL;
    }
    fn = (PFN_NDTO)(((ULONG *)dt)[-12]);
    return fn(name, tags);
}

static void
MTDT_DisposeObject(struct Library *dt, Object *o)
{
    PFN_DDTO fn;

    if (dt == NULL || o == NULL) {
        return;
    }
    fn = (PFN_DDTO)(((ULONG *)dt)[-14]);
    fn(o);
}

static ULONG
MTDT_SetAttrsA(struct Library *dt, Object *o, struct Window *w, struct Requester *r,
    struct TagItem *tags)
{
    PFN_SDTA fn;

    if (dt == NULL || o == NULL) {
        return 0;
    }
    fn = (PFN_SDTA)(((ULONG *)dt)[-16]);
    return fn(o, w, r, tags);
}

static ULONG
MTDT_GetAttrsA(struct Library *dt, Object *o, struct TagItem *tags)
{
    PFN_GDTA fn;

    if (dt == NULL || o == NULL) {
        return 0;
    }
    fn = (PFN_GDTA)(((ULONG *)dt)[-18]);
    return fn(o, tags);
}

static ULONG
MTDT_DoMethodA(struct Library *dt, Object *o, struct Window *w, struct Requester *r, Msg msg)
{
    PFN_DMT fn;

    if (dt == NULL || o == NULL) {
        return 0;
    }
    fn = (PFN_DMT)(((ULONG *)dt)[-24]);
    return fn(o, w, r, msg);
}

Object *
MTLegacyCreateDT(struct MediaTypesLib *mtl, APTR name, struct TagItem *attrs)
{
    struct Library *dt;
    Object *o;

    dt = MTOpenDataTypes(mtl);
    if (dt == NULL) {
        return NULL;
    }
    o = MTDT_NewObjectA(dt, name, attrs);
    return o;
}

void
MTLegacyDisposeDT(struct MediaTypesLib *mtl, Object *o)
{
    struct Library *dt;

    dt = MTOpenDataTypes(mtl);
    MTDT_DisposeObject(dt, o);
}

ULONG
MTLegacySetAttrs(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, struct TagItem *tags)
{
    struct Library *dt;

    dt = MTOpenDataTypes(mtl);
    return MTDT_SetAttrsA(dt, o, w, r, tags);
}

ULONG
MTLegacyGetAttrs(struct MediaTypesLib *mtl, Object *o, struct TagItem *tags)
{
    struct Library *dt;

    dt = MTOpenDataTypes(mtl);
    return MTDT_GetAttrsA(dt, o, tags);
}

ULONG
MTLegacyDoMethod(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, Msg msg)
{
    struct Library *dt;

    dt = MTOpenDataTypes(mtl);
    return MTDT_DoMethodA(dt, o, w, r, msg);
}
