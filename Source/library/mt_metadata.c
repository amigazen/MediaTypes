/*
 * mt_metadata.c - universal metadata API for mediatypes.library.
 *
 *  The library owns the in-memory representation of a metadata list and the
 *  IFF MMTD persistence format. Subclasses provide format-specific routines
 *  (read ID3v2, write Exif, parse Vorbis comments, etc.) by overriding the
 *  MTM_GETMETADATA / MTM_SETMETADATA / MTM_EXTRACTMETADATA methods. When the
 *  subclass does not implement these, the helpers in this file fall back
 *  through three layers:
 *
 *    1. MTA_ObjName / MTA_ObjAuthor / MTA_ObjAnnotation / MTA_ObjCopyright /
 *       MTA_ObjVersion  (the classic datatypes attributes - always supported)
 *    2. An attached MMTD sidecar (if MTMXF_SIDECAR was requested at extract)
 *    3. Caller-supplied values held in an internal MTMetadataList attached
 *       to the object via OM_SET / MTA_MetadataList.
 *
 *  All allocation is done with the system pool so consumers can mix and
 *  match entries cheaply; mm_Flags carries ownership bits that govern
 *  DisposeMTMetadata behaviour.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/lists.h>
#include <exec/nodes.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/intuition.h>
#include <proto/iffparse.h>
#include <proto/alib.h>

#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <utility/tagitem.h>
#include <utility/hooks.h>
#include <libraries/iffparse.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/metadataclass.h>
#include <libraries/mtdecoder.h>
#include <libraries/mtimage.h>
#include <libraries/mtsource.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
/*****************************************************************************/
/* Internal helpers                                                           */
/*****************************************************************************/

/* A canonical alias maps the classic datatypes per-object string attributes
 * onto MMD_* identifiers so that consumers can ask for an artist or title
 * without caring whether the underlying object is native mediatypes or a
 * legacy datatypes object wrapped by LegacyDTWrapperClass.
 */
struct MTMDAlias
{
    ULONG  mda_ID;
    ULONG  mda_Attr;       /* MTA_* attribute that carries the value as STRPTR */
};

static const struct MTMDAlias MTMDClassicAliases[] = {
    { MMD_Title,      MTA_ObjName       },
    { MMD_Author,     MTA_ObjAuthor     },
    { MMD_Annotation, MTA_ObjAnnotation },
    { MMD_Copyright,  MTA_ObjCopyright  },
    { MMD_Version,    MTA_ObjVersion    },
    { 0,              0                 }
};

static ULONG MTMDAttrForID(ULONG id)
{
    LONG i;

    for (i = 0; MTMDClassicAliases[i].mda_ID != 0; i++) {
        if (MTMDClassicAliases[i].mda_ID == id) {
            return MTMDClassicAliases[i].mda_Attr;
        }
    }
    return 0;
}

static STRPTR MTStrDup(STRPTR src)
{
    STRPTR dst;
    LONG   len;

    if (src == NULL) {
        return NULL;
    }
    len = MT_StrLen(src) + 1;
    dst = (STRPTR)AllocVec(len, MEMF_PUBLIC);
    if (dst != NULL) {
        CopyMem(src, dst, len);
    }
    return dst;
}

static APTR MTBlobDup(APTR src, ULONG len)
{
    APTR dst;

    if (src == NULL || len == 0) {
        return NULL;
    }
    dst = AllocVec(len, MEMF_PUBLIC);
    if (dst != NULL) {
        CopyMem(src, dst, len);
    }
    return dst;
}

/*****************************************************************************/
/* Entry construction / destruction                                           */
/*                                                                            */
/* AllocMTMetadata receives a tag list that fully describes the entry; the    */
/* string / blob parameters are duplicated by default. The caller can pass    */
/* MMA_OwnsData = TRUE to suppress duplication and transfer ownership.        */
/*****************************************************************************/

struct MTMetadata *
MTAllocMetadata(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    struct MTMetadata *m;
    struct TagItem    *ti;
    BOOL               ownsData;
    STRPTR             strVal;
    ULONG              longVal;
    APTR               data;
    ULONG              len;

    (void)mtl;
    m = (struct MTMetadata *)AllocVec(sizeof(struct MTMetadata), MEMF_PUBLIC | MEMF_CLEAR);
    if (m == NULL) {
        return NULL;
    }
    ownsData = FALSE;
    data     = NULL;
    len      = 0;
    strVal   = NULL;
    longVal  = 0;
    if (attrs != NULL) {
        ti = FindTagItem(MMA_OwnsData, attrs);
        if (ti != NULL) {
            ownsData = (BOOL)ti->ti_Data;
        }
        ti = FindTagItem(MMA_ID, attrs);
        if (ti != NULL) {
            m->mm_ID = (ULONG)ti->ti_Data;
        }
        ti = FindTagItem(MMA_Type, attrs);
        if (ti != NULL) {
            m->mm_Type = (ULONG)ti->ti_Data;
        }
        ti = FindTagItem(MMA_Flags, attrs);
        if (ti != NULL) {
            m->mm_Flags = (ULONG)ti->ti_Data;
        }
        ti = FindTagItem(MMA_GroupTag, attrs);
        if (ti != NULL) {
            m->mm_GroupTag = (LONG)ti->ti_Data;
        }
        ti = FindTagItem(MMA_NativeKey, attrs);
        if (ti != NULL) {
            STRPTR key = (STRPTR)ti->ti_Data;
            if (ownsData) {
                m->mm_NativeKey = key;
            } else {
                m->mm_NativeKey = MTStrDup(key);
                if (m->mm_NativeKey != NULL) {
                    m->mm_Flags |= MMF_OWNS_KEY;
                }
            }
        }
        ti = FindTagItem(MMA_MIME, attrs);
        if (ti != NULL) {
            STRPTR mime = (STRPTR)ti->ti_Data;
            if (ownsData) {
                m->mm_MIME = mime;
            } else {
                m->mm_MIME = MTStrDup(mime);
                if (m->mm_MIME != NULL) {
                    m->mm_Flags |= MMF_OWNS_MIME;
                }
            }
        }
        ti = FindTagItem(MMA_StringVal, attrs);
        if (ti != NULL) {
            strVal = (STRPTR)ti->ti_Data;
            if (m->mm_Type == MMVT_UNKNOWN) {
                m->mm_Type = MMVT_STRING;
            }
        }
        ti = FindTagItem(MMA_LongVal, attrs);
        if (ti != NULL) {
            longVal = (ULONG)ti->ti_Data;
            if (m->mm_Type == MMVT_UNKNOWN) {
                m->mm_Type = MMVT_LONG;
            }
        }
        ti = FindTagItem(MMA_DateVal, attrs);
        if (ti != NULL) {
            longVal = (ULONG)ti->ti_Data;
            if (m->mm_Type == MMVT_UNKNOWN) {
                m->mm_Type = MMVT_DATE;
            }
        }
        ti = FindTagItem(MMA_Length, attrs);
        if (ti != NULL) {
            len = (ULONG)ti->ti_Data;
        }
        ti = FindTagItem(MMA_Data, attrs);
        if (ti != NULL) {
            data = (APTR)ti->ti_Data;
        }
    }
    if (strVal != NULL) {
        if (ownsData) {
            m->mm_Data   = strVal;
            m->mm_Length = MT_StrLen(strVal) + 1;
        } else {
            m->mm_Data = MTStrDup(strVal);
            if (m->mm_Data != NULL) {
                m->mm_Length  = MT_StrLen(strVal) + 1;
                m->mm_Flags  |= MMF_OWNS_DATA;
            }
        }
    } else if (data != NULL && len != 0) {
        if (ownsData) {
            m->mm_Data   = data;
            m->mm_Length = len;
        } else {
            m->mm_Data = MTBlobDup(data, len);
            if (m->mm_Data != NULL) {
                m->mm_Length  = len;
                m->mm_Flags  |= MMF_OWNS_DATA;
            }
        }
    } else if (m->mm_Type == MMVT_LONG || m->mm_Type == MMVT_SLONG ||
               m->mm_Type == MMVT_DATE || m->mm_Type == MMVT_FLAGS ||
               m->mm_Type == MMVT_FIXED) {
        ULONG *val = (ULONG *)AllocVec(sizeof(ULONG), MEMF_PUBLIC);
        if (val != NULL) {
            *val = longVal;
            m->mm_Data    = val;
            m->mm_Length  = sizeof(ULONG);
            m->mm_Flags  |= MMF_OWNS_DATA;
        }
    }
    return m;
}

void
MTDisposeMetadata(struct MediaTypesLib *mtl, struct MTMetadata *m)
{
    struct MTMetadata *child;
    struct MinNode    *n;
    struct MinNode    *next;

    (void)mtl;
    if (m == NULL) {
        return;
    }
    if (m->mm_Type == MMVT_LIST && m->mm_Data != NULL) {
        struct MinList *l = (struct MinList *)m->mm_Data;
        for (n = l->mlh_Head; n->mln_Succ != NULL; n = next) {
            next  = n->mln_Succ;
            child = (struct MTMetadata *)n;
            MTDisposeMetadata(mtl, child);
        }
    }
    if ((m->mm_Flags & MMF_OWNS_DATA) && m->mm_Data != NULL) {
        FreeVec(m->mm_Data);
    }
    if ((m->mm_Flags & MMF_OWNS_KEY) && m->mm_NativeKey != NULL) {
        FreeVec(m->mm_NativeKey);
    }
    if ((m->mm_Flags & MMF_OWNS_MIME) && m->mm_MIME != NULL) {
        FreeVec(m->mm_MIME);
    }
    FreeVec(m);
}

/*****************************************************************************/
/* List helpers                                                               */
/*****************************************************************************/

struct MTMetadataList
{
    struct MinList     mml_List;
    ULONG              mml_Count;
    ULONG              mml_Flags;
    Object            *mml_Object;       /* owning object, if any            */
};

#define MMLF_DIRTY   (1L<<0)

static struct MTMetadataList *MTMetadataListCreate(void)
{
    struct MTMetadataList *l;

    l = (struct MTMetadataList *)AllocVec(sizeof(struct MTMetadataList),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (l != NULL) {
        NewList((struct List *)&l->mml_List);
    }
    return l;
}

void
MTAttachedMetadataDispose(struct MediaTypesLib *mtl, APTR list)
{
    struct MTMetadataList *l = (struct MTMetadataList *)list;
    struct MinNode    *n;
    struct MinNode    *next;
    struct MTMetadata *m;

    if (l == NULL) {
        return;
    }
    for (n = l->mml_List.mlh_Head; n->mln_Succ != NULL; n = next) {
        next = n->mln_Succ;
        m    = (struct MTMetadata *)n;
        MTDisposeMetadata(mtl, m);
    }
    FreeVec(l);
}

#define MTMetadataListFree(mtl, l) MTAttachedMetadataDispose((mtl), (l))

static void MTMetadataListAppend(struct MTMetadataList *l, struct MTMetadata *m)
{
    if (l == NULL || m == NULL) {
        return;
    }
    AddTail((struct List *)&l->mml_List, (struct Node *)&m->mm_Node);
    l->mml_Count++;
    l->mml_Flags |= MMLF_DIRTY;
}

static struct MTMetadata *MTMetadataListFind(struct MTMetadataList *l, ULONG id)
{
    struct MinNode    *n;
    struct MTMetadata *m;

    if (l == NULL || id == 0) {
        return NULL;
    }
    for (n = l->mml_List.mlh_Head; n->mln_Succ != NULL; n = n->mln_Succ) {
        m = (struct MTMetadata *)n;
        if (m->mm_ID == id) {
            return m;
        }
    }
    return NULL;
}

static struct MTMetadata *MTMetadataListFindNative(struct MTMetadataList *l,
    STRPTR key)
{
    struct MinNode    *n;
    struct MTMetadata *m;

    if (l == NULL || key == NULL) {
        return NULL;
    }
    for (n = l->mml_List.mlh_Head; n->mln_Succ != NULL; n = n->mln_Succ) {
        m = (struct MTMetadata *)n;
        if (m->mm_NativeKey != NULL && MT_StrCmp(m->mm_NativeKey, key) == 0) {
            return m;
        }
    }
    return NULL;
}

/*****************************************************************************/
/* Object-side state                                                          */
/*                                                                            */
/* The library tags an internal metadata list onto the object via             */
/* MTA_MetadataList. Subclasses that do not maintain their own list inherit  */
/* this storage from the root class. The hook below is invoked on every      */
/* DisposeMTObject so the list gets freed automatically.                     */
/*****************************************************************************/

static struct MTMetadataList *MTGetOrCreateList(struct MediaTypesLib *mtl, Object *o)
{
    struct MTMetadataList *l;

    l = NULL;
    if (o == NULL) {
        return NULL;
    }
    GetAttr(MTA_MetadataList, o, (ULONG *)&l);
    if (l == NULL) {
        l = MTMetadataListCreate();
        if (l != NULL) {
            struct TagItem set[3];
            l->mml_Object = o;
            set[0].ti_Tag  = MTA_MetadataList;
            set[0].ti_Data = (ULONG)l;
            set[1].ti_Tag  = TAG_END;
            SetAttrsA(o, set);
        }
    }
    (void)mtl;
    return l;
}

void
MTMetadataDetach(struct MediaTypesLib *mtl, Object *o)
{
    struct MTMetadataList *l;

    if (o == NULL) {
        return;
    }
    l = NULL;
    GetAttr(MTA_MetadataList, o, (ULONG *)&l);
    if (l != NULL) {
        MTAttachedMetadataDispose(mtl, l);
    }
}

/*****************************************************************************/
/* Classic-attribute fallback                                                */
/*                                                                            */
/* For the five string slots IFF chunks carried as part of every datatypes   */
/* object we synthesise a transient MTMetadata entry rather than copying the */
/* whole string into our list. The entry has MMF_OWNS_DATA cleared so the    */
/* caller knows it points at object-owned storage.                           */
/*****************************************************************************/

static struct MTMetadata *MTSynthesiseFromClassicAttr(Object *o, ULONG id)
{
    ULONG attr;
    STRPTR value;
    struct MTMetadata *m;

    attr = MTMDAttrForID(id);
    if (attr == 0) {
        return NULL;
    }
    value = NULL;
    GetAttr(attr, o, (ULONG *)&value);
    if (value == NULL || value[0] == '\0') {
        return NULL;
    }
    m = (struct MTMetadata *)AllocVec(sizeof(struct MTMetadata),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (m == NULL) {
        return NULL;
    }
    m->mm_ID     = id;
    m->mm_Type   = MMVT_STRING;
    m->mm_Length = MT_StrLen(value) + 1;
    m->mm_Data   = value;
    m->mm_Flags  = MMF_READONLY;
    return m;
}

/*****************************************************************************/
/* Method dispatch                                                            */
/*                                                                            */
/* Get / Set / List / Extract / Raw / Write all start by asking the BOOPSI    */
/* object: a native subclass overrides the appropriate MTM_*METADATA method  */
/* and returns either a result or 0 to indicate "not handled". Where the     */
/* object declines, the helpers below substitute a default behaviour built   */
/* on the classic attribute set and the internal MTMetadataList.             */
/*****************************************************************************/

static ULONG MTAskObject(Object *o, Msg msg)
{
    if (o == NULL || msg == NULL) {
        return 0;
    }
    return DoMethodA(o, msg);
}

struct MTMetadata *
MTGetMetadataInternal(struct MediaTypesLib *mtl, Object *o, ULONG id,
    struct TagItem *attrs)
{
    struct mtGetMetadata msg;
    struct MTMetadata   *m;
    struct MTMetadataList *l;

    (void)attrs;
    if (mtl == NULL || o == NULL || id == 0) {
        return NULL;
    }
    msg.MethodID    = MTM_GETMETADATA;
    msg.mgmd_ID     = id;
    msg.mgmd_Result = NULL;
    if (MTAskObject(o, (Msg)&msg) != 0 && msg.mgmd_Result != NULL) {
        return msg.mgmd_Result;
    }
    l = NULL;
    GetAttr(MTA_MetadataList, o, (ULONG *)&l);
    m = MTMetadataListFind(l, id);
    if (m != NULL) {
        return m;
    }
    return MTSynthesiseFromClassicAttr(o, id);
}

LONG
MTSetMetadataInternal(struct MediaTypesLib *mtl, Object *o, struct MTMetadata *entry)
{
    struct mtSetMetadata   msg;
    struct MTMetadataList *l;
    struct MTMetadata     *existing;
    struct MTMetadata     *copy;
    struct TagItem         tags[8];
    LONG                   t;

    if (mtl == NULL || o == NULL || entry == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    msg.MethodID  = MTM_SETMETADATA;
    msg.msmd_Entry = entry;
    if (MTAskObject(o, (Msg)&msg) != 0) {
        return MTERROR_OK;
    }
    /* Subclass declined - cache the value in the internal list. */
    l = MTGetOrCreateList(mtl, o);
    if (l == NULL) {
        return MTERROR_NO_MEMORY;
    }
    /*
     * Extracted codec records (MMF_EXTRACTED) always append so every
     * embedded tag survives (PNG may emit several tEXt with the same
     * keyword).  Manual Set without that flag still replaces by native
     * key, or by ID when no key is present.
     */
    existing = NULL;
    if ((entry->mm_Flags & MMF_EXTRACTED) == 0) {
        if (entry->mm_NativeKey != NULL && entry->mm_NativeKey[0] != '\0') {
            existing = MTMetadataListFindNative(l, entry->mm_NativeKey);
        } else {
            existing = MTMetadataListFind(l, entry->mm_ID);
        }
    }
    if (existing != NULL) {
        Remove((struct Node *)&existing->mm_Node);
        l->mml_Count--;
        MTDisposeMetadata(mtl, existing);
    }
    t = 0;
    tags[t].ti_Tag  = MMA_ID;
    tags[t++].ti_Data = entry->mm_ID;
    tags[t].ti_Tag  = MMA_Type;
    tags[t++].ti_Data = entry->mm_Type;
    if (entry->mm_NativeKey != NULL) {
        tags[t].ti_Tag  = MMA_NativeKey;
        tags[t++].ti_Data = (ULONG)entry->mm_NativeKey;
    }
    if (entry->mm_MIME != NULL) {
        tags[t].ti_Tag  = MMA_MIME;
        tags[t++].ti_Data = (ULONG)entry->mm_MIME;
    }
    tags[t].ti_Tag  = MMA_Length;
    tags[t++].ti_Data = entry->mm_Length;
    tags[t].ti_Tag  = MMA_Data;
    tags[t++].ti_Data = (ULONG)entry->mm_Data;
    tags[t].ti_Tag  = TAG_END;
    copy = MTAllocMetadata(mtl, tags);
    if (copy == NULL) {
        return MTERROR_NO_MEMORY;
    }
    MTMetadataListAppend(l, copy);
    {
        struct TagItem dirty[2];
        dirty[0].ti_Tag  = MTA_MetadataDirty;
        dirty[0].ti_Data = TRUE;
        dirty[1].ti_Tag  = TAG_END;
        SetAttrsA(o, dirty);
    }
    return MTERROR_OK;
}

/* Build a snapshot list combining classic attributes, the internal cache,
 * and any subclass-supplied entries (acquired via MTM_LISTMETADATA). The
 * returned list and its entries must be freed with FreeMTMetadataList.
 */
struct List *
MTListMetadataInternal(struct MediaTypesLib *mtl, Object *o, ULONG flags)
{
    struct List           *out;
    struct mtListMetadata  msg;
    struct MTMetadataList *internal;
    struct MinNode        *n;
    LONG                   i;

    if (mtl == NULL || o == NULL) {
        return NULL;
    }
    out = (struct List *)AllocVec(sizeof(struct List), MEMF_PUBLIC | MEMF_CLEAR);
    if (out == NULL) {
        return NULL;
    }
    NewList(out);

    /* Ask the subclass for its native list first, so its values win. */
    msg.MethodID  = MTM_LISTMETADATA;
    msg.mlmd_List = out;
    msg.mlmd_Flags = flags;
    DoMethodA(o, (Msg)&msg);

    /* Classic per-object string attributes (don't duplicate if already
     * present from the subclass's list). */
    for (i = 0; MTMDClassicAliases[i].mda_ID != 0; i++) {
        struct MTMetadata *m;
        struct Node       *walk;
        BOOL               seen;

        seen = FALSE;
        for (walk = out->lh_Head; walk->ln_Succ != NULL; walk = walk->ln_Succ) {
            if (((struct MTMetadata *)walk)->mm_ID == MTMDClassicAliases[i].mda_ID) {
                seen = TRUE;
                break;
            }
        }
        if (seen) {
            continue;
        }
        m = MTSynthesiseFromClassicAttr(o, MTMDClassicAliases[i].mda_ID);
        if (m != NULL) {
            AddTail(out, (struct Node *)&m->mm_Node);
        }
    }

    /* Internal cache layered on top (caller-supplied overrides). */
    internal = NULL;
    GetAttr(MTA_MetadataList, o, (ULONG *)&internal);
    if (internal != NULL) {
        for (n = internal->mml_List.mlh_Head; n->mln_Succ != NULL; n = n->mln_Succ) {
            struct MTMetadata *src = (struct MTMetadata *)n;
            struct MTMetadata *dup;
            struct TagItem     tags[8];
            LONG               t;
            t = 0;
            tags[t].ti_Tag    = MMA_ID;
            tags[t++].ti_Data = src->mm_ID;
            tags[t].ti_Tag    = MMA_Type;
            tags[t++].ti_Data = src->mm_Type;
            tags[t].ti_Tag    = MMA_Length;
            tags[t++].ti_Data = src->mm_Length;
            tags[t].ti_Tag    = MMA_Data;
            tags[t++].ti_Data = (ULONG)src->mm_Data;
            if (src->mm_NativeKey != NULL) {
                tags[t].ti_Tag    = MMA_NativeKey;
                tags[t++].ti_Data = (ULONG)src->mm_NativeKey;
            }
            if (src->mm_MIME != NULL) {
                tags[t].ti_Tag    = MMA_MIME;
                tags[t++].ti_Data = (ULONG)src->mm_MIME;
            }
            tags[t].ti_Tag    = TAG_END;
            dup = MTAllocMetadata(mtl, tags);
            if (dup != NULL) {
                AddTail(out, (struct Node *)&dup->mm_Node);
            }
        }
    }
    return out;
}

void
MTFreeMetadataList(struct MediaTypesLib *mtl, struct List *list)
{
    struct Node *n;
    struct Node *next;

    if (list == NULL) {
        return;
    }
    for (n = list->lh_Head; n->ln_Succ != NULL; n = next) {
        next = n->ln_Succ;
        MTDisposeMetadata(mtl, (struct MTMetadata *)n);
    }
    FreeVec(list);
}

/*****************************************************************************/
/* Iteration                                                                  */
/*                                                                            */
/* NextMTMetadata is a stateful walk over a transient snapshot.               */
/*****************************************************************************/

struct MTMetadataIterState
{
    struct List       *mis_List;
    struct MinNode    *mis_Pos;
};

struct MTMetadata *
MTNextMetadata(struct MediaTypesLib *mtl, Object *o,
    struct MTMetadataIterator *iter)
{
    struct MTMetadataIterState *st;
    struct MTMetadata          *m;
    struct MinNode             *n;

    if (mtl == NULL || o == NULL || iter == NULL) {
        return NULL;
    }
    if (iter->mmi_State == NULL) {
        st = (struct MTMetadataIterState *)AllocVec(
            sizeof(struct MTMetadataIterState), MEMF_PUBLIC | MEMF_CLEAR);
        if (st == NULL) {
            return NULL;
        }
        st->mis_List = MTListMetadataInternal(mtl, o, iter->mmi_Flags);
        if (st->mis_List == NULL) {
            FreeVec(st);
            return NULL;
        }
        st->mis_Pos = (struct MinNode *)st->mis_List->lh_Head;
        iter->mmi_State = st;
    }
    st = (struct MTMetadataIterState *)iter->mmi_State;
    while (st->mis_Pos != NULL && st->mis_Pos->mln_Succ != NULL) {
        m = (struct MTMetadata *)st->mis_Pos;
        n = st->mis_Pos->mln_Succ;
        st->mis_Pos = n;
        if (iter->mmi_FilterID != 0 && m->mm_ID != iter->mmi_FilterID) {
            continue;
        }
        if ((iter->mmi_Flags & MMIF_INCLUDE_RAW) == 0 && m->mm_ID == 0) {
            continue;
        }
        return m;
    }
    /* Exhausted - tear down. */
    MTFreeMetadataList(mtl, st->mis_List);
    FreeVec(st);
    iter->mmi_State = NULL;
    return NULL;
}

void
MTEndMetadataIteration(struct MediaTypesLib *mtl, struct MTMetadataIterator *iter)
{
    struct MTMetadataIterState *st;

    if (iter == NULL || iter->mmi_State == NULL) {
        return;
    }
    st = (struct MTMetadataIterState *)iter->mmi_State;
    if (st->mis_List != NULL) {
        MTFreeMetadataList(mtl, st->mis_List);
    }
    FreeVec(st);
    iter->mmi_State = NULL;
}

/*****************************************************************************/
/* Raw native-key access                                                      */
/*****************************************************************************/

struct MTMetadata *
MTGetRawMetadataInternal(struct MediaTypesLib *mtl, Object *o, STRPTR key)
{
    struct mtGetRawMetadata msg;
    struct MTMetadataList  *l;

    if (mtl == NULL || o == NULL || key == NULL) {
        return NULL;
    }
    msg.MethodID    = MTM_GETRAWMETADATA;
    msg.mgrm_Key    = key;
    msg.mgrm_Result = NULL;
    if (MTAskObject(o, (Msg)&msg) != 0 && msg.mgrm_Result != NULL) {
        return msg.mgrm_Result;
    }
    l = NULL;
    GetAttr(MTA_MetadataList, o, (ULONG *)&l);
    return MTMetadataListFindNative(l, key);
}

LONG
MTSetRawMetadataInternal(struct MediaTypesLib *mtl, Object *o, STRPTR key,
    struct MTMetadata *entry)
{
    struct mtSetRawMetadata msg;

    if (mtl == NULL || o == NULL || key == NULL || entry == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    msg.MethodID    = MTM_SETRAWMETADATA;
    msg.msrm_Key    = key;
    msg.msrm_Entry  = entry;
    if (MTAskObject(o, (Msg)&msg) != 0) {
        return MTERROR_OK;
    }
    if (entry->mm_NativeKey == NULL) {
        entry->mm_NativeKey = MTStrDup(key);
        if (entry->mm_NativeKey != NULL) {
            entry->mm_Flags |= MMF_OWNS_KEY;
        }
    }
    return MTSetMetadataInternal(mtl, o, entry);
}

/*****************************************************************************/
/* Cover-art                                                                  */
/*****************************************************************************/

struct MTMetadata *
MTGetCoverArtInternal(struct MediaTypesLib *mtl, Object *o, ULONG index)
{
    struct mtGetCoverArt msg;

    if (mtl == NULL || o == NULL) {
        return NULL;
    }
    msg.MethodID    = MTM_GETCOVERART;
    msg.mgca_Index  = index;
    msg.mgca_Result = NULL;
    if (MTAskObject(o, (Msg)&msg) != 0 && msg.mgca_Result != NULL) {
        return msg.mgca_Result;
    }
    if (index == 0) {
        return MTGetMetadataInternal(mtl, o, MMD_CoverArt, NULL);
    }
    return NULL;
}

/*****************************************************************************/
/* Extraction                                                                  */
/*                                                                            */
/* Prefer the subclass MTM_EXTRACTMETADATA method. If it declines, run a     */
/* submitter-task decoder shortcut: mdi_Metadata if present, else mdi_Header */
/* only (no mdi_Decode / pixel writeout). RELEASEDECODER publishes queued    */
/* tags via SetMTMetadata. Rewind the source so a later decode can still     */
/* run on the same object.                                                   */
/*****************************************************************************/

static VOID
mt_source_rewind(struct MTSource *src)
{
    if (src == NULL) {
        return;
    }
    ObtainSemaphore(&src->mts_Lock);
    if (src->mts_Flags & MTSF_MEMORY) {
        src->mts_MemPos = 0;
        src->mts_Consumed = 0;
        src->mts_Flags &= ~MTSF_EOF;
    } else if (src->mts_Flags & MTSF_FILE) {
        if (src->mts_File != NULL) {
            Seek(src->mts_File, 0, OFFSET_BEGINNING);
        }
        src->mts_CurOff = 0;
        src->mts_Avail = 0;
        src->mts_Consumed = 0;
        src->mts_Flags &= ~MTSF_EOF;
    }
    ReleaseSemaphore(&src->mts_Lock);
}

/*
 * Header/metadata-only decoder pass. Returns MTERROR_* ; NOT_AVAILABLE if
 * the object has no decoder/source.
 */
static LONG
mt_extract_via_decoder(struct MediaTypesLib *mtl, Object *o, ULONG flags)
{
    struct MTObjectData *mod;
    struct MTDecoderIface *iface;
    struct mtObtainDecoder obt;
    struct mtReleaseDecoder rel;
    struct MTImage *img;
    struct MTSource *src;
    LONG rc;
    LONG had_image;

    if (mtl == NULL || o == NULL || mtl->mtl_MTClass == NULL) {
        return MTERROR_PARAM_INVALID;
    }

    mod = INST_DATA(mtl->mtl_MTClass, o);
    src = mod->mto_Source;
    if (src == NULL) {
        return MTERROR_NOT_AVAILABLE;
    }

    /* Header fallback needs an MTImage; mdi_Metadata may not. */
    had_image = (mod->mto_Image != NULL);
    img = MTObtainImageA(mtl, o, NULL);
    if (img == NULL) {
        return MTERROR_NO_MEMORY;
    }

    iface = NULL;
    obt.MethodID = MTM_OBTAINDECODER;
    obt.mtod_AttrList = NULL;
    obt.mtod_Storage = &iface;
    DoMethodA(o, (Msg)&obt);
    if (iface == NULL) {
        if (had_image) {
            MTReleaseImage(mtl, img);
        }
        return MTERROR_NOT_AVAILABLE;
    }

    iface->mdi_Source = src;
    iface->mdi_Image = img;
    iface->mdi_Object = (APTR)o;

    rc = MTERROR_NOT_AVAILABLE;
    if (iface->mdi_Metadata != NULL) {
        rc = iface->mdi_Metadata(iface->mdi_Session, flags);
    } else if (iface->mdi_Header != NULL) {
        rc = iface->mdi_Header(iface->mdi_Session);
    }

    /*
     * Match the job release order: Close (worker-safe cleanup) then
     * RELEASEDECODER on this task so SetMTMetadata can run.
     */
    if (iface->mdi_Close != NULL) {
        iface->mdi_Close(iface->mdi_Session);
        iface->mdi_Close = NULL;
    }
    rel.MethodID = MTM_RELEASEDECODER;
    rel.mtrd_Iface = iface;
    DoMethodA(o, (Msg)&rel);

    if (had_image) {
        MTReleaseImage(mtl, img);
    }

    mt_source_rewind(src);
    return rc;
}

LONG
MTExtractMetadataInternal(struct MediaTypesLib *mtl, Object *o, ULONG flags,
    APTR signalTask, UBYTE signalBit)
{
    struct mtExtractMetadata msg;
    LONG                     handled;
    LONG                     rc;
    struct TagItem           ready[2];

    if (mtl == NULL || o == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    msg.MethodID       = MTM_EXTRACTMETADATA;
    msg.memd_Flags     = flags;
    msg.memd_SignalTask = signalTask;
    msg.memd_SignalBit = signalBit;
    handled = (LONG)MTAskObject(o, (Msg)&msg);
    if (handled != 0) {
        return MTERROR_OK;
    }

    /* Default: embedded scan without a full pixel decode. */
    rc = mt_extract_via_decoder(mtl, o, flags);
    if (rc == MTERROR_NOT_AVAILABLE) {
        /* Classic attrs / empty list still count as ready. */
        rc = MTERROR_OK;
    }

    ready[0].ti_Tag  = MTA_MetadataReady;
    ready[0].ti_Data = TRUE;
    ready[1].ti_Tag  = TAG_END;
    SetAttrsA(o, ready);
    if (signalTask != NULL && signalBit < 32) {
        Signal((struct Task *)signalTask, 1L << signalBit);
    }
    return rc;
}

/*****************************************************************************/
/* IFF MMTD sidecar persistence                                              */
/*                                                                            */
/* Layout (big-endian, IFF FORM):                                            */
/*    FORM MMTD                                                              */
/*      MENT                                                                 */
/*         ULONG id                                                          */
/*         ULONG type                                                        */
/*         ULONG flags                                                       */
/*         ULONG length                                                      */
/*         data[length]                                                      */
/*         (optional) MNAT chunk for native_key followed by MIME string     */
/*    FORM may contain many MENTs in original order.                         */
/*****************************************************************************/

static LONG MTWriteString(struct IFFHandle *iff, ULONG id, STRPTR s)
{
    LONG err;
    LONG len;

    if (s == NULL) {
        return 0;
    }
    len = MT_StrLen(s) + 1;
    err = PushChunk(iff, 0, id, IFFSIZE_UNKNOWN);
    if (err != 0) {
        return err;
    }
    if (WriteChunkBytes(iff, s, len) != len) {
        PopChunk(iff);
        return IFFERR_WRITE;
    }
    return PopChunk(iff);
}

LONG
MTWriteMetadataSidecar(struct MediaTypesLib *mtl, Object *o, STRPTR path)
{
    BPTR              file;
    struct IFFHandle *iff;
    struct List      *list;
    struct Node      *n;
    LONG              err;
    LONG              rc;

    if (mtl == NULL || o == NULL || path == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    iff = AllocIFF();
    if (iff == NULL) {
        return MTERROR_NO_MEMORY;
    }
    file = Open(path, MODE_NEWFILE);
    if (file == 0) {
        FreeIFF(iff);
        return MTERROR_BAD_HANDLE;
    }
    iff->iff_Stream = (ULONG)file;
    InitIFFasDOS(iff);
    err = OpenIFF(iff, IFFF_WRITE);
    if (err != 0) {
        Close(file);
        FreeIFF(iff);
        return MTERROR_DESCRIPTOR;
    }
    rc = MTERROR_OK;
    err = PushChunk(iff, ID_MMTD, ID_FORM, IFFSIZE_UNKNOWN);
    if (err != 0) {
        rc = MTERROR_DESCRIPTOR;
        goto done;
    }
    list = MTListMetadataInternal(mtl, o, MMIF_INCLUDE_RAW);
    if (list != NULL) {
        for (n = list->lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
            struct MTMetadata *m = (struct MTMetadata *)n;
            ULONG header[4];
            err = PushChunk(iff, 0, ID_MENT, IFFSIZE_UNKNOWN);
            if (err != 0) {
                rc = MTERROR_DESCRIPTOR;
                break;
            }
            header[0] = m->mm_ID;
            header[1] = m->mm_Type;
            header[2] = m->mm_Flags & ~(MMF_OWNS_DATA | MMF_OWNS_KEY | MMF_OWNS_MIME);
            header[3] = m->mm_Length;
            WriteChunkBytes(iff, header, sizeof(header));
            if (m->mm_Data != NULL && m->mm_Length != 0) {
                WriteChunkBytes(iff, m->mm_Data, m->mm_Length);
            }
            PopChunk(iff);
            MTWriteString(iff, ID_MNAT, m->mm_NativeKey);
            MTWriteString(iff, ID_MIME, m->mm_MIME);
        }
        MTFreeMetadataList(mtl, list);
    }
    PopChunk(iff);
done:
    CloseIFF(iff);
    Close(file);
    FreeIFF(iff);
    {
        struct TagItem clean[2];
        clean[0].ti_Tag  = MTA_MetadataDirty;
        clean[0].ti_Data = FALSE;
        clean[1].ti_Tag  = TAG_END;
        SetAttrsA(o, clean);
    }
    return rc;
}

LONG
MTReadMetadataSidecar(struct MediaTypesLib *mtl, Object *o, STRPTR path)
{
    BPTR                file;
    struct IFFHandle   *iff;
    struct ContextNode *cn;
    LONG                err;
    LONG                rc;
    struct MTMetadataList *list;
    struct MTMetadata  *current;

    if (mtl == NULL || o == NULL || path == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    iff = AllocIFF();
    if (iff == NULL) {
        return MTERROR_NO_MEMORY;
    }
    file = Open(path, MODE_OLDFILE);
    if (file == 0) {
        FreeIFF(iff);
        return MTERROR_BAD_HANDLE;
    }
    iff->iff_Stream = (ULONG)file;
    InitIFFasDOS(iff);
    err = OpenIFF(iff, IFFF_READ);
    if (err != 0) {
        Close(file);
        FreeIFF(iff);
        return MTERROR_DESCRIPTOR;
    }
    PropChunk(iff, ID_MMTD, ID_MENT);
    PropChunk(iff, ID_MMTD, ID_MNAT);
    PropChunk(iff, ID_MMTD, ID_MIME);
    StopOnExit(iff, ID_MMTD, ID_FORM);
    rc = MTERROR_OK;
    list = MTGetOrCreateList(mtl, o);
    if (list == NULL) {
        rc = MTERROR_NO_MEMORY;
        goto done;
    }
    current = NULL;
    for (;;) {
        err = ParseIFF(iff, IFFPARSE_SCAN);
        if (err == IFFERR_EOC) {
            continue;
        }
        if (err != 0) {
            break;
        }
        cn = CurrentChunk(iff);
        if (cn == NULL) {
            continue;
        }
        if (cn->cn_ID == ID_MENT && cn->cn_Size >= 16) {
            ULONG hdr[4];
            APTR  body;
            if (ReadChunkBytes(iff, hdr, sizeof(hdr)) != sizeof(hdr)) {
                continue;
            }
            body = NULL;
            if (hdr[3] != 0) {
                body = AllocVec(hdr[3], MEMF_PUBLIC);
                if (body != NULL) {
                    if ((ULONG)ReadChunkBytes(iff, body, hdr[3]) != hdr[3]) {
                        FreeVec(body);
                        body = NULL;
                    }
                }
            }
            {
                struct TagItem tags[8];
                LONG t = 0;
                tags[t].ti_Tag    = MMA_ID;
                tags[t++].ti_Data = hdr[0];
                tags[t].ti_Tag    = MMA_Type;
                tags[t++].ti_Data = hdr[1];
                tags[t].ti_Tag    = MMA_Flags;
                tags[t++].ti_Data = hdr[2] | MMF_FROM_SIDECAR;
                tags[t].ti_Tag    = MMA_Length;
                tags[t++].ti_Data = hdr[3];
                tags[t].ti_Tag    = MMA_Data;
                tags[t++].ti_Data = (ULONG)body;
                tags[t].ti_Tag    = MMA_OwnsData;
                tags[t++].ti_Data = TRUE;
                tags[t].ti_Tag    = TAG_END;
                current = MTAllocMetadata(mtl, tags);
            }
            if (current != NULL) {
                if ((current->mm_Flags & MMF_OWNS_DATA) == 0) {
                    current->mm_Flags |= MMF_OWNS_DATA;
                }
                MTMetadataListAppend(list, current);
            } else if (body != NULL) {
                FreeVec(body);
            }
        } else if (cn->cn_ID == ID_MNAT && current != NULL && cn->cn_Size > 0) {
            STRPTR key = (STRPTR)AllocVec(cn->cn_Size + 1, MEMF_PUBLIC | MEMF_CLEAR);
            if (key != NULL) {
                if (ReadChunkBytes(iff, key, cn->cn_Size) == (LONG)cn->cn_Size) {
                    current->mm_NativeKey = key;
                    current->mm_Flags    |= MMF_OWNS_KEY;
                } else {
                    FreeVec(key);
                }
            }
        } else if (cn->cn_ID == ID_MIME && current != NULL && cn->cn_Size > 0) {
            STRPTR mime = (STRPTR)AllocVec(cn->cn_Size + 1, MEMF_PUBLIC | MEMF_CLEAR);
            if (mime != NULL) {
                if (ReadChunkBytes(iff, mime, cn->cn_Size) == (LONG)cn->cn_Size) {
                    current->mm_MIME   = mime;
                    current->mm_Flags |= MMF_OWNS_MIME;
                } else {
                    FreeVec(mime);
                }
            }
        }
    }
done:
    CloseIFF(iff);
    Close(file);
    FreeIFF(iff);
    return rc;
}

/*****************************************************************************/
/* Write (in-place or sidecar)                                                */
/*****************************************************************************/

LONG
MTWriteMetadataInternal(struct MediaTypesLib *mtl, Object *o, ULONG mode,
    STRPTR sidecar)
{
    struct mtWriteMetadata msg;
    LONG                   inplace;
    UBYTE                  path[256];

    if (mtl == NULL || o == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    inplace = 0;
    if (mode == MTMWM_INPLACE || mode == MTMWM_AUTO) {
        msg.MethodID    = MTM_WRITEMETADATA;
        msg.mwmd_Mode    = MTMWM_INPLACE;
        msg.mwmd_Sidecar = NULL;
        inplace = (LONG)MTAskObject(o, (Msg)&msg);
        if (inplace != 0 && mode != MTMWM_AUTO) {
            return MTERROR_OK;
        }
        if (inplace != 0 && mode == MTMWM_AUTO) {
            return MTERROR_OK;
        }
        if (mode == MTMWM_INPLACE) {
            return MTERROR_UNSUPPORTED;
        }
    }
    if (sidecar != NULL) {
        Strncpy(path, sidecar, sizeof(path) - 1);
        path[sizeof(path) - 1] = '\0';
    } else {
        STRPTR name = NULL;
        GetAttr(MTA_Name, o, (ULONG *)&name);
        if (name == NULL || name[0] == '\0') {
            return MTERROR_PARAM_INVALID;
        }
        Strncpy(path, name, sizeof(path) - 8);
        path[sizeof(path) - 8] = '\0';
        Strncat(path, ".meta", sizeof(path));
    }
    return MTWriteMetadataSidecar(mtl, o, path);
}

/*****************************************************************************/
/* LVO-level public functions (thin shims invoked by mt_lib.c)                */
/*                                                                            */
/* All callers reach these via the LVO trampolines in mt_lib.c; the           */
/* signatures are the public API.                                             */
/*****************************************************************************/

struct MTMetadata *
MTLVOGetMetadataA(struct MediaTypesLib *mtl, Object *o, ULONG id,
    struct TagItem *attrs)
{
    return MTGetMetadataInternal(mtl, o, id, attrs);
}

LONG
MTLVOSetMetadataA(struct MediaTypesLib *mtl, Object *o, struct MTMetadata *entry,
    struct TagItem *attrs)
{
    (void)attrs;
    return MTSetMetadataInternal(mtl, o, entry);
}

struct List *
MTLVOListMetadataA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs)
{
    ULONG           flags;
    struct TagItem *ti;

    flags = MMIF_INCLUDE_RAW;
    if (attrs != NULL) {
        ti = FindTagItem(MMA_Flags, attrs);
        if (ti != NULL) {
            flags = (ULONG)ti->ti_Data;
        }
    }
    return MTListMetadataInternal(mtl, o, flags);
}

struct MTMetadata *
MTLVOGetRawMetadataA(struct MediaTypesLib *mtl, Object *o, STRPTR key,
    struct TagItem *attrs)
{
    (void)attrs;
    return MTGetRawMetadataInternal(mtl, o, key);
}

LONG
MTLVOSetRawMetadataA(struct MediaTypesLib *mtl, Object *o, STRPTR key,
    struct MTMetadata *entry, struct TagItem *attrs)
{
    (void)attrs;
    return MTSetRawMetadataInternal(mtl, o, key, entry);
}

LONG
MTLVOExtractMetadata(struct MediaTypesLib *mtl, Object *o, ULONG flags,
    APTR signalTask, ULONG signalBit)
{
    return MTExtractMetadataInternal(mtl, o, flags, signalTask, (UBYTE)signalBit);
}

LONG
MTLVOWriteMetadata(struct MediaTypesLib *mtl, Object *o, ULONG mode,
    STRPTR sidecar)
{
    return MTWriteMetadataInternal(mtl, o, mode, sidecar);
}

LONG
MTLVOReadMetadataSidecar(struct MediaTypesLib *mtl, Object *o, STRPTR path)
{
    return MTReadMetadataSidecar(mtl, o, path);
}

struct MTMetadata *
MTLVOGetCoverArtA(struct MediaTypesLib *mtl, Object *o, ULONG index,
    struct TagItem *attrs)
{
    (void)attrs;
    return MTGetCoverArtInternal(mtl, o, index);
}
