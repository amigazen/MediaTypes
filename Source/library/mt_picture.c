/*
 * mt_picture.c - optional picture.mediatype public class (V51).
 *
 * Not the superclass of png/jpeg/… — those are flat on mediatypesclass.
 * Remap / DestBitMap / pens follow picture.datatype semantics but live in
 * library helpers (DrawMTImageA + MTIA_Screen). This class remains for
 * "generic picture" apps / domain defaults if needed later.
 */

#include <exec/types.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/alib.h>

#include <intuition/classes.h>
#include <intuition/classusr.h>

#include <libraries/mediatypesclass.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

#define PICTUREMEDIATYPECLASS   "picture.mediatype"

static MT_BOOPSI_DISPATCH(picture_dispatch);

void
MTPictureClassInit(struct MediaTypesLib *mtl)
{
    Class *cl;

    if (mtl == NULL || mtl->mtl_PictureClass != NULL) {
        return;
    }
    if (mtl->mtl_MTClass == NULL) {
        return;
    }
    cl = MakeClass(PICTUREMEDIATYPECLASS, MEDIATYPESCLASS, NULL, 0, 0);
    if (cl == NULL) {
        return;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)picture_dispatch;
    AddClass(cl);
    mtl->mtl_PictureClass = cl;
}

static MT_BOOPSI_DISPATCH(picture_dispatch)
{
    struct MTObjectData *d;

    /* OM_NEW: obj is trueclass — never INST_DATA before DoSuperMethodA. */
    switch (msg->MethodID) {
    case MTM_OBTAINDECODER:
        /* Format subclasses replace this. */
        return 0;
    case MTM_RELEASEDECODER:
        return 0;
    case OM_GET:
        if (MediaTypesBase != NULL && MediaTypesBase->mtl_MTClass != NULL) {
            d = INST_DATA(MediaTypesBase->mtl_MTClass, obj);
            if (d != NULL && ((struct opGet *)msg)->opg_AttrID == MTA_MTImage) {
                *((ULONG *)((struct opGet *)msg)->opg_Storage) = (ULONG)d->mto_Image;
                return 1;
            }
        }
        break;
    default:
        break;
    }
    return DoSuperMethodA(cl, obj, msg);
}
