/*
 * mt_host.c - host services, datatypes/fastforward lazy open.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>

#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>

struct Library *
MTOpenDataTypes(struct MediaTypesLib *mtl)
{
    if (mtl == NULL) {
        return NULL;
    }
    if (mtl->mtl_DataTypesBase == NULL) {
        mtl->mtl_DataTypesBase = OpenLibrary("datatypes.library", 39);
    }
    return mtl->mtl_DataTypesBase;
}

void
MTCloseDataTypes(struct MediaTypesLib *mtl)
{
    if (mtl == NULL) {
        return;
    }
    if (mtl->mtl_DataTypesBase != NULL) {
        CloseLibrary(mtl->mtl_DataTypesBase);
        mtl->mtl_DataTypesBase = NULL;
    }
}

struct Library *
MTOpenFastForward(struct MediaTypesLib *mtl)
{
    if (mtl == NULL) {
        return NULL;
    }
    if (mtl->mtl_FastForwardBase == NULL) {
        mtl->mtl_FastForwardBase = OpenLibrary("fastforward.library", 1);
    }
    if (mtl->mtl_FastForwardBase != NULL) {
        mtl->mtl_FFRefCount++;
    }
    return mtl->mtl_FastForwardBase;
}

void
MTCloseFastForward(struct MediaTypesLib *mtl)
{
    if (mtl == NULL) {
        return;
    }
    if (mtl->mtl_FFRefCount > 0) {
        mtl->mtl_FFRefCount--;
    }
    if (mtl->mtl_FFRefCount == 0 && mtl->mtl_FastForwardBase != NULL) {
        CloseLibrary(mtl->mtl_FastForwardBase);
        mtl->mtl_FastForwardBase = NULL;
    }
}
