/*
 * mt_conversion.c - format catalogue and conversion-path discovery.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/lists.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <mediatypes/mt_amiga.h>
#include <proto/intuition.h>
#include <proto/alib.h>
#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/capabilityclass.h>
#include <libraries/conversionclass.h>
#include <mediatypes/mt_internal.h>

void MTFreeFormatList(struct List *list);
void MTFreeConversionPath(struct MTConversionPath *path);

static STRPTR
MTConvCopyString(STRPTR s)
{
    ULONG len;
    STRPTR copy;

    if (s == NULL) {
        return NULL;
    }
    len = MT_StrLen(s);
    copy = (STRPTR)AllocMem(len + 1, MEMF_CLEAR);
    if (copy != NULL) {
        CopyMem(s, copy, len + 1);
    }
    return copy;
}

static ULONG
MTConvFormatFlags(struct MediaType *mt, STRPTR mime, ULONG rw)
{
    ULONG flags;
    struct Node *n;
    struct Node *fn;
    struct MTCapability *cap;
    struct MTWriteCapability *wf;

    flags = 0;
    if (mt == NULL) {
        return flags;
    }
    if (rw & MTFF_READABLE) {
        flags |= MTFF_READABLE;
        if (mt->mtn_Interfaces & MTI_SOURCE) {
            flags |= MTFF_PARTIAL;
        }
        flags |= MTFF_NATIVE_READ;
    }
    if (rw & MTFF_WRITABLE) {
        if (MediaTypeSupportsFormat(mt, MTM_WRITE, mime)) {
            flags |= MTFF_WRITABLE;
        }
        for (n = mt->mtn_CapabilityList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
            cap = (struct MTCapability *)n;
            if (cap->mc_MethodID != MTM_WRITE) {
                continue;
            }
            if (cap->mc_Flags & MTCF_LOSSY) {
                flags |= MTFF_LOSSY;
            }
            if (cap->mc_Flags & MTCF_PARTIAL) {
                flags |= MTFF_PARTIAL;
            }
            for (fn = cap->mc_WriteFormats.lh_Head; fn->ln_Succ != NULL; fn = fn->ln_Succ) {
                wf = (struct MTWriteCapability *)fn;
                if (wf->mwc_Flags & MWCF_LOSSY) {
                    flags |= MTFF_LOSSY;
                }
                if (wf->mwc_Flags & MWCF_REQUIRES_FULL_LOAD) {
                    flags |= MTFF_REQUIRES_FULL_LOAD;
                }
                if (wf->mwc_Flags & MWCF_NATIVE) {
                    if (mime == NULL || mime[0] == '\0' ||
                        (wf->mwc_MIME != NULL && wf->mwc_MIME[0] != '\0' &&
                         Stricmp(wf->mwc_MIME, mime) == 0)) {
                        flags |= MTFF_NATIVE_WRITE;
                    }
                }
            }
        }
    }
    return flags;
}

static LONG
MTConvAddFormat(struct List *out, struct MediaType *mt, STRPTR mime,
    ULONG rw, ULONG filterMask, ULONG requireMask)
{
    struct MTFormatEntry *fe;
    ULONG flags;

    flags = MTConvFormatFlags(mt, mime, rw);
    if ((flags & filterMask) != requireMask) {
        return 0;
    }
    fe = (struct MTFormatEntry *)AllocMem(sizeof(struct MTFormatEntry),
        MEMF_CLEAR);
    if (fe == NULL) {
        return 0;
    }
    fe->mfe_MIME = MTConvCopyString(mime);
    if (mt->mtn_Header != NULL) {
        fe->mfe_BaseName = MTConvCopyString(mt->mtn_Header->mth_BaseName);
        fe->mfe_Name = MTConvCopyString(mt->mtn_Header->mth_Name);
        fe->mfe_GroupID = mt->mtn_Header->mth_GroupID;
    }
    fe->mfe_Flags = flags;
    fe->mfe_MediaType = mt;
    if (fe->mfe_MIME == NULL && fe->mfe_BaseName == NULL) {
        if (fe->mfe_MIME) {
            FreeMem(fe->mfe_MIME, MT_StrLen(fe->mfe_MIME) + 1);
        }
        FreeMem(fe, sizeof(struct MTFormatEntry));
        return 0;
    }
    AddTail(out, (struct Node *)fe);
    return 1;
}

static void
MTConvCollectFormats(struct MediaTypesLib *mtl, struct List *out,
    ULONG groupID, ULONG filterMask, ULONG requireMask, STRPTR restrictMime,
    STRPTR restrictBase)
{
    struct Token *tok;
    struct List *lists[3];
    struct Node *ln;
    struct Node *mn;
    struct MimeAlias *ma;
    struct MediaType *mt;
    ULONG i;
    BOOL hasMime;

    if (mtl == NULL || out == NULL) {
        return;
    }
    tok = mtl->mtl_Token;
    if (tok == NULL) {
        return;
    }
    lists[0] = &tok->t_IFFList;
    lists[1] = &tok->t_ASCIIList;
    lists[2] = &tok->t_BinaryList;
    ObtainSemaphoreShared(&tok->t_Lock);
    for (i = 0; i < 3; i++) {
        for (ln = lists[i]->lh_Head; ln->ln_Succ != NULL; ln = ln->ln_Succ) {
            mt = (struct MediaType *)ln;
            if (mt->mtn_Header == NULL) {
                continue;
            }
            if (groupID != 0 && mt->mtn_Header->mth_GroupID != groupID) {
                continue;
            }
            if (restrictBase != NULL && mt->mtn_Header->mth_BaseName != NULL &&
                Stricmp(mt->mtn_Header->mth_BaseName, restrictBase) != 0) {
                continue;
            }
            hasMime = FALSE;
            for (mn = tok->t_MimeList.lh_Head; mn->ln_Succ != NULL; mn = mn->ln_Succ) {
                ma = (struct MimeAlias *)mn;
                if (ma->ma_MediaType != mt || ma->ma_Mime == NULL) {
                    continue;
                }
                if (restrictMime != NULL && Stricmp(ma->ma_Mime, restrictMime) != 0) {
                    continue;
                }
                hasMime = TRUE;
                if (filterMask & MTFF_READABLE) {
                    MTConvAddFormat(out, mt, ma->ma_Mime, MTFF_READABLE,
                        filterMask, requireMask);
                }
                if (filterMask & MTFF_WRITABLE) {
                    MTConvAddFormat(out, mt, ma->ma_Mime, MTFF_WRITABLE,
                        filterMask, requireMask);
                }
            }
            if (hasMime == FALSE && mt->mtn_Header->mth_BaseName != NULL &&
                restrictMime == NULL) {
                if (filterMask & MTFF_READABLE) {
                    MTConvAddFormat(out, mt, mt->mtn_Header->mth_BaseName,
                        MTFF_READABLE, filterMask, requireMask);
                }
                if (filterMask & MTFF_WRITABLE) {
                    MTConvAddFormat(out, mt, mt->mtn_Header->mth_BaseName,
                        MTFF_WRITABLE, filterMask, requireMask);
                }
            }
        }
    }
    ReleaseSemaphore(&tok->t_Lock);
}

struct List *
MTEnumerateFormatsA(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    struct List *out;
    ULONG groupID;
    ULONG filterMask;
    ULONG requireMask;
    STRPTR restrictMime;
    STRPTR restrictBase;
    struct TagItem *tag;

    if (mtl == NULL) {
        return NULL;
    }
    out = (struct List *)AllocMem(sizeof(struct List), MEMF_CLEAR);
    if (out == NULL) {
        return NULL;
    }
    NewList(out);
    groupID = 0;
    filterMask = MTFF_READABLE | MTFF_WRITABLE;
    requireMask = 0;
    restrictMime = NULL;
    restrictBase = NULL;
    if (attrs != NULL) {
        for (tag = attrs; tag->ti_Tag != TAG_DONE; tag++) {
            switch (tag->ti_Tag) {
                case MTEFA_GroupID:
                    groupID = tag->ti_Data;
                    break;
                case MTEFA_Flags:
                    filterMask = tag->ti_Data;
                    requireMask = tag->ti_Data;
                    break;
                case MTEFA_RequireFlags:
                    requireMask = tag->ti_Data;
                    break;
                case MTEFA_MIME:
                    restrictMime = (STRPTR)tag->ti_Data;
                    break;
                case MTEFA_BaseName:
                    restrictBase = (STRPTR)tag->ti_Data;
                    break;
                default:
                    break;
            }
        }
    }
    MTConvCollectFormats(mtl, out, groupID, filterMask, requireMask,
        restrictMime, restrictBase);
    return out;
}

static struct MTFormatEntry *
MTConvFindFormat(struct List *formats, STRPTR mime)
{
    struct Node *n;
    struct MTFormatEntry *fe;

    if (formats == NULL || mime == NULL) {
        return NULL;
    }
    for (n = formats->lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        fe = (struct MTFormatEntry *)n;
        if (fe->mfe_MIME != NULL && Stricmp(fe->mfe_MIME, mime) == 0 &&
            (fe->mfe_Flags & MTFF_READABLE)) {
            return fe;
        }
    }
    return NULL;
}

static struct MTFormatEntry *
MTConvFindWriteFormat(struct List *formats, STRPTR mime)
{
    struct Node *n;
    struct MTFormatEntry *fe;

    if (formats == NULL || mime == NULL) {
        return NULL;
    }
    for (n = formats->lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        fe = (struct MTFormatEntry *)n;
        if (fe->mfe_MIME != NULL && Stricmp(fe->mfe_MIME, mime) == 0 &&
            (fe->mfe_Flags & MTFF_WRITABLE)) {
            return fe;
        }
    }
    return NULL;
}

static void
MTConvFreePath(struct MTConversionPath *path)
{
    if (path == NULL) {
        return;
    }
    if (path->mcp_SourceMIME != NULL) {
        FreeMem(path->mcp_SourceMIME, MT_StrLen(path->mcp_SourceMIME) + 1);
    }
    if (path->mcp_DestMIME != NULL) {
        FreeMem(path->mcp_DestMIME, MT_StrLen(path->mcp_DestMIME) + 1);
    }
    if (path->mcp_SourceBase != NULL) {
        FreeMem(path->mcp_SourceBase, MT_StrLen(path->mcp_SourceBase) + 1);
    }
    if (path->mcp_DestBase != NULL) {
        FreeMem(path->mcp_DestBase, MT_StrLen(path->mcp_DestBase) + 1);
    }
    if (path->mcp_FilterBase != NULL) {
        FreeMem(path->mcp_FilterBase, MT_StrLen(path->mcp_FilterBase) + 1);
    }
    FreeMem(path, sizeof(struct MTConversionPath));
}

void
MTFreeConversionPath(struct MTConversionPath *path)
{
    MTConvFreePath(path);
}

static struct MTConversionPath *
MTConvBuildPath(struct MTFormatEntry *src, struct MTFormatEntry *dst,
    ULONG allowLossy)
{
    struct MTConversionPath *path;
    ULONG flags;

    if (src == NULL || dst == NULL) {
        return NULL;
    }
    if (src->mfe_GroupID != dst->mfe_GroupID) {
        return NULL;
    }
    if (src->mfe_MIME != NULL && dst->mfe_MIME != NULL &&
        Stricmp(src->mfe_MIME, dst->mfe_MIME) == 0) {
        return NULL;
    }
    flags = MTCP_BROKERED;
    if (src->mfe_MediaType == dst->mfe_MediaType) {
        flags |= MTCP_DIRECT;
    }
    if ((src->mfe_Flags & MTFF_PARTIAL) && (dst->mfe_Flags & MTFF_PARTIAL) &&
        !((src->mfe_Flags | dst->mfe_Flags) & MTFF_REQUIRES_FULL_LOAD)) {
        flags |= MTCP_STREAMING;
    } else {
        flags |= MTCP_REQUIRES_FULL_LOAD;
    }
    if ((src->mfe_Flags & MTFF_LOSSY) || (dst->mfe_Flags & MTFF_LOSSY)) {
        if (allowLossy == FALSE) {
            return NULL;
        }
        flags |= MTCP_LOSSY;
    }
    path = (struct MTConversionPath *)AllocMem(sizeof(struct MTConversionPath),
        MEMF_CLEAR);
    if (path == NULL) {
        return NULL;
    }
    path->mcp_SourceMIME = MTConvCopyString(src->mfe_MIME);
    path->mcp_DestMIME = MTConvCopyString(dst->mfe_MIME);
    path->mcp_GroupID = src->mfe_GroupID;
    path->mcp_Flags = flags;
    path->mcp_SourceBase = MTConvCopyString(src->mfe_BaseName);
    path->mcp_DestBase = MTConvCopyString(dst->mfe_BaseName);
    path->mcp_FilterBase = NULL;
    return path;
}

struct MTConversionPath *
MTFindConversionPathA(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    struct List *readList;
    struct List *writeList;
    struct MTFormatEntry *src;
    struct MTFormatEntry *dst;
    struct MTConversionPath *path;
    ULONG groupID;
    STRPTR srcMime;
    STRPTR dstMime;
    ULONG allowLossy;
    struct TagItem *tag;
    struct TagItem readTags[8];
    struct TagItem writeTags[8];

    if (mtl == NULL || attrs == NULL) {
        return NULL;
    }
    groupID = 0;
    srcMime = NULL;
    dstMime = NULL;
    allowLossy = TRUE;
    for (tag = attrs; tag->ti_Tag != TAG_DONE; tag++) {
        switch (tag->ti_Tag) {
            case MTCA_GroupID:
                groupID = tag->ti_Data;
                break;
            case MTCA_SourceMIME:
                srcMime = (STRPTR)tag->ti_Data;
                break;
            case MTCA_DestMIME:
                dstMime = (STRPTR)tag->ti_Data;
                break;
            case MTCA_AllowLossy:
                allowLossy = tag->ti_Data ? TRUE : FALSE;
                break;
            default:
                break;
        }
    }
    if (srcMime == NULL || dstMime == NULL) {
        return NULL;
    }
    readTags[0].ti_Tag = MTEFA_GroupID;
    readTags[0].ti_Data = groupID;
    readTags[1].ti_Tag = MTEFA_MIME;
    readTags[1].ti_Data = (ULONG)srcMime;
    readTags[2].ti_Tag = MTEFA_Flags;
    readTags[2].ti_Data = MTFF_READABLE;
    readTags[3].ti_Tag = MTEFA_RequireFlags;
    readTags[3].ti_Data = MTFF_READABLE;
    readTags[4].ti_Tag = TAG_DONE;
    readTags[4].ti_Data = 0;
    writeTags[0].ti_Tag = MTEFA_GroupID;
    writeTags[0].ti_Data = groupID;
    writeTags[1].ti_Tag = MTEFA_MIME;
    writeTags[1].ti_Data = (ULONG)dstMime;
    writeTags[2].ti_Tag = MTEFA_Flags;
    writeTags[2].ti_Data = MTFF_WRITABLE;
    writeTags[3].ti_Tag = MTEFA_RequireFlags;
    writeTags[3].ti_Data = MTFF_WRITABLE;
    writeTags[4].ti_Tag = TAG_DONE;
    writeTags[4].ti_Data = 0;
    readList = MTEnumerateFormatsA(mtl, readTags);
    writeList = MTEnumerateFormatsA(mtl, writeTags);
    src = MTConvFindFormat(readList, srcMime);
    dst = MTConvFindWriteFormat(writeList, dstMime);
    path = MTConvBuildPath(src, dst, allowLossy);
    MTFreeFormatList(readList);
    MTFreeFormatList(writeList);
    return path;
}

struct List *
MTEnumerateConversionsA(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    struct List *out;
    struct List *readList;
    struct List *writeList;
    struct Node *sn;
    struct Node *dn;
    struct MTFormatEntry *src;
    struct MTFormatEntry *dst;
    struct MTConversionPath *path;
    ULONG groupID;
    STRPTR srcMime;
    STRPTR dstMime;
    ULONG allowLossy;
    BOOL requireStreaming;
    struct TagItem *tag;
    struct TagItem readTags[6];
    struct TagItem writeTags[6];

    if (mtl == NULL) {
        return NULL;
    }
    out = (struct List *)AllocMem(sizeof(struct List), MEMF_CLEAR);
    if (out == NULL) {
        return NULL;
    }
    NewList(out);
    groupID = 0;
    srcMime = NULL;
    dstMime = NULL;
    allowLossy = TRUE;
    requireStreaming = FALSE;
    if (attrs != NULL) {
        for (tag = attrs; tag->ti_Tag != TAG_DONE; tag++) {
            switch (tag->ti_Tag) {
                case MTCA_GroupID:
                    groupID = tag->ti_Data;
                    break;
                case MTCA_SourceMIME:
                    srcMime = (STRPTR)tag->ti_Data;
                    break;
                case MTCA_DestMIME:
                    dstMime = (STRPTR)tag->ti_Data;
                    break;
                case MTCA_RequireStreaming:
                    requireStreaming = tag->ti_Data ? TRUE : FALSE;
                    break;
                case MTCA_AllowLossy:
                    allowLossy = tag->ti_Data ? TRUE : FALSE;
                    break;
                default:
                    break;
            }
        }
    }
    readTags[0].ti_Tag = MTEFA_GroupID;
    readTags[0].ti_Data = groupID;
    readTags[1].ti_Tag = MTEFA_Flags;
    readTags[1].ti_Data = MTFF_READABLE;
    readTags[2].ti_Tag = MTEFA_RequireFlags;
    readTags[2].ti_Data = MTFF_READABLE;
    readTags[3].ti_Tag = TAG_DONE;
    readTags[3].ti_Data = 0;
    writeTags[0].ti_Tag = MTEFA_GroupID;
    writeTags[0].ti_Data = groupID;
    writeTags[1].ti_Tag = MTEFA_Flags;
    writeTags[1].ti_Data = MTFF_WRITABLE;
    writeTags[2].ti_Tag = MTEFA_RequireFlags;
    writeTags[2].ti_Data = MTFF_WRITABLE;
    writeTags[3].ti_Tag = TAG_DONE;
    writeTags[3].ti_Data = 0;
    readList = MTEnumerateFormatsA(mtl, readTags);
    writeList = MTEnumerateFormatsA(mtl, writeTags);
    if (readList == NULL || writeList == NULL) {
        MTFreeFormatList(readList);
        MTFreeFormatList(writeList);
        FreeMem(out, sizeof(struct List));
        return NULL;
    }
    if (srcMime != NULL && dstMime != NULL) {
        path = MTFindConversionPathA(mtl, attrs);
        if (path != NULL) {
            AddTail(out, (struct Node *)path);
        }
    } else {
        for (sn = readList->lh_Head; sn->ln_Succ != NULL; sn = sn->ln_Succ) {
            src = (struct MTFormatEntry *)sn;
            if (srcMime != NULL && src->mfe_MIME != NULL &&
                Stricmp(src->mfe_MIME, srcMime) != 0) {
                continue;
            }
            for (dn = writeList->lh_Head; dn->ln_Succ != NULL; dn = dn->ln_Succ) {
                dst = (struct MTFormatEntry *)dn;
                if (dstMime != NULL && dst->mfe_MIME != NULL &&
                    Stricmp(dst->mfe_MIME, dstMime) != 0) {
                    continue;
                }
                path = MTConvBuildPath(src, dst, allowLossy);
                if (path == NULL) {
                    continue;
                }
                if (requireStreaming && !(path->mcp_Flags & MTCP_STREAMING)) {
                    MTConvFreePath(path);
                    continue;
                }
                AddTail(out, (struct Node *)path);
            }
        }
    }
    MTFreeFormatList(readList);
    MTFreeFormatList(writeList);
    return out;
}

BOOL
MTQueryCanConvertA(struct MediaTypesLib *mtl, STRPTR srcMime, STRPTR destMime,
    ULONG groupID, struct TagItem *attrs)
{
    struct MTConversionPath *path;
    struct TagItem localTags[8];
    LONG i;
    struct TagItem *tag;

    if (mtl == NULL || srcMime == NULL || destMime == NULL) {
        return FALSE;
    }
    i = 0;
    localTags[i].ti_Tag = MTCA_GroupID;
    localTags[i].ti_Data = groupID;
    i++;
    localTags[i].ti_Tag = MTCA_SourceMIME;
    localTags[i].ti_Data = (ULONG)srcMime;
    i++;
    localTags[i].ti_Tag = MTCA_DestMIME;
    localTags[i].ti_Data = (ULONG)destMime;
    i++;
    if (attrs != NULL) {
        for (tag = attrs; tag->ti_Tag != TAG_DONE && i < 7; tag++) {
            localTags[i] = *tag;
            i++;
        }
    }
    localTags[i].ti_Tag = TAG_DONE;
    localTags[i].ti_Data = 0;
    path = MTFindConversionPathA(mtl, localTags);
    if (path == NULL) {
        return FALSE;
    }
    MTConvFreePath(path);
    return TRUE;
}

void
MTFreeFormatList(struct List *list)
{
    struct Node *n;
    struct Node *nn;
    struct MTFormatEntry *fe;

    if (list == NULL) {
        return;
    }
    for (n = list->lh_Head; n->ln_Succ != NULL; n = nn) {
        nn = n->ln_Succ;
        fe = (struct MTFormatEntry *)n;
        Remove(n);
        if (fe->mfe_MIME != NULL) {
            FreeMem(fe->mfe_MIME, MT_StrLen(fe->mfe_MIME) + 1);
        }
        if (fe->mfe_BaseName != NULL) {
            FreeMem(fe->mfe_BaseName, MT_StrLen(fe->mfe_BaseName) + 1);
        }
        if (fe->mfe_Name != NULL) {
            FreeMem(fe->mfe_Name, MT_StrLen(fe->mfe_Name) + 1);
        }
        FreeMem(fe, sizeof(struct MTFormatEntry));
    }
    FreeMem(list, sizeof(struct List));
}

void
MTFreeConversionList(struct List *list)
{
    struct Node *n;
    struct Node *nn;
    struct MTConversionPath *path;

    if (list == NULL) {
        return;
    }
    for (n = list->lh_Head; n->ln_Succ != NULL; n = nn) {
        nn = n->ln_Succ;
        path = (struct MTConversionPath *)n;
        Remove(n);
        MTConvFreePath(path);
    }
    FreeMem(list, sizeof(struct List));
}

/*
 * First MIME alias registered for this MediaType (stable registry string).
 */
static STRPTR
MTConvPrimaryMIME(struct MediaTypesLib *mtl, struct MediaType *mt)
{
    struct Token *tok;
    struct Node *n;
    struct MimeAlias *ma;
    STRPTR mime;

    mime = NULL;
    if (mtl == NULL || mt == NULL) {
        return NULL;
    }
    tok = mtl->mtl_Token;
    if (tok == NULL) {
        return NULL;
    }
    ObtainSemaphoreShared(&tok->t_Lock);
    for (n = tok->t_MimeList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        ma = (struct MimeAlias *)n;
        if (ma->ma_MediaType == mt && ma->ma_Mime != NULL && ma->ma_Mime[0]) {
            mime = ma->ma_Mime;
            break;
        }
    }
    ReleaseSemaphore(&tok->t_Lock);
    return mime;
}

/*
 * Same-medium picture convert: share the decoded MTImage with a new object
 * of the destination writer class. Caller SaveMTObject()'s the result, then
 * DisposeMTObject(). attrs may carry encode tags (JPEG quality, PNG level).
 */
Object *
MTConvertPictureA(struct MediaTypesLib *mtl, Object *src, STRPTR destMime,
    struct TagItem *attrs)
{
    struct MTObjectData *mod;
    struct MediaType *srcMt;
    struct MTImage *img;
    Object *dest;
    STRPTR srcMime;
    ULONG groupID;
    struct TagItem ntags[8];
    LONG i;
    LONG sameMime;
    /* Persistent placeholder — MTSource may keep SourceAddress. */
    static UBYTE s_empty;

    (void)attrs;
    if (mtl == NULL || src == NULL || destMime == NULL || destMime[0] == '\0') {
        return NULL;
    }
    if (mtl->mtl_MTClass == NULL) {
        return NULL;
    }
    mod = INST_DATA(mtl->mtl_MTClass, src);
    if (mod == NULL) {
        return NULL;
    }
    srcMt = mod->mto_MediaType;
    srcMime = MTConvPrimaryMIME(mtl, srcMt);
    if (srcMime == NULL) {
        /* Basename fallback so builtins still convert without MIME attrs. */
        if (srcMt != NULL && srcMt->mtn_Header != NULL &&
            srcMt->mtn_Header->mth_BaseName != NULL) {
            if (Stricmp(srcMt->mtn_Header->mth_BaseName, "png") == 0) {
                srcMime = "image/png";
            } else if (Stricmp(srcMt->mtn_Header->mth_BaseName, "jpeg") == 0) {
                srcMime = "image/jpeg";
            }
        }
    }
    if (srcMime == NULL) {
        return NULL;
    }
    groupID = GID_PICTURE;
    if (srcMt != NULL && srcMt->mtn_Header != NULL) {
        groupID = srcMt->mtn_Header->mth_GroupID;
    }
    if (groupID != GID_PICTURE) {
        return NULL;
    }
    sameMime = (Stricmp(srcMime, destMime) == 0) ? TRUE : FALSE;
    if (!sameMime) {
        if (!MTQueryCanConvertA(mtl, srcMime, destMime, groupID, NULL)) {
            return NULL;
        }
    } else {
        /* Same MIME re-encode still needs a writable target. */
        if (!MediaTypeSupportsFormat(MTMimeFind(mtl, destMime), MTM_WRITE,
            destMime)) {
            return NULL;
        }
    }

    img = MTObtainImageA(mtl, src, NULL);
    if (img == NULL || img->mti_Master == NULL || img->mti_Width == 0) {
        if (img != NULL) {
            MTReleaseImage(mtl, img);
        }
        return NULL;
    }

    s_empty = 0;
    i = 0;
    ntags[i].ti_Tag = MTA_MIMEType;
    ntags[i].ti_Data = (ULONG)destMime;
    i++;
    ntags[i].ti_Tag = MTA_SourceType;
    ntags[i].ti_Data = MTST_MEMORY;
    i++;
    ntags[i].ti_Tag = MTA_SourceAddress;
    ntags[i].ti_Data = (ULONG)&s_empty;
    i++;
    ntags[i].ti_Tag = MTA_SourceSize;
    ntags[i].ti_Data = 0;
    i++;
    ntags[i].ti_Tag = MTA_GroupID;
    ntags[i].ti_Data = groupID;
    i++;
    ntags[i].ti_Tag = TAG_END;
    ntags[i].ti_Data = 0;

    dest = MTNewObjectA(mtl, NULL, ntags);
    if (dest == NULL) {
        MTReleaseImage(mtl, img);
        return NULL;
    }

    /* Attach shared image for MTM_WRITE (refcount bumped in OM_SET). */
    SetAttrs(dest, MTA_MTImage, (ULONG)img, TAG_END);
    MTReleaseImage(mtl, img);
    return dest;
}
