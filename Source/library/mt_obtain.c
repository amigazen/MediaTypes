/*
 * mt_obtain.c - ObtainMediaTypeA, ReleaseMediaType, ExamineMT.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/iffparse.h>

#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>

struct MediaType *
MTExamineFile(struct MediaTypesLib *mtl, BPTR lock, struct FileInfoBlock *fib)
{
    struct MTHookContext ctx;
    struct MediaType *mtn;
    struct IFFHandle *iff;
    UBYTE *buffer;
    WORD len;
    BPTR fh;
    STRPTR path;
    UBYTE nbuff[512];

    mtn = NULL;
    if (mtl == NULL || lock == 0 || fib == NULL) {
        return NULL;
    }
    ObtainSemaphoreShared(&mtl->mtl_Token->t_Lock);
    if (fib->fib_DirEntryType > 0) {
        mtn = NULL;
        for (mtn = (struct MediaType *)mtl->mtl_Token->t_AuxList.lh_Head;
             mtn != NULL && mtn->mtn_Node1.ln_Succ != NULL;
             mtn = (struct MediaType *)mtn->mtn_Node1.ln_Succ) {
            if (mtn->mtn_Header != NULL && mtn->mtn_Header->mth_BaseName != NULL &&
                Stricmp(mtn->mtn_Header->mth_BaseName, "directory") == 0) {
                break;
            }
        }
        if (mtn != NULL && mtn->mtn_Header != NULL &&
            Stricmp(mtn->mtn_Header->mth_BaseName, "directory") == 0) {
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            return mtn;
        }
        ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
        return NULL;
    }
    if (!NameFromLock(lock, nbuff, 510)) {
        ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
        return NULL;
    }
    path = nbuff;
    fh = Open(path, MODE_OLDFILE);
    if (fh == 0) {
        ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
        return NULL;
    }
    len = (WORD)mtl->mtl_Token->t_MaxLen;
    if (len < 64) {
        len = 64;
    }
    buffer = (UBYTE *)AllocVec(len + 1, MEMF_CLEAR);
    if (buffer == NULL) {
        Close(fh);
        ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
        return NULL;
    }
    len = (WORD)Read(fh, buffer, (LONG)len);
    if (len > 0) {
        Seek(fh, 0, OFFSET_BEGINNING);
        ctx.mthc_SysBase = SysBase;
        ctx.mthc_DOSBase = (struct Library *)DOSBase;
        ctx.mthc_IFFParseBase = IFFParseBase;
        ctx.mthc_UtilityBase = UtilityBase;
        ctx.mthc_Lock = lock;
        ctx.mthc_FIB = fib;
        ctx.mthc_FileHandle = fh;
        ctx.mthc_IFF = NULL;
        ctx.mthc_Buffer = (STRPTR)buffer;
        ctx.mthc_BufferLength = (ULONG)len;
        iff = AllocIFF();
        if (iff != NULL) {
            iff->iff_Stream = (ULONG)fh;
            InitIFFasDOS(iff);
            if (OpenIFF(iff, IFFF_READ) == 0) {
                ctx.mthc_IFF = iff;
                mtn = MTDescriptorSniff(mtl, &ctx, (STRPTR)buffer, len,
                    fib->fib_Size, fib->fib_FileName);
                CloseIFF(iff);
            }
            FreeIFF(iff);
        } else {
            mtn = MTDescriptorSniff(mtl, &ctx, (STRPTR)buffer, len,
                fib->fib_Size, fib->fib_FileName);
        }
    }
    FreeVec(buffer);
    Close(fh);
    ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
    return mtn;
}

struct MediaType *
MTObtainMediaTypeA(struct MediaTypesLib *mtl, ULONG type, APTR handle,
    struct TagItem *attrs)
{
    struct MediaType *mtn;
    struct FileInfoBlock *fib;
    STRPTR mime;

    mtn = NULL;
    if (mtl == NULL) {
        return NULL;
    }
    mime = (STRPTR)GetTagData(MTA_MIMEType, 0UL, attrs);
    if (mime != NULL) {
        mtn = MTMimeFind(mtl, mime);
        if (mtn != NULL) {
            MTRetainMediaType(mtl, mtn);
            return mtn;
        }
    }
    ObtainSemaphoreShared(&mtl->mtl_Token->t_Lock);
    switch (type) {
        case MTST_FILE:
            fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, TAG_DONE);
            if (fib != NULL) {
                mtn = MTExamineFile(mtl, (BPTR)handle, fib);
                FreeDosObject(DOS_FIB, fib);
            }
            break;
        case MTST_SNIFF:
            mtn = MTMimeFind(mtl, mime);
            if (mtn == NULL) {
                mtn = MTSniffFromBuffer(mtl, handle,
                    (ULONG)GetTagData(MTA_SniffLength, 0UL, attrs), attrs);
            }
            break;
        default:
            SetIoErr(ERROR_NOT_IMPLEMENTED);
            break;
    }
    if (mtn != NULL) {
        MTRetainMediaType(mtl, mtn);
    }
    ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
    if (IoErr() == ERROR_OBJECT_NOT_FOUND) {
        SetIoErr(MTERROR_COULDNT_OPEN);
    }
    return mtn;
}

/*
 * mtn_UseCnt is a read-modify-write shared by every task, so it is only
 * touched under the exclusive MT_MEDIATYPE_LIST lock (never under the
 * token lock held shared, which let two tasks lose an update).  Lock order:
 * the token lock may be held when this is taken, never the reverse.
 */
VOID
MTRetainMediaType(struct MediaTypesLib *mtl, struct MediaType *mt)
{
    if (mtl == NULL || mt == NULL) {
        return;
    }
    ObtainSemaphore(&mtl->mtl_Lock[MT_MEDIATYPE_LIST]);
    mt->mtn_UseCnt++;
    ReleaseSemaphore(&mtl->mtl_Lock[MT_MEDIATYPE_LIST]);
}

void
MTReleaseMediaType(struct MediaTypesLib *mtl, struct MediaType *mtn)
{
    if (mtl == NULL || mtn == NULL) {
        return;
    }
    ObtainSemaphore(&mtl->mtl_Lock[MT_MEDIATYPE_LIST]);
    if (mtn->mtn_UseCnt > 0) {
        mtn->mtn_UseCnt--;
    }
    ReleaseSemaphore(&mtl->mtl_Lock[MT_MEDIATYPE_LIST]);
}

struct MediaType *
MTExamineMT(struct MediaTypesLib *mtl, BPTR lock, struct FileInfoBlock *fib)
{
    struct MediaType *mtn;

    mtn = MTExamineFile(mtl, lock, fib);
    if (mtn != NULL) {
        MTRetainMediaType(mtl, mtn);
    }
    return mtn;
}
