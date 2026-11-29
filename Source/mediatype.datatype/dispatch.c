/*
 * dispatch.c - mediatype.datatype BOOPSI dispatcher + class init/exit.
 *
 * Use NDK __ASM__/__SAVE_DS__ (not GCC __asm__) — SAS/C rejects bare __asm__.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/alib.h>

#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <datatypes/datatypesclass.h>

#include <libraries/mediatypesclass.h>
#include <mediatypes/compiler.h>

#include "mtwrap.h"

#define DATATYPENAME   "mediatype.datatype"
#define SUPERCLASSNAME "datatypesclass"

Class *MTWrapClass = NULL;

static MT_BOOPSI_DISPATCH(dispatch)
{
    switch (msg->MethodID) {
        case OM_NEW:
            return MTWrap_New(cl, obj, (struct opSet *)msg);
        case OM_DISPOSE:
            return MTWrap_Dispose(cl, obj, (struct opSet *)msg);
        case OM_SET:
            return MTWrap_Set(cl, obj, (struct opSet *)msg);
        case OM_GET:
            return MTWrap_Get(cl, obj, (struct opGet *)msg);
        default:
            if (msg->MethodID >= 0x600) {
                return MTWrap_Method(cl, obj, msg);
            }
            return DoSuperMethodA(cl, obj, msg);
    }
}

BOOL __ASM__ __SAVE_DS__ InitDatatype(void)
{
    Class *cl;

    cl = MakeClass(DATATYPENAME, SUPERCLASSNAME, NULL,
        sizeof(struct MTWrapInst), 0);
    if (cl == NULL) {
        return FALSE;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)dispatch;
    cl->cl_Dispatcher.h_SubEntry = NULL;
    MTWrapClass = cl;
    AddClass(cl);
    return TRUE;
}

VOID __ASM__ __SAVE_DS__ ExitDatatype(void)
{
    if (MTWrapClass != NULL) {
        RemoveClass(MTWrapClass);
        FreeClass(MTWrapClass);
        MTWrapClass = NULL;
    }
}
