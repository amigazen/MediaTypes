/*
 * mt_bridge_ff.c - fastforward.library integration.
 */

#include <exec/types.h>
#include <proto/exec.h>
#include <proto/utility.h>

#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>

LONG
MTQueryFFMimeSupport(struct MediaTypesLib *mtl, STRPTR mime)
{
    struct Library *ff;

    if (mtl == NULL || mime == NULL) {
        return 0;
    }
    ff = MTOpenFastForward(mtl);
    if (ff == NULL) {
        return 0;
    }
    (void)mime;
    return 0;
}

Object *
MTOpenFFMovieFromObject(struct MediaTypesLib *mtl, Object *mtobj)
{
    (void)mtl;
    (void)mtobj;
    return NULL;
}
