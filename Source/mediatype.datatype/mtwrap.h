#ifndef MTWRAP_H
#define MTWRAP_H

#include <exec/types.h>
#include <intuition/classusr.h>

struct MTWrapInst
{
    Object *mwi_MTObject;
};

extern Class *MTWrapClass;

ULONG MTWrap_New(Class *cl, Object *obj, struct opSet *ops);
ULONG MTWrap_Dispose(Class *cl, Object *obj, struct opSet *ops);
ULONG MTWrap_Set(Class *cl, Object *obj, struct opSet *ops);
ULONG MTWrap_Get(Class *cl, Object *obj, struct opGet *opg);
ULONG MTWrap_Method(Class *cl, Object *obj, Msg msg);

#endif /* MTWRAP_H */
