/*
 * mt_capability.c - MTCA descriptor chunk parse and capability list helpers.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/lists.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <mediatypes/mt_amiga.h>
#include <proto/alib.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/capabilityclass.h>
#include <libraries/mtinterface.h>
#include <mediatypes/mt_internal.h>

static STRPTR
MTCapCopyString(APTR data, LONG len, STRPTR p, STRPTR end)
{
    ULONG slen;
    STRPTR s;
    STRPTR copy;

    s = p;
    if (s >= end) {
        return NULL;
    }
    slen = MT_StrLen(s);
    if (slen == 0) {
        copy = (STRPTR)AllocMem(1, MEMF_CLEAR);
        return copy;
    }
    copy = (STRPTR)AllocMem(slen + 1, MEMF_CLEAR);
    if (copy == NULL) {
        return NULL;
    }
    CopyMem(s, copy, slen + 1);
    return copy;
}

static STRPTR
MTCapAdvanceString(STRPTR p, STRPTR end)
{
    ULONG slen;

    if (p >= end) {
        return end;
    }
    slen = MT_StrLen(p);
    p = p + slen + 1;
    while (p < end && (((ULONG)p & 1) != 0)) {
        p++;
    }
    return p;
}

void
MTIfaceFreeMediaType(struct MediaType *mt)
{
    struct Node *n;
    struct Node *nn;
    struct MTIfaceEntry *ie;

    if (mt == NULL) {
        return;
    }
    for (n = mt->mtn_IfaceList.lh_Head; n->ln_Succ != NULL; n = nn) {
        nn = n->ln_Succ;
        ie = (struct MTIfaceEntry *)n;
        Remove(n);
        FreeMem(ie, sizeof(struct MTIfaceEntry));
    }
    NewList(&mt->mtn_IfaceList);
    mt->mtn_Flags &= ~MTNF_IFACE_EXPLICIT;
}

void
MTCapabilityFreeMediaType(struct MediaType *mt)
{
    struct Node *n;
    struct Node *nn;
    struct Node *fn;
    struct Node *fnn;
    struct MTCapability *cap;
    struct MTWriteCapability *wf;

    if (mt == NULL) {
        return;
    }
    for (n = mt->mtn_CapabilityList.lh_Head; n->ln_Succ != NULL; n = nn) {
        nn = n->ln_Succ;
        cap = (struct MTCapability *)n;
        Remove(n);
        for (fn = cap->mc_WriteFormats.lh_Head; fn->ln_Succ != NULL; fn = fnn) {
            fnn = fn->ln_Succ;
            wf = (struct MTWriteCapability *)fn;
            Remove(fn);
            if (wf->mwc_MIME != NULL) {
                FreeMem(wf->mwc_MIME, MT_StrLen(wf->mwc_MIME) + 1);
            }
            FreeMem(wf, sizeof(struct MTWriteCapability));
        }
        if (cap->mc_Name != NULL) {
            FreeMem(cap->mc_Name, MT_StrLen(cap->mc_Name) + 1);
        }
        FreeMem(cap, sizeof(struct MTCapability));
    }
    NewList(&mt->mtn_CapabilityList);
    mt->mtn_Interfaces = 0;
    MTIfaceFreeMediaType(mt);
}

/*
 * Parse optional MTIF chunk into mtn_IfaceList.  See mtinterface.h.
 * Returns 1 on success (including empty/absent-valid), 0 on hard failure.
 */
LONG
MTParseMtifChunk(struct MediaType *mt, APTR data, LONG len)
{
    ULONG version;
    ULONG count;
    ULONG i;
    STRPTR p;
    STRPTR end;
    struct MTIfaceEntry *ie;

    if (mt == NULL || data == NULL || len < 8) {
        return 0;
    }
    MTIfaceFreeMediaType(mt);
    p = (STRPTR)data;
    end = (STRPTR)((UBYTE *)data + len);
    version = *((ULONG *)p);
    p = p + 4;
    if (version != MTIF_VERSION_1) {
        return 0;
    }
    count = *((ULONG *)p);
    p = p + 4;
    for (i = 0; i < count; i++) {
        if ((p + 8) > end) {
            MTIfaceFreeMediaType(mt);
            return 0;
        }
        ie = (struct MTIfaceEntry *)AllocMem(sizeof(struct MTIfaceEntry),
            MEMF_CLEAR);
        if (ie == NULL) {
            MTIfaceFreeMediaType(mt);
            return 0;
        }
        ie->mie_ID = *((ULONG *)p);
        p = p + 4;
        ie->mie_Version = *((UWORD *)p);
        p = p + 2;
        ie->mie_Flags = *((UWORD *)p);
        p = p + 2;
        AddTail(&mt->mtn_IfaceList, (struct Node *)ie);
    }
    mt->mtn_Flags |= MTNF_IFACE_EXPLICIT;
    return 1;
}

LONG
MTParseMtcaChunk(struct MediaType *mt, APTR data, LONG len)
{
    ULONG version;
    ULONG methodCount;
    ULONG formatCount;
    ULONG i;
    ULONG j;
    ULONG flags;
    ULONG groupID;
    STRPTR p;
    STRPTR end;
    STRPTR mimeCopy;
    struct MTCapability *cap;
    struct MTWriteCapability *wf;

    if (mt == NULL || data == NULL || len < 12) {
        return 0;
    }
    p = (STRPTR)data;
    end = (STRPTR)((UBYTE *)data + len);
    version = *((ULONG *)p);
    p = p + 4;
    if (version != MTCA_VERSION_1) {
        return 0;
    }
    mt->mtn_Interfaces = *((ULONG *)p);
    p = p + 4;
    methodCount = *((ULONG *)p);
    p = p + 4;
    for (i = 0; i < methodCount; i++) {
        if ((p + 12) > end) {
            break;
        }
        cap = (struct MTCapability *)AllocMem(sizeof(struct MTCapability),
            MEMF_CLEAR);
        if (cap == NULL) {
            return 0;
        }
        NewList(&cap->mc_WriteFormats);
        cap->mc_MethodID = *((ULONG *)p);
        p = p + 4;
        cap->mc_Flags = *((ULONG *)p);
        p = p + 4;
        cap->mc_Flags |= MTCF_DESCRIPTOR;
        formatCount = *((ULONG *)p);
        p = p + 4;
        for (j = 0; j < formatCount; j++) {
            if ((p + 8) > end) {
                break;
            }
            wf = (struct MTWriteCapability *)AllocMem(
                sizeof(struct MTWriteCapability), MEMF_CLEAR);
            if (wf == NULL) {
                MTCapabilityFreeMediaType(mt);
                return 0;
            }
            flags = *((ULONG *)p);
            p = p + 4;
            groupID = *((ULONG *)p);
            p = p + 4;
            mimeCopy = MTCapCopyString(data, len, p, end);
            p = MTCapAdvanceString(p, end);
            if (mimeCopy == NULL) {
                FreeMem(wf, sizeof(struct MTWriteCapability));
                MTCapabilityFreeMediaType(mt);
                return 0;
            }
            wf->mwc_Flags = flags;
            wf->mwc_GroupID = groupID;
            wf->mwc_MIME = mimeCopy;
            AddTail(&cap->mc_WriteFormats, (struct Node *)wf);
        }
        AddTail(&mt->mtn_CapabilityList, (struct Node *)cap);
    }
    return 1;
}

BOOL
MediaTypeSupportsFormat(struct MediaType *mt, ULONG method, STRPTR mime)
{
    struct Node *n;
    struct Node *fn;
    struct MTCapability *cap;
    struct MTWriteCapability *wf;
    BOOL anyWrite;
    BOOL wantNative;

    if (mt == NULL) {
        return FALSE;
    }
    wantNative = FALSE;
    if (mime == NULL || mime[0] == '\0') {
        wantNative = TRUE;
    }
    for (n = mt->mtn_CapabilityList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        cap = (struct MTCapability *)n;
        if (cap->mc_MethodID != method) {
            continue;
        }
        if (method != MTM_WRITE) {
            return TRUE;
        }
        anyWrite = FALSE;
        for (fn = cap->mc_WriteFormats.lh_Head; fn->ln_Succ != NULL; fn = fn->ln_Succ) {
            wf = (struct MTWriteCapability *)fn;
            anyWrite = TRUE;
            if (wantNative && (wf->mwc_Flags & MWCF_NATIVE)) {
                return TRUE;
            }
            if (wf->mwc_MIME != NULL && mime != NULL &&
                Stricmp(wf->mwc_MIME, mime) == 0) {
                return TRUE;
            }
        }
        if (anyWrite == FALSE && (cap->mc_Flags & MTCF_NATIVE_FORMAT)) {
            return TRUE;
        }
    }
    return FALSE;
}
