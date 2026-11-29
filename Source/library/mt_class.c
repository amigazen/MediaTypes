/*
 * mt_class.c - mediatypesclass root (V51).
 */

#include <exec/types.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/alib.h>

#include <intuition/gadgetclass.h>
#include <intuition/classes.h>
#include <intuition/cghooks.h>

#include <libraries/mediatypesclass.h>
#include <libraries/metadataclass.h>
#include <libraries/mtimage.h>
#include <libraries/mtinterface.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

static MT_BOOPSI_DISPATCH(mtclass_dispatch);

Class *
MTObtainEngine(struct MediaTypesLib *mtl)
{
    if (mtl == NULL) {
        return NULL;
    }
    return mtl->mtl_MTClass;
}

void
MTClassInit(struct MediaTypesLib *mtl)
{
    Class *cl;

    if (mtl == NULL || mtl->mtl_MTClass != NULL) {
        return;
    }
    cl = MakeClass(MEDIATYPESCLASS, "gadgetclass", NULL,
        sizeof(struct MTObjectData), 0);
    if (cl == NULL) {
        return;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)mtclass_dispatch;
    AddClass(cl);
    mtl->mtl_MTClass = cl;
}

static ULONG
mt_count_internal_subclasses(struct MediaTypesLib *mtl)
{
    ULONG n;

    n = 0;
    if (mtl->mtl_FilterClass != NULL) {
        n++;
    }
    if (mtl->mtl_ContainerClass != NULL) {
        n++;
    }
    if (mtl->mtl_MusicClass != NULL) {
        n++;
    }
    if (mtl->mtl_DocumentClass != NULL) {
        n++;
    }
    if (mtl->mtl_LegacyWrapClass != NULL) {
        n++;
    }
    if (mtl->mtl_PictureClass != NULL) {
        n++;
    }
    return n;
}

static BOOL
mt_class_has_objects(Class *cl)
{
    if (cl == NULL) {
        return FALSE;
    }
    return (BOOL)(cl->cl_ObjectCount != 0);
}

/*
 * Tear down public classes.  Returns FALSE if a .mediatype plugin (or
 * live object) still subclasses/uses mediatypesclass — caller must
 * abort Expunge and leave the library resident (FlushLibs order is
 * undefined; freeing the superclass first panics).
 *
 * Preflight only — never free half the tree then bail.
 */
BOOL
MTClassExpunge(struct MediaTypesLib *mtl)
{
    ULONG internal;

    if (mtl == NULL) {
        return TRUE;
    }

    if (mt_class_has_objects(mtl->mtl_FilterClass) ||
        mt_class_has_objects(mtl->mtl_ContainerClass) ||
        mt_class_has_objects(mtl->mtl_MusicClass) ||
        mt_class_has_objects(mtl->mtl_DocumentClass) ||
        mt_class_has_objects(mtl->mtl_LegacyWrapClass) ||
        mt_class_has_objects(mtl->mtl_PictureClass) ||
        mt_class_has_objects(mtl->mtl_MTClass)) {
        return FALSE;
    }

    if (mtl->mtl_MTClass != NULL) {
        internal = mt_count_internal_subclasses(mtl);
        /* External .mediatype classes still subclass mediatypesclass. */
        if (mtl->mtl_MTClass->cl_SubclassCount > internal) {
            return FALSE;
        }
    }

    if (mtl->mtl_FilterClass != NULL) {
        RemoveClass(mtl->mtl_FilterClass);
        FreeClass(mtl->mtl_FilterClass);
        mtl->mtl_FilterClass = NULL;
    }
    if (mtl->mtl_ContainerClass != NULL) {
        RemoveClass(mtl->mtl_ContainerClass);
        FreeClass(mtl->mtl_ContainerClass);
        mtl->mtl_ContainerClass = NULL;
    }
    if (mtl->mtl_MusicClass != NULL) {
        RemoveClass(mtl->mtl_MusicClass);
        FreeClass(mtl->mtl_MusicClass);
        mtl->mtl_MusicClass = NULL;
    }
    if (mtl->mtl_DocumentClass != NULL) {
        RemoveClass(mtl->mtl_DocumentClass);
        FreeClass(mtl->mtl_DocumentClass);
        mtl->mtl_DocumentClass = NULL;
    }
    if (mtl->mtl_LegacyWrapClass != NULL) {
        RemoveClass(mtl->mtl_LegacyWrapClass);
        FreeClass(mtl->mtl_LegacyWrapClass);
        mtl->mtl_LegacyWrapClass = NULL;
        MTLegacyWrapClassClear();
    }
    if (mtl->mtl_PictureClass != NULL) {
        RemoveClass(mtl->mtl_PictureClass);
        FreeClass(mtl->mtl_PictureClass);
        mtl->mtl_PictureClass = NULL;
    }
    if (mtl->mtl_MTClass != NULL) {
        if (mtl->mtl_MTClass->cl_SubclassCount != 0 ||
            mtl->mtl_MTClass->cl_ObjectCount != 0) {
            return FALSE;
        }
        RemoveClass(mtl->mtl_MTClass);
        FreeClass(mtl->mtl_MTClass);
        mtl->mtl_MTClass = NULL;
    }
    return TRUE;
}

static BOOL
mtclass_metadata_set(struct MTObjectData *d, struct TagItem *ti)
{
    struct MTImage *img;
    struct MTImage *old;

    switch (ti->ti_Tag) {
    case MTA_MetadataList:
        d->mto_Metadata = (APTR)ti->ti_Data;
        return TRUE;
    case MTA_MetadataReady:
        if (ti->ti_Data) {
            d->mto_MetadataFlags |= MMOF_READY;
        } else {
            d->mto_MetadataFlags &= ~MMOF_READY;
        }
        return TRUE;
    case MTA_MetadataDirty:
        if (ti->ti_Data) {
            d->mto_MetadataFlags |= MMOF_DIRTY;
        } else {
            d->mto_MetadataFlags &= ~MMOF_DIRTY;
        }
        return TRUE;
    case MTA_MetadataCount:
        d->mto_MetadataCount = (ULONG)ti->ti_Data;
        return TRUE;
    case MTA_MetadataOnly:
        if (ti->ti_Data) {
            d->mto_Flags |= MMOF_METADATA_ONLY;
        }
        return TRUE;
    case MTA_MTImage:
        /*
         * Attach a decoded master for write/convert. Bumps the image
         * refcount; replacing an existing image releases the old one.
         */
        img = (struct MTImage *)ti->ti_Data;
        old = d->mto_Image;
        if (img == old) {
            return TRUE;
        }
        if (img != NULL) {
            ObtainSemaphore(&img->mti_Lock);
            img->mti_RefCount++;
            ReleaseSemaphore(&img->mti_Lock);
        }
        d->mto_Image = img;
        if (old != NULL && MediaTypesBase != NULL) {
            MTReleaseImage(MediaTypesBase, old);
        }
        return TRUE;
    case MTA_PlayMode:
        if (d->mto_Image != NULL) {
            ObtainSemaphore(&d->mto_Image->mti_Lock);
            d->mto_Image->mti_PlayMode = (ULONG)ti->ti_Data;
            ReleaseSemaphore(&d->mto_Image->mti_Lock);
        }
        return TRUE;
    default:
        return FALSE;
    }
}

static BOOL
mtclass_metadata_get(struct MTObjectData *d, ULONG attr, ULONG *out)
{
    switch (attr) {
    case MTA_MetadataList:
        *out = (ULONG)d->mto_Metadata;
        return TRUE;
    case MTA_MetadataReady:
        *out = (d->mto_MetadataFlags & MMOF_READY) ? TRUE : FALSE;
        return TRUE;
    case MTA_MetadataDirty:
        *out = (d->mto_MetadataFlags & MMOF_DIRTY) ? TRUE : FALSE;
        return TRUE;
    case MTA_MetadataCount:
        *out = d->mto_MetadataCount;
        return TRUE;
    case MTA_MTSource:
        *out = (ULONG)d->mto_Source;
        return TRUE;
    case MTA_MTImage:
        *out = (ULONG)d->mto_Image;
        return TRUE;
    case MTA_MediaType:
        *out = (ULONG)d->mto_MediaType;
        return TRUE;
    case MTA_BaseName:
        *out = 0;
        if (d->mto_MediaType != NULL &&
            d->mto_MediaType->mtn_Header != NULL) {
            *out = (ULONG)d->mto_MediaType->mtn_Header->mth_BaseName;
        }
        return TRUE;
    case MTA_Name:
        *out = (ULONG)d->mto_Name;
        return TRUE;
    case MTA_SourceType:
        *out = d->mto_SourceType;
        return TRUE;
    case MTA_Scalable:
        *out = FALSE;
        if (d->mto_MediaType != NULL &&
            (d->mto_MediaType->mtn_Flags & MTNF_SCALABLE)) {
            *out = TRUE;
        }
        return TRUE;
    case MTA_Memory:
    case MTA_MemoryChip:
    case MTA_MemoryFast:
        *out = 0;
        if (d->mto_Image != NULL) {
            ObtainSemaphore(&d->mto_Image->mti_Lock);
            if (attr == MTA_Memory) {
                *out = d->mto_Image->mti_Memory;
            } else if (attr == MTA_MemoryChip) {
                *out = d->mto_Image->mti_MemoryChip;
            } else {
                *out = d->mto_Image->mti_MemoryFast;
            }
            ReleaseSemaphore(&d->mto_Image->mti_Lock);
        }
        return TRUE;
    case MTA_PlayMode:
        *out = MTPLAY_OFF;
        if (d->mto_Image != NULL) {
            ObtainSemaphore(&d->mto_Image->mti_Lock);
            *out = d->mto_Image->mti_PlayMode;
            ReleaseSemaphore(&d->mto_Image->mti_Lock);
        }
        return TRUE;
    default:
        return FALSE;
    }
}

static MT_BOOPSI_DISPATCH(mtclass_dispatch)
{
    struct MTObjectData *d;
    struct opSet *ops;
    struct opGet *opg;
    struct TagItem *ti;
    struct TagItem *next;
    ULONG handled;

    /*
     * Never INST_DATA on OM_NEW — obj is not an instance yet (BOOPSI
     * passes the class / trueclass placeholder).
     */
    switch (msg->MethodID) {
    case OM_NEW:
        obj = (Object *)DoSuperMethodA(cl, obj, msg);
        if (obj != NULL) {
            d = INST_DATA(cl, obj);
            d->mto_Metadata = NULL;
            d->mto_MetadataFlags = 0;
            d->mto_MetadataCount = 0;
            d->mto_Source = NULL;
            d->mto_Image = NULL;
            d->mto_ClassLib = NULL;
            d->mto_Flags = 0;
            ops = (struct opSet *)msg;
            next = ops->ops_AttrList;
            while ((ti = NextTagItem(&next)) != NULL) {
                mtclass_metadata_set(d, ti);
            }
        }
        return (ULONG)obj;

    case OM_DISPOSE:
        /* MTDisposeObject already dropped source/image/metadata/classlib. */
        d = INST_DATA(cl, obj);
        if (d->mto_Metadata != NULL) {
            MTAttachedMetadataDispose(MediaTypesBase, d->mto_Metadata);
            d->mto_Metadata = NULL;
        }
        return DoSuperMethodA(cl, obj, msg);

    case OM_SET:
    case OM_UPDATE:
        d = INST_DATA(cl, obj);
        handled = 0;
        ops = (struct opSet *)msg;
        next = ops->ops_AttrList;
        while ((ti = NextTagItem(&next)) != NULL) {
            if (mtclass_metadata_set(d, ti)) {
                handled++;
            }
        }
        return DoSuperMethodA(cl, obj, msg) + handled;

    case OM_GET:
        d = INST_DATA(cl, obj);
        opg = (struct opGet *)msg;
        if (opg->opg_AttrID == MTA_SupportedInterfaces) {
            *opg->opg_Storage = MTObjectInterfaces(MediaTypesBase, obj);
            return 1;
        }
        if (mtclass_metadata_get(d, opg->opg_AttrID, opg->opg_Storage)) {
            return 1;
        }
        return DoSuperMethodA(cl, obj, msg);

    case MTM_GETINTERFACE:
        /*
         * Reached when no subclass implements the requested interface
         * natively: answer with the library adapter, if the object
         * qualifies.  This is what lets flat format classes share the
         * standard interfaces without a picture/sound root class.
         */
        {
            struct mtGetInterface *gi = (struct mtGetInterface *)msg;
            struct MTInterface *iface;

            iface = MTDefaultInterface(MediaTypesBase, obj, gi->mtgi_ID,
                gi->mtgi_Version);
            if (gi->mtgi_Storage != NULL) {
                *gi->mtgi_Storage = iface;
            }
            return (ULONG)iface;
        }

    case MTM_PUSHDATA:
        {
            struct mtPushData *pd = (struct mtPushData *)msg;

            return (ULONG)MTStreamPushData(MediaTypesBase, obj,
                pd->mtpd_Data, pd->mtpd_Length, pd->mtpd_Flags);
        }

    case MTM_FLUSHDATA:
        return (ULONG)MTStreamFlushData(MediaTypesBase, obj);

    case MTM_ABORTLOAD:
        return (ULONG)MTStreamAbortLoad(MediaTypesBase, obj);

    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}
