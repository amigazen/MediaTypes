/*
 * mt_descriptor.c - IFF DTYP/DTHD descriptor load with MIME extension.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/lists.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <mediatypes/mt_amiga.h>
#include <proto/iffparse.h>
#include <proto/alib.h>
#include <libraries/iffparse.h>
#include <libraries/mediatypes.h>
#include <libraries/capabilityclass.h>
#include <libraries/mtinterface.h>
#include <mediatypes/mt_internal.h>

static BYTE ASCIITable[256] = {
    0,0,0,0,0,0,0,1,1,1,1,1,1,1,0,0,0,1,0,1,0,0,0,0,0,0,0,1,0,0,0,0,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
};

static BYTE BinaryTable[256] = {
    1,1,1,1,1,1,1,0,0,0,0,0,0,0,1,1,1,0,1,0,1,1,1,1,1,1,1,0,1,1,1,1,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,1,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
};

static struct List *MTListForType(struct Token *tok, UWORD type)
{
    if (tok == NULL) {
        return NULL;
    }
    switch (type) {
        case MTF_IFF:
            return &tok->t_IFFList;
        case MTF_ASCII:
            return &tok->t_ASCIIList;
        default:
            return &tok->t_BinaryList;
    }
}

static void MTInsertMediaType(struct List *list, struct MediaType *mt)
{
    struct Node *n;
    struct MediaType *cur;
    UWORD pri;
    UWORD cpri;

    pri = 0;
    if (mt->mtn_Header != NULL) {
        pri = mt->mtn_Header->mth_Priority;
    }
    for (n = list->lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        cur = (struct MediaType *)n;
        cpri = 0;
        if (cur->mtn_Header != NULL) {
            cpri = cur->mtn_Header->mth_Priority;
        }
        if (pri > cpri) {
            Insert(list, (struct Node *)mt, n->ln_Pred);
            return;
        }
    }
    AddTail(list, (struct Node *)mt);
}

static LONG MTParseMimeChunk(struct MediaTypesLib *mtl, struct MediaType *mt,
    APTR data, LONG len)
{
    ULONG count;
    ULONG i;
    STRPTR p;
    STRPTR s;
    ULONG slen;

    if (data == NULL || len < 4) {
        return 0;
    }
    count = *((ULONG *)data);
    p = (STRPTR)((UBYTE *)data + 4);
    for (i = 0; i < count; i++) {
        if (p >= (STRPTR)((UBYTE *)data + len)) {
            break;
        }
        s = p;
        slen = MT_StrLen(s);
        if (slen > 0) {
            MTMimeAddAlias(mtl, mt, s);
        }
        p = p + slen + 1;
        while (((ULONG)p & 1) != 0) {
            p++;
        }
    }
    return 1;
}

static struct MediaType *MTAllocFromHeader(struct MediaTypesLib *mtl,
    struct MediaTypeHeader *hdr, ULONG extra)
{
    struct MediaType *mt;
    ULONG total;

    total = sizeof(struct MediaType) + extra;
    mt = (struct MediaType *)AllocMem(total, MEMF_CLEAR);
    if (mt == NULL) {
        return NULL;
    }
    mt->mtn_Header = hdr;
    mt->mtn_Length = total;
    NewList(&mt->mtn_ToolList);
    NewList(&mt->mtn_MimeList);
    NewList(&mt->mtn_CapabilityList);
    NewList(&mt->mtn_IfaceList);
    mt->mtn_Interfaces = 0;
    mt->mtn_Flags = 0;
    return mt;
}

static LONG MTLoadDescriptorFile(struct MediaTypesLib *mtl, STRPTR path)
{
    struct IFFHandle *iff;
    struct StoredProperty *sp;
    struct MediaTypeHeader *hdr;
    struct MediaType *mt;
    BPTR fh;
    LONG ok;
    UWORD dtype;
    ULONG hdrLen;

    ok = 0;
    fh = Open(path, MODE_OLDFILE);
    if (fh == 0) {
        return 0;
    }
    iff = AllocIFF();
    if (iff == NULL) {
        Close(fh);
        return 0;
    }
    iff->iff_Stream = (ULONG)fh;
    InitIFFasDOS(iff);
    if (OpenIFF(iff, IFFF_READ) != 0) {
        FreeIFF(iff);
        Close(fh);
        return 0;
    }

    /* Collect DTHD / MIME / MTCA as properties so sc_Data stays valid. */
    PropChunk(iff, ID_DTYP, ID_DTHD);
    PropChunk(iff, ID_DTYP, ID_MIME);
    PropChunk(iff, ID_DTYP, ID_MTCA);
    PropChunk(iff, ID_DTYP, ID_MTIF);
    if (ParseIFF(iff, IFFPARSE_SCAN) != 0) {
        CloseIFF(iff);
        FreeIFF(iff);
        Close(fh);
        return 0;
    }

    sp = FindProp(iff, ID_DTYP, ID_DTHD);
    if (sp == NULL || sp->sp_Data == NULL || sp->sp_Size < (LONG)MTHSIZE) {
        CloseIFF(iff);
        FreeIFF(iff);
        Close(fh);
        return 0;
    }

    /*
     * Copy the header out of IFF storage before CloseIFF frees it.  It
     * lives in the same allocation as the MediaType (mtn_Length covers
     * both) so MTRegistryFree releases it; string fields in DTHD are
     * offsets into the chunk and are relocated below.
     */
    hdrLen = sp->sp_Size;
    mt = MTAllocFromHeader(mtl, NULL, hdrLen);
    if (mt == NULL) {
        CloseIFF(iff);
        FreeIFF(iff);
        Close(fh);
        return 0;
    }
    hdr = (struct MediaTypeHeader *)((UBYTE *)mt + sizeof(struct MediaType));
    CopyMem(sp->sp_Data, hdr, hdrLen);
    mt->mtn_Header = hdr;

    /* Relocate STRPTR / mask fields that are chunk-relative offsets. */
    if (hdr->mth_Name != NULL) {
        hdr->mth_Name = (STRPTR)((UBYTE *)hdr + (ULONG)hdr->mth_Name);
    }
    if (hdr->mth_BaseName != NULL) {
        hdr->mth_BaseName = (STRPTR)((UBYTE *)hdr + (ULONG)hdr->mth_BaseName);
    }
    if (hdr->mth_Pattern != NULL) {
        hdr->mth_Pattern = (STRPTR)((UBYTE *)hdr + (ULONG)hdr->mth_Pattern);
    }
    if (hdr->mth_Mask != NULL) {
        hdr->mth_Mask = (WORD *)((UBYTE *)hdr + (ULONG)hdr->mth_Mask);
    }

    sp = FindProp(iff, ID_DTYP, ID_MIME);
    if (sp != NULL && sp->sp_Data != NULL) {
        MTParseMimeChunk(mtl, mt, sp->sp_Data, sp->sp_Size);
    }
    sp = FindProp(iff, ID_DTYP, ID_MTCA);
    if (sp != NULL && sp->sp_Data != NULL) {
        MTParseMtcaChunk(mt, sp->sp_Data, sp->sp_Size);
    }
    sp = FindProp(iff, ID_DTYP, ID_MTIF);
    if (sp != NULL && sp->sp_Data != NULL) {
        MTParseMtifChunk(mt, sp->sp_Data, sp->sp_Size);
    }

    dtype = MTF_BINARY;
    if (hdr->mth_Flags & MTF_TYPE_MASK) {
        dtype = hdr->mth_Flags & MTF_TYPE_MASK;
    }
    ObtainSemaphore(&mtl->mtl_Token->t_Lock);
    MTInsertMediaType(MTListForType(mtl->mtl_Token, dtype), mt);
    ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
    ok = 1;
    CloseIFF(iff);
    FreeIFF(iff);
    Close(fh);
    return ok;
}

static void MTLoadDir(struct MediaTypesLib *mtl, STRPTR dir)
{
    BPTR lock;
    struct FileInfoBlock *fib;
    STRPTR path;

    if (dir == NULL || mtl == NULL) {
        return;
    }
    lock = Lock(dir, ACCESS_READ);
    if (lock == 0) {
        return;
    }
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, TAG_DONE);
    if (fib == NULL) {
        UnLock(lock);
        return;
    }
    path = (STRPTR)AllocMem(512, MEMF_CLEAR);
    if (path == NULL) {
        FreeDosObject(DOS_FIB, fib);
        UnLock(lock);
        return;
    }
    if (Examine(lock, fib) != 0) {
        while (ExNext(lock, fib) != 0) {
            if (fib->fib_DirEntryType > 0) {
                continue;
            }
            /* Accept classic DEVS:DataTypes names and .descriptor files. */
            Strncpy(path, dir, 512);
            AddPart(path, fib->fib_FileName, 512);
            MTLoadDescriptorFile(mtl, path);
        }
    }
    FreeMem(path, 512);
    FreeDosObject(DOS_FIB, fib);
    UnLock(lock);
}

LONG
MTDescriptorLoadAll(struct MediaTypesLib *mtl)
{
    struct MediaType *mt;
    struct MediaTypeHeader *hdr;

    if (mtl == NULL) {
        return 0;
    }
    /*
     * Only scan DEVS:MediaTypes at OpenLibrary time. Walking the entire
     * DEVS:DataTypes tree with ParseIFF on every open looks like a hang
     * on machines with a full datatype set; legacy DTDesc import can be
     * a later explicit API.
     */
    MTLoadDir(mtl, "DEVS:MediaTypes");
    /* Header shares the MediaType allocation so MTRegistryFree frees it. */
    mt = MTAllocFromHeader(mtl, NULL, MTHSIZE);
    if (mt != NULL) {
        hdr = (struct MediaTypeHeader *)((UBYTE *)mt + sizeof(struct MediaType));
        hdr->mth_Name = "Directory";
        hdr->mth_BaseName = "directory";
        hdr->mth_GroupID = GID_SYSTEM;
        hdr->mth_Priority = 1;
        mt->mtn_Header = hdr;
        ObtainSemaphore(&mtl->mtl_Token->t_Lock);
        AddTail(&mtl->mtl_Token->t_AuxList, (struct Node *)mt);
        ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
    }
    return 1;
}

void
MTDescriptorFreeAll(struct MediaTypesLib *mtl)
{
    MTRegistryFree(mtl);
    MTRegistryInit(mtl);
}

struct MediaType *
MTDescriptorSniff(struct MediaTypesLib *mtl, struct MTHookContext *ctx,
    STRPTR buffer, LONG len, LONG size, STRPTR filename)
{
    struct Token *t;
    struct List *list;
    struct MediaType *mtn;
    struct MediaTypeHeader *dth;
    struct Node *node;
    BOOL match;
    BOOL reset;
    WORD i;
    LONG j;
    LONG ascii;
    WORD type;
    LONG perc;
    LONG probe;
    UBYTE ch;
    UBYTE uch;
    ULONG head;
    ULONG next;
    BOOL iffc;

    t = mtl->mtl_Token;
    mtn = NULL;
    match = FALSE;
    reset = FALSE;
    if (filename == NULL) {
        filename = "";
    }
    if (len < 0) {
        len = 0;
    }
    /* ASCII/binary heuristic only needs a prefix, not the whole file. */
    probe = len;
    if (probe > (LONG)MT_SNIFF_DEFAULT) {
        probe = (LONG)MT_SNIFF_DEFAULT;
    }
    head = MAKE_ID(buffer[0], buffer[1], buffer[2], buffer[3]);
    next = MAKE_ID(buffer[4], buffer[5], buffer[6], buffer[7]) + 8;
    iffc = FALSE;
    /*
     * Classic datatypes heuristic: FORM size vs file size.  When size
     * is unknown/zero (memory sniff with no FIB), trust the IFF magic
     * alone so ILBM/etc. still reach t_IFFList.
     */
    if (head == MAKE_ID('F','O','R','M') ||
        head == MAKE_ID('C','A','T',' ') ||
        head == MAKE_ID('L','I','S','T')) {
        if (size <= 0) {
            iffc = TRUE;
        } else if ((next >= (3 * (size / 4))) &&
                   (next <= (4 * (size / 3)))) {
            iffc = TRUE;
        } else if (len >= 12) {
            /* Truncated probe vs full FORM size — still an IFF container. */
            iffc = TRUE;
        }
    }
    if (iffc && head == MAKE_ID('F','O','R','M')) {
        type = MTF_IFF;
        list = &t->t_IFFList;
    } else if (iffc && head == MAKE_ID('C','A','T',' ')) {
        type = MTF_IFF;
        list = &t->t_IFFList;
    } else if (iffc && head == MAKE_ID('L','I','S','T')) {
        type = MTF_IFF;
        list = &t->t_IFFList;
    } else {
        type = MTF_BINARY;
        list = &t->t_BinaryList;
        ascii = 0;
        for (j = 0; j < probe; j++) {
            if (ASCIITable[(UBYTE)buffer[j]]) {
                ascii++;
            } else if (BinaryTable[(UBYTE)buffer[j]]) {
                ascii = 0;
                break;
            }
        }
        perc = (3 * probe) / 4;
        if (ascii > perc) {
            type = MTF_ASCII;
            list = &t->t_ASCIIList;
        }
    }
    if (list != NULL) {
        for (node = list->lh_Head; node->ln_Succ != NULL && match == FALSE;
             node = node->ln_Succ) {
            mtn = (struct MediaType *)node;
            dth = mtn->mtn_Header;
            if (dth == NULL) {
                continue;
            }
            if (mtn->mtn_Function != NULL && dth->mth_MaskLen == 0) {
                match = (*mtn->mtn_Function)(ctx);
                reset = TRUE;
            } else if (len >= dth->mth_MaskLen) {
                match = TRUE;
                for (i = 0; i < dth->mth_MaskLen && match; i++) {
                    if (dth->mth_Mask[i] >= 0) {
                        ch = (UBYTE)dth->mth_Mask[i];
                        uch = ch;
                        if (!(dth->mth_Flags & MTF_CASE)) {
                            if (ToUpper(ch) == ch) {
                                uch = ToLower(ch);
                            }
                        }
                        if (buffer[i] != ch && buffer[i] != uch) {
                            match = FALSE;
                        }
                    }
                }
                if (match && dth->mth_Pattern != NULL && dth->mth_Pattern[0] != '\0') {
                    if (Stricmp(dth->mth_Pattern, filename) != 0) {
                        match = FALSE;
                    }
                }
                if (match && mtn->mtn_Function != NULL) {
                    match = (*mtn->mtn_Function)(ctx);
                    reset = TRUE;
                }
            }
            if (reset && ctx->mthc_FileHandle != 0) {
                Seek(ctx->mthc_FileHandle, 0, OFFSET_BEGINNING);
                reset = FALSE;
            }
        }
    }
    if (!match) {
        mtn = NULL;
        if (type == MTF_BINARY) {
            for (node = list->lh_Head; node->ln_Succ != NULL; node = node->ln_Succ) {
                mtn = (struct MediaType *)node;
                if (mtn->mtn_Header != NULL &&
                    mtn->mtn_Header->mth_BaseName != NULL &&
                    Stricmp(mtn->mtn_Header->mth_BaseName, "binary") == 0) {
                    break;
                }
                mtn = NULL;
            }
        } else if (type == MTF_ASCII) {
            for (node = list->lh_Head; node->ln_Succ != NULL; node = node->ln_Succ) {
                mtn = (struct MediaType *)node;
                if (mtn->mtn_Header != NULL &&
                    mtn->mtn_Header->mth_BaseName != NULL &&
                    Stricmp(mtn->mtn_Header->mth_BaseName, "ascii") == 0) {
                    break;
                }
                mtn = NULL;
            }
        }
    }
    return mtn;
}
