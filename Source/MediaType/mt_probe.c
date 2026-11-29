/*
 * mt_probe.c - MediaTypes identify (ExamineMT / sniff / MetadataOnly open).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/mediatypes.h>
#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/metadataclass.h>
#include <libraries/mtinterface.h>
#include <string.h>

#include "mediadtype.h"

/*
 * Primary MIME lives on the library Token MIME registry (AddMTMimeAlias),
 * not on mt->mtn_MimeList (that list is initialized but never filled).
 * ListMediaTypesA snapshots it as mtyn_MIME; the STRPTR remains valid
 * until mediatypes.library closes.
 */
STRPTR
MTProbePrimaryMime(struct MediaType *mt)
{
    struct List *list;
    struct Node *n;
    struct MTTypeNode *tn;
    struct TagItem tags[2];
    STRPTR mime;

    if (mt == NULL) {
        return NULL;
    }
    mime = NULL;
    tags[0].ti_Tag = TAG_DONE;
    list = ListMediaTypesA(tags);
    if (list == NULL) {
        return NULL;
    }
    for (n = list->lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        tn = (struct MTTypeNode *)n;
        if (tn->mtyn_MediaType == mt &&
            tn->mtyn_MIME != NULL && tn->mtyn_MIME[0] != '\0') {
            mime = tn->mtyn_MIME;
            break;
        }
    }
    FreeMediaTypeList(list);
    return mime;
}

static VOID
mt_fill_from_node(struct MTProbeResult *out, struct MediaType *mt)
{
    struct MediaTypeHeader *hdr;

    out->mt = mt;
    out->known = TRUE;
    out->mime = MTProbePrimaryMime(mt);
    out->flags = mt->mtn_Flags;
    out->interfaces = mt->mtn_Interfaces;
    hdr = mt->mtn_Header;
    if (hdr != NULL) {
        out->basename = hdr->mth_BaseName;
        out->name = hdr->mth_Name;
        out->groupID = hdr->mth_GroupID;
    }
}

LONG
MTProbeIdentify(STRPTR path, struct MTProbeResult *out)
{
    BPTR lock;
    struct FileInfoBlock *fib;
    struct MediaType *mt;
    APTR sniffBuf;
    BPTR fh;
    LONG nread;
    struct TagItem sniffTags[3];
    STRPTR leaf;

    if (out == NULL || path == NULL) {
        return FALSE;
    }

    out->path = path;
    out->size = 0;
    out->mt = NULL;
    out->mime = NULL;
    out->basename = NULL;
    out->name = NULL;
    out->groupID = 0;
    out->interfaces = 0;
    out->flags = 0;
    out->known = FALSE;

    lock = Lock(path, ACCESS_READ);
    if (lock == NULL) {
        return FALSE;
    }

    fib = AllocDosObject(DOS_FIB, NULL);
    if (fib == NULL) {
        UnLock(lock);
        return FALSE;
    }

    if (Examine(lock, fib)) {
        out->size = (ULONG)fib->fib_Size;
    }

    mt = ExamineMT(lock, fib);
    if (mt != NULL) {
        mt_fill_from_node(out, mt);
        FreeDosObject(DOS_FIB, fib);
        UnLock(lock);
        return TRUE;
    }

    /* Fall back to content sniff (first 8K). */
    sniffBuf = AllocMem(MTCLI_SNIFF_MAX, MEMF_ANY);
    if (sniffBuf == NULL) {
        FreeDosObject(DOS_FIB, fib);
        UnLock(lock);
        return FALSE;
    }

    fh = Open(path, MODE_OLDFILE);
    nread = 0;
    if (fh != NULL) {
        nread = Read(fh, sniffBuf, (LONG)MTCLI_SNIFF_MAX);
        Close(fh);
    }

    leaf = FilePart(path);
    sniffTags[0].ti_Tag = MTA_Name;
    sniffTags[0].ti_Data = (ULONG)(leaf != NULL ? leaf : path);
    sniffTags[1].ti_Tag = TAG_DONE;

    if (nread > 0) {
        mt = SniffMediaTypeA(sniffBuf, (ULONG)nread, sniffTags);
        if (mt != NULL) {
            mt_fill_from_node(out, mt);
        }
    }

    FreeMem(sniffBuf, MTCLI_SNIFF_MAX);
    FreeDosObject(DOS_FIB, fib);
    UnLock(lock);
    return out->known;
}

VOID
MTProbeRelease(struct MTProbeResult *out)
{
    if (out == NULL) {
        return;
    }
    if (out->mt != NULL) {
        ReleaseMediaType(out->mt);
        out->mt = NULL;
    }
    out->mime = NULL;
    out->basename = NULL;
    out->name = NULL;
    out->known = FALSE;
}

Object *
MTProbeOpenObject(STRPTR path)
{
    struct TagItem tags[4];

    if (path == NULL) {
        return NULL;
    }
    tags[0].ti_Tag = MTA_SourceType;
    tags[0].ti_Data = MTST_FILE;
    tags[1].ti_Tag = MTA_MetadataOnly;
    tags[1].ti_Data = TRUE;
    tags[2].ti_Tag = TAG_DONE;
    return NewMTObjectA(path, tags);
}

/*
 * Header/marker extract without pixel decode (library default path).
 * Call before ListMTMetadata when META is requested.
 */
LONG
MTProbeExtractMeta(Object *o)
{
    if (o == NULL) {
        return FALSE;
    }
    /* MTMXF_FULL: codecs may scan past the first chunk cluster when able. */
    if (ExtractMTMetadata(o, MTMXF_FULL, NULL, 0) != MTERROR_OK) {
        return FALSE;
    }
    return TRUE;
}
