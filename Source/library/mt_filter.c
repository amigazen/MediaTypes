/*
 * mt_filter.c - filter.mediatype chain (gzip identity stub).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <libraries/filterclass.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

static Class *FilterClass = NULL;

static MT_BOOPSI_DISPATCH(filter_dispatch);

void
MTFilterClassInit(struct MediaTypesLib *mtl)
{
    Class *cl;

    if (mtl == NULL || FilterClass != NULL) {
        return;
    }
    cl = MakeClass(FILTERMEDIATYPECLASS, MEDIATYPESCLASS, NULL, 0, 0);
    if (cl == NULL) {
        return;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)filter_dispatch;
    AddClass(cl);
    FilterClass = cl;
    mtl->mtl_FilterClass = cl;
}

static MT_BOOPSI_DISPATCH(filter_dispatch)
{
    (void)obj;
    switch (msg->MethodID) {
        case MTM_FILTERPUSH:
        case MTM_FILTERWRITE:
        case MTM_FILTERTYPE:
            return 0;
        default:
            return DoSuperMethodA(cl, obj, msg);
    }
}

LONG
MTFilterChainProcess(struct MediaTypesLib *mtl, STRPTR inMime, APTR inData, ULONG inLen,
    ULONG eof, STRPTR *outMime, APTR *outData, ULONG *outLen)
{
    if (mtl == NULL || inData == NULL || outMime == NULL || outData == NULL || outLen == NULL) {
        return 0;
    }
    if (inMime != NULL && Stricmp(inMime, "application/gzip") == 0) {
        *outMime = "application/octet-stream";
    } else {
        *outMime = inMime;
    }
    *outData = inData;
    *outLen = inLen;
    (void)eof;
    return 1;
}
