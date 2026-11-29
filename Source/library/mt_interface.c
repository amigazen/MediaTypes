/*
 * mt_interface.c - runtime interfaces and media type enumeration (V51).
 *
 * See <libraries/mtinterface.h> for the model.  This module provides:
 *
 *   - the library adapters returned by mediatypesclass for MTM_GETINTERFACE
 *     (picture, decoder access, metadata), so a flat format class gets the
 *     standard method tables without deriving from a domain root;
 *   - GetMTInterfaceA(), which asks the object (native tables win);
 *   - ListMediaTypesA() / FreeMediaTypeList() / MediaTypeHasInterface()
 *     for interrogating the registry without creating objects.
 *
 * Type-level answers are derived from what the library can prove without
 * loading a plugin: the DTHD group, the MTCA interface bits, and whether a
 * native LIBS:MediaTypes/<base>.mediatype exists (legacy datatype wrappers
 * have no decoder, so they are not offered the picture/decoder adapters).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/intuition.h>
#include <proto/alib.h>
#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/metadataclass.h>
#include <libraries/capabilityclass.h>
#include <libraries/mtdecoder.h>
#include <libraries/mtinterface.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#define MT_PLUGIN_PATH_MAX  128

/*****************************************************************************/
/* Qualification                                                             */
/*****************************************************************************/

static ULONG
mt_type_group(struct MediaType *mt)
{
    if (mt == NULL || mt->mtn_Header == NULL) {
        return 0;
    }
    return mt->mtn_Header->mth_GroupID;
}

static BOOL
mt_group_is_picture(ULONG group)
{
    return (BOOL)(group == GID_PICTURE || group == GID_ANIMATION);
}

/*
 * TRUE if a native class library exists for the type.  Checks the
 * in-memory library list first (no DOS), then LIBS:MediaTypes/ - the same
 * place MTNewObjectA's OpenLibrary("MediaTypes/<base>.mediatype") loads
 * from.  The disk check needs a Process; plain tasks rely on the list.
 */
static BOOL
mt_type_has_plugin(struct MediaType *mt)
{
    UBYTE path[MT_PLUGIN_PATH_MAX];
    STRPTR base;
    struct Task *me;
    struct Process *pr;
    APTR oldwin;
    BPTR lock;
    ULONG n;
    BOOL found;

    if (mt == NULL || mt->mtn_Header == NULL) {
        return FALSE;
    }
    /* One Lock()/LibList probe per MediaType for the life of the registry. */
    if (mt->mtn_Flags & MTNF_PLUGIN_CHECKED) {
        return (BOOL)((mt->mtn_Flags & MTNF_PLUGIN_PRESENT) != 0);
    }
    base = mt->mtn_Header->mth_BaseName;
    if (base == NULL || base[0] == '\0') {
        mt->mtn_Flags |= MTNF_PLUGIN_CHECKED;
        return FALSE;
    }
    n = MT_StrLen((char *)base);
    if (n + 28 >= MT_PLUGIN_PATH_MAX) {
        mt->mtn_Flags |= MTNF_PLUGIN_CHECKED;
        return FALSE;
    }
    Strncpy((STRPTR)path, (CONST_STRPTR)base, sizeof(path));
    Strncat((STRPTR)path, (CONST_STRPTR)".mediatype", sizeof(path));
    Forbid();
    found = (BOOL)(FindName(&SysBase->LibList, (STRPTR)path) != NULL);
    Permit();
    if (!found) {
        me = FindTask(NULL);
        if (me->tc_Node.ln_Type == NT_PROCESS) {
            pr = (struct Process *)me;
            Strncpy((STRPTR)path, (CONST_STRPTR)"LIBS:MediaTypes/", sizeof(path));
            Strncat((STRPTR)path, (CONST_STRPTR)base, sizeof(path));
            Strncat((STRPTR)path, (CONST_STRPTR)".mediatype", sizeof(path));
            oldwin = pr->pr_WindowPtr;
            pr->pr_WindowPtr = (APTR)-1;
            lock = Lock((STRPTR)path, ACCESS_READ);
            pr->pr_WindowPtr = oldwin;
            if (lock != 0) {
                UnLock(lock);
                found = TRUE;
            }
        }
    }
    mt->mtn_Flags |= MTNF_PLUGIN_CHECKED;
    if (found) {
        mt->mtn_Flags |= MTNF_PLUGIN_PRESENT;
    }
    return found;
}

/* Bits every mediatypesclass object honours through the root class. */
#define MT_ROOT_INTERFACES  (MTI_IDENTITY | MTI_SOURCE | MTI_METADATA)

static ULONG
mt_type_interfaces(struct MediaType *mt, BOOL plugin)
{
    ULONG bits;

    bits = MT_ROOT_INTERFACES;
    if (mt != NULL) {
        bits |= mt->mtn_Interfaces;
        if (plugin && mt_group_is_picture(mt_type_group(mt))) {
            bits |= MTI_PRESENTATION;
        }
    }
    return bits;
}

static ULONG
mt_type_iface_from_mtif(struct MediaType *mt, ULONG iid)
{
    struct Node *n;
    struct MTIfaceEntry *ie;
    ULONG best;

    best = 0;
    if (mt == NULL || !(mt->mtn_Flags & MTNF_IFACE_EXPLICIT)) {
        return 0;
    }
    for (n = mt->mtn_IfaceList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        ie = (struct MTIfaceEntry *)n;
        if (ie->mie_ID == iid && (ULONG)ie->mie_Version > best) {
            best = ie->mie_Version;
        }
    }
    return best;
}

static ULONG
mt_type_iface_version(struct MediaType *mt, ULONG iid, BOOL plugin)
{
    ULONG from_mtif;

    from_mtif = mt_type_iface_from_mtif(mt, iid);
    if (from_mtif != 0) {
        return from_mtif;
    }
    switch (iid) {
    case MTIID_METADATA:
        return MTIV_METADATA;
    case MTIID_PICTURE:
        if (plugin && mt_group_is_picture(mt_type_group(mt))) {
            return MTIV_PICTURE;
        }
        return 0;
    case MTIID_DECODER:
        if (plugin && mt_group_is_picture(mt_type_group(mt))) {
            return MTIV_DECODER;
        }
        return 0;
    case MTIID_ENGINE:
        /* Native plugins always expose an engine table (adapter or native). */
        if (plugin) {
            return MTIV_ENGINE;
        }
        return 0;
    case MTIID_SEGMENTS:
        /* Only when the descriptor lists it; no silent claim. */
        return 0;
    default:
        return 0;
    }
}

ULONG
MTMediaTypeHasInterface(struct MediaTypesLib *mtl, struct MediaType *mt,
    ULONG iid)
{
    (void)mtl;
    if (mt == NULL) {
        return 0;
    }
    if (iid == MTIID_METADATA) {
        return MTIV_METADATA;
    }
    return mt_type_iface_version(mt, iid, mt_type_has_plugin(mt));
}

/*
 * An object qualifies for the picture/decoder adapters when it was built
 * by a native plugin class for a picture-group type, or already carries a
 * decoded MTImage (e.g. a picture produced by a converter).
 */
static BOOL
mt_object_is_picture(struct MediaTypesLib *mtl, Object *o)
{
    struct MTObjectData *mod;

    if (mtl == NULL || o == NULL || mtl->mtl_MTClass == NULL) {
        return FALSE;
    }
    mod = INST_DATA(mtl->mtl_MTClass, o);
    if (mod->mto_Image != NULL && mod->mto_Image->mti_Width > 0) {
        return TRUE;
    }
    if (mod->mto_ClassLib != NULL &&
        mt_group_is_picture(mt_type_group(mod->mto_MediaType))) {
        return TRUE;
    }
    return FALSE;
}

ULONG
MTObjectInterfaces(struct MediaTypesLib *mtl, Object *o)
{
    struct MTObjectData *mod;
    ULONG bits;

    bits = MT_ROOT_INTERFACES;
    if (mtl == NULL || o == NULL || mtl->mtl_MTClass == NULL) {
        return bits;
    }
    mod = INST_DATA(mtl->mtl_MTClass, o);
    if (mod->mto_MediaType != NULL) {
        bits |= mod->mto_MediaType->mtn_Interfaces;
    }
    if (mt_object_is_picture(mtl, o)) {
        bits |= MTI_PRESENTATION;
    }
    return bits;
}

/*****************************************************************************/
/* Picture adapter                                                           */
/*****************************************************************************/

static CONST ULONG mt_pic_methods[] = {
    MTM_OBTAINDECODER, MTM_RELEASEDECODER, 0
};

static LONG __STDARGS__ __SAVE_DS__
mt_pic_decode(struct MTPictureIface *self, Object *o, struct TagItem *tags)
{
    struct MediaTypesLib *mtl;
    struct MTObjectData *mod;
    struct MTJob *job;
    struct TagItem jt[3];
    LONG rc;

    (void)self;
    mtl = MediaTypesBase;
    if (mtl == NULL || o == NULL || mtl->mtl_MTClass == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    mod = INST_DATA(mtl->mtl_MTClass, o);
    if (mod->mto_Image != NULL && (mod->mto_Image->mti_Flags & MTIF_COMPLETE)) {
        return MTERROR_OK;
    }
    jt[0].ti_Tag = MTJA_Object;
    jt[0].ti_Data = (ULONG)o;
    jt[1].ti_Tag = MTJA_Sync;
    jt[1].ti_Data = TRUE;
    jt[2].ti_Tag = (tags != NULL) ? TAG_MORE : TAG_DONE;
    jt[2].ti_Data = (ULONG)tags;
    job = MTSubmitJobA(mtl, jt);
    if (job == NULL) {
        return MTERROR_NO_MEMORY;
    }
    rc = job->mtj_Error;
    MTFreeJob(mtl, job);
    return rc;
}

static LONG __STDARGS__ __SAVE_DS__
mt_pic_getinfo(struct MTPictureIface *self, Object *o,
    struct MTPictureInfo *info)
{
    struct MediaTypesLib *mtl;
    struct MTObjectData *mod;
    struct MTImage *img;
    LONG rc;

    mtl = MediaTypesBase;
    if (mtl == NULL || o == NULL || info == NULL || mtl->mtl_MTClass == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    mod = INST_DATA(mtl->mtl_MTClass, o);
    img = mod->mto_Image;
    if (img == NULL || img->mti_Width == 0) {
        rc = mt_pic_decode(self, o, NULL);
        if (rc != MTERROR_OK) {
            return rc;
        }
        img = mod->mto_Image;
        if (img == NULL || img->mti_Width == 0) {
            return MTERROR_NOT_AVAILABLE;
        }
    }
    ObtainSemaphoreShared(&img->mti_Lock);
    info->mpin_Width = img->mti_Width;
    info->mpin_Height = img->mti_Height;
    info->mpin_PixFmt = img->mti_PixFmt;
    info->mpin_Flags = img->mti_Flags;
    info->mpin_ReadyRows = img->mti_ReadyRows;
    info->mpin_FrameCount = 1;
    ReleaseSemaphore(&img->mti_Lock);
    return MTERROR_OK;
}

static struct MTImage * __STDARGS__ __SAVE_DS__
mt_pic_obtainimage(struct MTPictureIface *self, Object *o,
    struct TagItem *tags)
{
    (void)self;
    return MTObtainImageA(MediaTypesBase, o, tags);
}

static VOID __STDARGS__ __SAVE_DS__
mt_pic_releaseimage(struct MTPictureIface *self, struct MTImage *img)
{
    (void)self;
    MTReleaseImage(MediaTypesBase, img);
}

static LONG __STDARGS__ __SAVE_DS__
mt_pic_draw(struct MTPictureIface *self, Object *o, struct RastPort *rp,
    struct Rectangle *src, struct Rectangle *dst, struct TagItem *tags)
{
    struct MediaTypesLib *mtl;
    struct MTObjectData *mod;
    struct MTImage *img;
    LONG rc;

    mtl = MediaTypesBase;
    if (mtl == NULL || o == NULL || rp == NULL || dst == NULL ||
        mtl->mtl_MTClass == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    mod = INST_DATA(mtl->mtl_MTClass, o);
    if (mod->mto_Image == NULL || mod->mto_Image->mti_ReadyRows == 0) {
        rc = mt_pic_decode(self, o, NULL);
        if (rc != MTERROR_OK) {
            return rc;
        }
    }
    img = MTObtainImageA(mtl, o, NULL);
    if (img == NULL) {
        return MTERROR_NO_MEMORY;
    }
    rc = MTDrawImageA(mtl, rp, img, src, dst, tags);
    MTReleaseImage(mtl, img);
    return rc;
}

static struct MTPictureIface mt_pic_iface = {
    {
        MTIID_PICTURE,
        MTIV_PICTURE,
        (UWORD)sizeof(struct MTPictureIface),
        "picture",
        MIFF_ADAPTER,
        mt_pic_methods
    },
    mt_pic_decode,
    mt_pic_getinfo,
    mt_pic_obtainimage,
    mt_pic_releaseimage,
    mt_pic_draw
};

/*****************************************************************************/
/* Decoder-access adapter                                                    */
/*****************************************************************************/

static struct MTDecoderIface * __STDARGS__ __SAVE_DS__
mt_dec_obtain(struct MTDecoderAccessIface *self, Object *o,
    struct TagItem *tags)
{
    struct MediaTypesLib *mtl;
    struct MTObjectData *mod;
    struct MTDecoderIface *store;
    struct mtObtainDecoder obt;

    (void)self;
    mtl = MediaTypesBase;
    if (mtl == NULL || o == NULL || mtl->mtl_MTClass == NULL) {
        return NULL;
    }
    mod = INST_DATA(mtl->mtl_MTClass, o);
    /* First use creates the object-owned image (no extra reference). */
    if (mod->mto_Image == NULL) {
        if (MTObtainImageA(mtl, o, NULL) == NULL) {
            return NULL;
        }
    }
    store = NULL;
    obt.MethodID = MTM_OBTAINDECODER;
    obt.mtod_AttrList = tags;
    obt.mtod_Storage = &store;
    DoMethodA(o, (Msg)&obt);
    if (store == NULL) {
        return NULL;
    }
    store->mdi_Source = mod->mto_Source;
    store->mdi_Image = mod->mto_Image;
    store->mdi_Object = (APTR)o;
    return store;
}

static VOID __STDARGS__ __SAVE_DS__
mt_dec_release(struct MTDecoderAccessIface *self, Object *o,
    struct MTDecoderIface *dec)
{
    struct mtReleaseDecoder rel;

    (void)self;
    if (o == NULL || dec == NULL) {
        return;
    }
    if (dec->mdi_Close != NULL) {
        dec->mdi_Close(dec->mdi_Session);
        dec->mdi_Close = NULL;
    }
    rel.MethodID = MTM_RELEASEDECODER;
    rel.mtrd_Iface = dec;
    DoMethodA(o, (Msg)&rel);
}

static struct MTDecoderAccessIface mt_dec_iface = {
    {
        MTIID_DECODER,
        MTIV_DECODER,
        (UWORD)sizeof(struct MTDecoderAccessIface),
        "decoder",
        MIFF_ADAPTER,
        mt_pic_methods
    },
    mt_dec_obtain,
    mt_dec_release
};

/*****************************************************************************/
/* Metadata adapter                                                          */
/*****************************************************************************/

static CONST ULONG mt_meta_methods[] = {
    MTM_GETMETADATA, MTM_SETMETADATA, MTM_LISTMETADATA, MTM_GETCOVERART, 0
};

static struct MTMetadata * __STDARGS__ __SAVE_DS__
mt_meta_get(struct MTMetadataIface *self, Object *o, ULONG id,
    struct TagItem *tags)
{
    (void)self;
    return MTLVOGetMetadataA(MediaTypesBase, o, id, tags);
}

static LONG __STDARGS__ __SAVE_DS__
mt_meta_set(struct MTMetadataIface *self, Object *o, struct MTMetadata *entry,
    struct TagItem *tags)
{
    (void)self;
    return MTLVOSetMetadataA(MediaTypesBase, o, entry, tags);
}

static struct List * __STDARGS__ __SAVE_DS__
mt_meta_list(struct MTMetadataIface *self, Object *o, struct TagItem *tags)
{
    (void)self;
    return MTLVOListMetadataA(MediaTypesBase, o, tags);
}

static VOID __STDARGS__ __SAVE_DS__
mt_meta_freelist(struct MTMetadataIface *self, struct List *list)
{
    (void)self;
    MTFreeMetadataList(MediaTypesBase, list);
}

static struct MTMetadata * __STDARGS__ __SAVE_DS__
mt_meta_cover(struct MTMetadataIface *self, Object *o, ULONG index,
    struct TagItem *tags)
{
    (void)self;
    return MTLVOGetCoverArtA(MediaTypesBase, o, index, tags);
}

static struct MTMetadataIface mt_meta_iface = {
    {
        MTIID_METADATA,
        MTIV_METADATA,
        (UWORD)sizeof(struct MTMetadataIface),
        "metadata",
        MIFF_ADAPTER,
        mt_meta_methods
    },
    mt_meta_get,
    mt_meta_set,
    mt_meta_list,
    mt_meta_freelist,
    mt_meta_cover
};

/*****************************************************************************/
/* Engine adapter (generic; codecs override with MIFF_NATIVE)                */
/*****************************************************************************/

static LONG __STDARGS__ __SAVE_DS__
mt_eng_getinfo(struct MTEngineIface *self, Object *o,
    struct MTEngineInfo *info)
{
    (void)self;
    (void)o;
    if (info == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    info->mengi_Name = "adapter";
    info->mengi_Version = "51";
    info->mengi_Vendor = "mediatypes.library";
    info->mengi_Flags = 0;
    info->mengi_Copyright = "Copyright (c) AmigaZen / AWebGo contributors";
    info->mengi_SourceURL = "https://github.com/AmigaZen/AWeb";
    info->mengi_License = "See project LICENSE";
    return MTERROR_OK;
}

static struct MTEngineIface mt_eng_iface = {
    {
        MTIID_ENGINE,
        MTIV_ENGINE,
        (UWORD)sizeof(struct MTEngineIface),
        "engine",
        MIFF_ADAPTER,
        NULL
    },
    mt_eng_getinfo
};

/*****************************************************************************/
/* Segments adapter (empty list; codecs override when they expose markers)   */
/*****************************************************************************/

static struct List * __STDARGS__ __SAVE_DS__
mt_seg_list(struct MTSegmentsIface *self, Object *o, struct TagItem *tags)
{
    struct List *l;

    (void)self;
    (void)o;
    (void)tags;
    l = (struct List *)AllocVec(sizeof(struct List), MEMF_PUBLIC | MEMF_CLEAR);
    if (l != NULL) {
        NewList(l);
    }
    return l;
}

static VOID __STDARGS__ __SAVE_DS__
mt_seg_freelist(struct MTSegmentsIface *self, struct List *list)
{
    struct Node *n;

    (void)self;
    if (list == NULL) {
        return;
    }
    while ((n = RemHead(list)) != NULL) {
        FreeVec(n);
    }
    FreeVec(list);
}

static LONG __STDARGS__ __SAVE_DS__
mt_seg_read(struct MTSegmentsIface *self, Object *o, ULONG type, ULONG index,
    struct MTSegment **seg, struct TagItem *tags)
{
    (void)self;
    (void)o;
    (void)type;
    (void)index;
    (void)seg;
    (void)tags;
    return MTERROR_NOT_AVAILABLE;
}

static LONG __STDARGS__ __SAVE_DS__
mt_seg_write(struct MTSegmentsIface *self, Object *o, struct MTSegment *seg,
    struct TagItem *tags)
{
    (void)self;
    (void)o;
    (void)seg;
    (void)tags;
    return MTERROR_UNSUPPORTED;
}

static struct MTSegmentsIface mt_seg_iface = {
    {
        MTIID_SEGMENTS,
        MTIV_SEGMENTS,
        (UWORD)sizeof(struct MTSegmentsIface),
        "segments",
        MIFF_ADAPTER,
        NULL
    },
    mt_seg_list,
    mt_seg_freelist,
    mt_seg_read,
    mt_seg_write
};

/*****************************************************************************/
/* Resolution                                                                */
/*****************************************************************************/

/* mediatypesclass MTM_GETINTERFACE: library adapters for qualifying objects. */
struct MTInterface *
MTDefaultInterface(struct MediaTypesLib *mtl, Object *o, ULONG iid,
    ULONG version)
{
    struct MTInterface *iface;
    struct MTObjectData *mod;

    iface = NULL;
    switch (iid) {
    case MTIID_PICTURE:
        if (mt_object_is_picture(mtl, o)) {
            iface = &mt_pic_iface.mpic_If;
        }
        break;
    case MTIID_DECODER:
        if (mt_object_is_picture(mtl, o)) {
            iface = &mt_dec_iface.mdac_If;
        }
        break;
    case MTIID_METADATA:
        iface = &mt_meta_iface.mmif_If;
        break;
    case MTIID_ENGINE:
        if (mtl != NULL && o != NULL && mtl->mtl_MTClass != NULL) {
            mod = INST_DATA(mtl->mtl_MTClass, o);
            if (mod->mto_ClassLib != NULL || mt_object_is_picture(mtl, o)) {
                iface = &mt_eng_iface.meng_If;
            }
        }
        break;
    case MTIID_SEGMENTS:
        /*
         * Empty adapter only when the type declared SEGMENTS in MTIF, or
         * the object is a native picture (codecs may still override).
         */
        if (mtl != NULL && o != NULL && mtl->mtl_MTClass != NULL) {
            mod = INST_DATA(mtl->mtl_MTClass, o);
            if (mod->mto_MediaType != NULL &&
                mt_type_iface_from_mtif(mod->mto_MediaType, MTIID_SEGMENTS)
                != 0) {
                iface = &mt_seg_iface.mseg_If;
            }
        }
        break;
    default:
        break;
    }
    if (iface != NULL && (ULONG)iface->mif_Version < version) {
        iface = NULL;
    }
    return iface;
}

struct MTInterface *
MTGetInterfaceA(struct MediaTypesLib *mtl, Object *o, ULONG iid,
    struct TagItem *attrs)
{
    struct mtGetInterface gi;
    struct MTInterface *store;
    ULONG version;
    BOOL native;

    if (mtl == NULL || o == NULL || iid == 0) {
        if (mtl != NULL) {
            MTSetLastError(mtl, MTERROR_PARAM_INVALID, 0, NULL);
        }
        return NULL;
    }
    version = GetTagData(MTIT_Version, 1UL, attrs);
    if (version == 0) {
        version = 1;
    }
    native = (BOOL)(GetTagData(MTIT_NativeOnly, FALSE, attrs) != FALSE);

    store = NULL;
    gi.MethodID = MTM_GETINTERFACE;
    gi.mtgi_ID = iid;
    gi.mtgi_Version = version;
    gi.mtgi_Attrs = attrs;
    gi.mtgi_Storage = &store;
    DoMethodA(o, (Msg)&gi);

    /* Never hand back a table that does not match what was asked for. */
    if (store != NULL && (store->mif_ID != iid ||
        (ULONG)store->mif_Version < version)) {
        store = NULL;
    }
    if (store != NULL && native && !(store->mif_Flags & MIFF_NATIVE)) {
        store = NULL;
    }
    if (store == NULL) {
        MTSetLastError(mtl, MTERROR_UNSUPPORTED, (LONG)iid, NULL);
    }
    return store;
}

/*****************************************************************************/
/* Enumeration                                                               */
/*****************************************************************************/

/* First MIME alias registered for mt; caller holds the token lock. */
static STRPTR
mt_primary_mime_locked(struct Token *tok, struct MediaType *mt)
{
    struct Node *n;
    struct MimeAlias *ma;

    for (n = tok->t_MimeList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        ma = (struct MimeAlias *)n;
        if (ma->ma_MediaType == mt) {
            return ma->ma_Mime;
        }
    }
    return NULL;
}

static BOOL
mt_type_has_mime(struct MediaTypesLib *mtl, struct MediaType *mt, STRPTR mime)
{
    struct Token *tok;
    struct Node *n;
    struct MimeAlias *ma;
    BOOL found;

    tok = mtl->mtl_Token;
    found = FALSE;
    ObtainSemaphoreShared(&tok->t_Lock);
    for (n = tok->t_MimeList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        ma = (struct MimeAlias *)n;
        if (ma->ma_MediaType == mt && ma->ma_Mime != NULL &&
            Stricmp(ma->ma_Mime, mime) == 0) {
            found = TRUE;
            break;
        }
    }
    ReleaseSemaphore(&tok->t_Lock);
    return found;
}

/* Append a retained snapshot node for every type on one registry list. */
static BOOL
mt_snapshot_list_locked(struct MediaTypesLib *mtl, struct List *src,
    struct List *out)
{
    struct Node *n;
    struct MediaType *mt;
    struct MTTypeNode *tn;
    UWORD pri;

    for (n = src->lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        mt = (struct MediaType *)n;
        if (mt->mtn_Header == NULL) {
            continue;
        }
        tn = (struct MTTypeNode *)AllocVec(sizeof(struct MTTypeNode),
            MEMF_PUBLIC | MEMF_CLEAR);
        if (tn == NULL) {
            return FALSE;
        }
        pri = mt->mtn_Header->mth_Priority;
        tn->mtyn_Node.ln_Type = NT_USER;
        tn->mtyn_Node.ln_Pri = (BYTE)((pri > 127) ? 127 : pri);
        tn->mtyn_Node.ln_Name = (char *)mt->mtn_Header->mth_BaseName;
        tn->mtyn_MediaType = mt;
        tn->mtyn_GroupID = mt->mtn_Header->mth_GroupID;
        tn->mtyn_MIME = mt_primary_mime_locked(mtl->mtl_Token, mt);
        MTRetainMediaType(mtl, mt);
        AddTail(out, (struct Node *)tn);
    }
    return TRUE;
}

static BOOL
mt_type_matches(struct MediaTypesLib *mtl, struct MTTypeNode *tn,
    BOOL plugin, struct TagItem *attrs)
{
    struct TagItem *tstate;
    struct TagItem *tag;
    struct MediaType *mt;
    STRPTR mime;
    BOOL write_filter;

    mt = tn->mtyn_MediaType;
    mime = (STRPTR)GetTagData(MTLT_MIME, 0UL, attrs);
    write_filter = FALSE;
    tstate = attrs;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        switch (tag->ti_Tag) {
        case MTLT_Interface:
            if (mt_type_iface_version(mt, tag->ti_Data, plugin) == 0) {
                return FALSE;
            }
            break;
        case MTLT_InterfaceMask:
            if ((tn->mtyn_Interfaces & tag->ti_Data) != tag->ti_Data) {
                return FALSE;
            }
            break;
        case MTLT_GroupID:
            if (tn->mtyn_GroupID != tag->ti_Data) {
                return FALSE;
            }
            break;
        case MTLT_Method:
            if (tag->ti_Data == MTM_WRITE) {
                write_filter = TRUE;
                if (!MediaTypeSupportsFormat(mt, MTM_WRITE, mime)) {
                    return FALSE;
                }
            } else if (!MediaTypeSupportsFormat(mt, tag->ti_Data, NULL)) {
                return FALSE;
            }
            break;
        default:
            break;
        }
    }
    /* With an MTM_WRITE filter MTLT_MIME names the output format instead. */
    if (mime != NULL && !write_filter && !mt_type_has_mime(mtl, mt, mime)) {
        return FALSE;
    }
    return TRUE;
}

VOID
MTFreeMediaTypeList(struct MediaTypesLib *mtl, struct List *list)
{
    struct Node *n;
    struct MTTypeNode *tn;

    if (list == NULL) {
        return;
    }
    while ((n = RemHead(list)) != NULL) {
        tn = (struct MTTypeNode *)n;
        MTReleaseMediaType(mtl, tn->mtyn_MediaType);
        FreeVec(tn);
    }
    FreeVec(list);
}

struct List *
MTListMediaTypesA(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    struct List *out;
    struct Token *tok;
    struct Node *n;
    struct Node *next;
    struct MTTypeNode *tn;
    BOOL ok;
    BOOL plugin;

    if (mtl == NULL || mtl->mtl_Token == NULL) {
        return NULL;
    }
    out = (struct List *)AllocVec(sizeof(struct List), MEMF_PUBLIC | MEMF_CLEAR);
    if (out == NULL) {
        MTSetLastError(mtl, MTERROR_NO_MEMORY, 0, NULL);
        return NULL;
    }
    NewList(out);

    /* Phase 1: retained snapshot under the shared registry lock. */
    tok = mtl->mtl_Token;
    ObtainSemaphoreShared(&tok->t_Lock);
    ok = mt_snapshot_list_locked(mtl, &tok->t_IFFList, out);
    if (ok) {
        ok = mt_snapshot_list_locked(mtl, &tok->t_ASCIIList, out);
    }
    if (ok) {
        ok = mt_snapshot_list_locked(mtl, &tok->t_BinaryList, out);
    }
    if (ok) {
        ok = mt_snapshot_list_locked(mtl, &tok->t_AuxList, out);
    }
    ReleaseSemaphore(&tok->t_Lock);
    if (!ok) {
        MTFreeMediaTypeList(mtl, out);
        MTSetLastError(mtl, MTERROR_NO_MEMORY, 0, NULL);
        return NULL;
    }

    /* Phase 2: qualify and filter without the lock (may touch DOS). */
    for (n = out->lh_Head; n->ln_Succ != NULL; n = next) {
        next = n->ln_Succ;
        tn = (struct MTTypeNode *)n;
        plugin = mt_type_has_plugin(tn->mtyn_MediaType);
        tn->mtyn_Interfaces = mt_type_interfaces(tn->mtyn_MediaType, plugin);
        if (!mt_type_matches(mtl, tn, plugin, attrs)) {
            Remove(n);
            MTReleaseMediaType(mtl, tn->mtyn_MediaType);
            FreeVec(tn);
        }
    }
    MTSetLastError(mtl, MTERROR_OK, 0, NULL);
    return out;
}
