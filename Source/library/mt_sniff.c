/*
 * mt_sniff.c - non-destructive header sniffing.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>

#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>

struct MTSniffer *
MTSnifferCreate(struct MediaTypesLib *mtl, BPTR fh, ULONG cap)
{
    struct MTSniffer *snf;
    LONG n;
    LONG pos;

    if (fh == 0) {
        return NULL;
    }
    if (cap == 0) {
        cap = MT_SNIFF_DEFAULT;
    }
    snf = (struct MTSniffer *)AllocMem(sizeof(struct MTSniffer), MEMF_CLEAR);
    if (snf == NULL) {
        return NULL;
    }
    snf->snf_Buffer = (STRPTR)AllocMem(cap + 1, MEMF_CLEAR);
    if (snf->snf_Buffer == NULL) {
        FreeMem(snf, sizeof(struct MTSniffer));
        return NULL;
    }
    snf->snf_Capacity = cap;
    snf->snf_Handle = fh;
    pos = Seek(fh, 0, OFFSET_CURRENT);
    if (pos < 0) {
        pos = 0;
    }
    snf->snf_OrigPos = (ULONG)pos;
    n = Read(fh, snf->snf_Buffer, (LONG)cap);
    if (n < 0) {
        n = 0;
    }
    snf->snf_Length = (ULONG)n;
    Seek(fh, 0, OFFSET_BEGINNING);
    return snf;
}

void
MTSnifferDestroy(struct MTSniffer *snf)
{
    if (snf == NULL) {
        return;
    }
    if (snf->snf_Buffer != NULL) {
        FreeMem(snf->snf_Buffer, snf->snf_Capacity + 1);
    }
    FreeMem(snf, sizeof(struct MTSniffer));
}

struct MediaType *
MTSniffFromBuffer(struct MediaTypesLib *mtl, APTR buf, ULONG len, struct TagItem *tags)
{
    struct MTHookContext ctx;
    STRPTR filename;
    STRPTR mime;

    if (mtl == NULL || buf == NULL || len == 0) {
        return NULL;
    }
    filename = (STRPTR)GetTagData(MTA_Name, 0UL, tags);
    mime = (STRPTR)GetTagData(MTA_MIMEType, 0UL, tags);
    if (mime != NULL) {
        return MTMimeFind(mtl, mime);
    }
    ctx.mthc_SysBase = SysBase;
    ctx.mthc_DOSBase = (struct Library *)DOSBase;
    ctx.mthc_IFFParseBase = IFFParseBase;
    ctx.mthc_UtilityBase = UtilityBase;
    ctx.mthc_Lock = 0;
    ctx.mthc_FIB = NULL;
    ctx.mthc_FileHandle = 0;
    ctx.mthc_IFF = NULL;
    ctx.mthc_Buffer = (STRPTR)buf;
    ctx.mthc_BufferLength = len;
    /*
     * Pass real byte counts as LONG — (WORD)len truncates/sign-flips any
     * buffer >32767 (e.g. 41KB PNG) so mask match fails and NewMTObject
     * falls through to the base class (MTERROR_NOT_AVAILABLE).
     */
    return MTDescriptorSniff(mtl, &ctx, (STRPTR)buf, (LONG)len,
        (LONG)len, filename);
}
