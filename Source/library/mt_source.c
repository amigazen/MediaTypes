/*
 * mt_source.c - MTSource file/memory/stream with Peek/Consume/Wait (V51).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/alib.h>

#include <mediatypes/mt_internal.h>

static void
mt_source_signal(struct MTSource *src)
{
    if (src->mts_SignalTask != NULL && src->mts_SignalMask != 0) {
        Signal(src->mts_SignalTask, src->mts_SignalMask);
    }
}

static void
mt_source_advance_cur(struct MediaTypesLib *mtl, struct MTSource *src)
{
    struct MTBuffer *buf;
    struct MinNode *succ;

    while (src->mts_CurBuf != NULL) {
        buf = src->mts_CurBuf;
        if (src->mts_CurOff < buf->mtb_Length) {
            return;
        }
        succ = buf->mtb_Node.mln_Succ;
        if (succ == NULL || succ->mln_Succ == NULL) {
            src->mts_CurBuf = NULL;
        } else {
            src->mts_CurBuf = (struct MTBuffer *)succ;
        }
        src->mts_CurOff = 0;
        Remove((struct Node *)&buf->mtb_Node);
        MTReleaseBuffer(mtl, buf);
    }
}

struct MTSource *
MTCreateSourceA(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    struct MTSource *src;
    struct TagItem *tstate;
    struct TagItem *tag;
    BPTR lock;
    BPTR fh;
    APTR memory;
    ULONG length;
    LONG stream;
    struct Hook *hook;
    struct MTSource *parent;
    ULONG suboff;
    ULONG sublen;
    ULONG totalsize;
    struct Task *sigtask;
    ULONG sigbit;

    lock = 0;
    fh = 0;
    memory = NULL;
    length = 0;
    stream = FALSE;
    hook = NULL;
    parent = NULL;
    suboff = 0;
    sublen = 0;
    totalsize = 0;
    sigtask = NULL;
    sigbit = 0;

    if (mtl == NULL) {
        return NULL;
    }

    tstate = attrs;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        switch (tag->ti_Tag) {
        case MTSA_FileLock:
            lock = (BPTR)tag->ti_Data;
            break;
        case MTSA_FileHandle:
            fh = (BPTR)tag->ti_Data;
            break;
        case MTSA_Memory:
            memory = (APTR)tag->ti_Data;
            break;
        case MTSA_Length:
            length = tag->ti_Data;
            break;
        case MTSA_Stream:
            stream = tag->ti_Data ? TRUE : FALSE;
            break;
        case MTSA_Hook:
            hook = (struct Hook *)tag->ti_Data;
            break;
        case MTSA_ParentSource:
            parent = (struct MTSource *)tag->ti_Data;
            break;
        case MTSA_SubOffset:
            suboff = tag->ti_Data;
            break;
        case MTSA_SubLength:
            sublen = tag->ti_Data;
            break;
        case MTSA_TotalSize:
            totalsize = tag->ti_Data;
            break;
        case MTSA_SignalTask:
            sigtask = (struct Task *)tag->ti_Data;
            break;
        case MTSA_SignalBit:
            sigbit = tag->ti_Data;
            break;
        default:
            break;
        }
    }

    src = (struct MTSource *)MTPoolAlloc(mtl, sizeof(struct MTSource),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (src == NULL) {
        return NULL;
    }

    InitSemaphore(&src->mts_Lock);
    NewList((struct List *)&src->mts_Buffers);
    src->mts_TotalSize = totalsize;
    src->mts_SignalTask = sigtask;
    if (sigbit < 32) {
        src->mts_SignalMask = 1UL << sigbit;
    }

    if (parent != NULL) {
        src->mts_Flags = MTSF_SUBSTREAM;
        src->mts_Parent = parent;
        src->mts_SubOff = suboff;
        src->mts_SubLen = sublen;
        src->mts_TotalSize = sublen;
    } else if (memory != NULL && length > 0) {
        src->mts_Flags = MTSF_MEMORY;
        src->mts_MemBase = memory;
        src->mts_MemLen = length;
        src->mts_MemPos = 0;
        src->mts_Avail = length;
        src->mts_TotalSize = length;
    } else if (fh != 0 || lock != 0) {
        src->mts_Flags = MTSF_FILE;
        if (fh != 0) {
            src->mts_File = fh;
            src->mts_OwnFile = FALSE;
        } else {
            UBYTE path[256];
            BPTR dlock;

            dlock = DupLock(lock);
            if (dlock == 0 || NameFromLock(dlock, path, sizeof(path)) == 0) {
                if (dlock) {
                    UnLock(dlock);
                }
                MTPoolFreeVec(mtl, src);
                return NULL;
            }
            UnLock(dlock);
            src->mts_File = Open(path, MODE_OLDFILE);
            if (src->mts_File == 0) {
                MTPoolFreeVec(mtl, src);
                return NULL;
            }
            src->mts_OwnFile = TRUE;
        }
    } else if (hook != NULL) {
        src->mts_Flags = MTSF_HOOK;
        src->mts_Hook = hook;
    } else {
        /* Default: empty push stream for progressive network feeds. */
        src->mts_Flags = MTSF_STREAM;
        stream = TRUE;
    }

    if (stream) {
        src->mts_Flags |= MTSF_STREAM;
    }

    return src;
}

VOID
MTDisposeSource(struct MediaTypesLib *mtl, struct MTSource *src)
{
    struct MTBuffer *buf;
    struct MTBuffer *next;

    if (src == NULL) {
        return;
    }

    ObtainSemaphore(&src->mts_Lock);
    src->mts_Flags |= MTSF_ABORT;

    buf = (struct MTBuffer *)src->mts_Buffers.mlh_Head;
    while (buf != NULL && buf->mtb_Node.mln_Succ != NULL) {
        next = (struct MTBuffer *)buf->mtb_Node.mln_Succ;
        Remove((struct Node *)&buf->mtb_Node);
        MTReleaseBuffer(mtl, buf);
        buf = next;
    }
    src->mts_CurBuf = NULL;

    if (src->mts_Coalesce != NULL) {
        MTPoolFreeVec(mtl, src->mts_Coalesce);
        src->mts_Coalesce = NULL;
    }
    if (src->mts_OwnFile && src->mts_File != 0) {
        Close(src->mts_File);
        src->mts_File = 0;
    }
    ReleaseSemaphore(&src->mts_Lock);
    MTPoolFreeVec(mtl, src);
}

LONG
MTPushBuffer(struct MediaTypesLib *mtl, struct MTSource *src,
    struct MTBuffer *buf, ULONG flags)
{
    if (mtl == NULL || src == NULL || buf == NULL || buf->mtb_Magic != MTBF_MAGIC) {
        return MTERROR_PARAM_INVALID;
    }

    ObtainSemaphore(&src->mts_Lock);
    if (src->mts_Flags & (MTSF_ABORT | MTSF_ERROR)) {
        ReleaseSemaphore(&src->mts_Lock);
        return MTERROR_ABORTED;
    }

    MTRetainBuffer(mtl, buf);
    AddTail((struct List *)&src->mts_Buffers, (struct Node *)&buf->mtb_Node);
    if (src->mts_CurBuf == NULL) {
        src->mts_CurBuf = buf;
        src->mts_CurOff = 0;
    }
    src->mts_Avail += buf->mtb_Length;

    if (flags & MTPF_EOF) {
        src->mts_Flags |= MTSF_EOF;
    }
    if (flags & MTPF_ABORT) {
        src->mts_Flags |= MTSF_ABORT;
    }

    ReleaseSemaphore(&src->mts_Lock);
    mt_source_signal(src);
    return MTERROR_OK;
}

APTR
MTPeekSource(struct MediaTypesLib *mtl, struct MTSource *src, ULONG *avail)
{
    APTR ptr;
    ULONG n;

    ptr = NULL;
    n = 0;

    if (src == NULL) {
        if (avail) {
            *avail = 0;
        }
        return NULL;
    }

    ObtainSemaphore(&src->mts_Lock);

    if (src->mts_Flags & MTSF_MEMORY) {
        if (src->mts_MemPos < src->mts_MemLen) {
            ptr = (APTR)((UBYTE *)src->mts_MemBase + src->mts_MemPos);
            n = src->mts_MemLen - src->mts_MemPos;
        }
    } else if (src->mts_Flags & MTSF_FILE) {
        /* File sources: read a puddle into coalesce buffer on demand. */
        if (src->mts_Coalesce == NULL) {
            src->mts_CoalesceSize = 4096;
            src->mts_Coalesce = MTPoolAlloc(mtl, src->mts_CoalesceSize, MEMF_PUBLIC);
        }
        if (src->mts_Coalesce != NULL && !(src->mts_Flags & MTSF_EOF)) {
            if (src->mts_CurOff == 0 || src->mts_Avail == 0) {
                LONG got;

                got = Read(src->mts_File, src->mts_Coalesce, src->mts_CoalesceSize);
                if (got <= 0) {
                    src->mts_Flags |= MTSF_EOF;
                    n = 0;
                    ptr = NULL;
                } else {
                    src->mts_Avail = (ULONG)got;
                    src->mts_CurOff = 0;
                    ptr = src->mts_Coalesce;
                    n = (ULONG)got;
                }
            } else {
                ptr = (APTR)((UBYTE *)src->mts_Coalesce + src->mts_CurOff);
                n = src->mts_Avail - src->mts_CurOff;
            }
        }
    } else {
        /* Stream / buffer chain */
        mt_source_advance_cur(mtl, src);
        if (src->mts_CurBuf != NULL) {
            ptr = (APTR)((UBYTE *)src->mts_CurBuf->mtb_Data + src->mts_CurOff);
            n = src->mts_CurBuf->mtb_Length - src->mts_CurOff;
        }
    }

    ReleaseSemaphore(&src->mts_Lock);
    if (avail) {
        *avail = n;
    }
    (void)mtl;
    return ptr;
}

VOID
MTConsumeSource(struct MediaTypesLib *mtl, struct MTSource *src, ULONG n)
{
    if (src == NULL || n == 0) {
        return;
    }

    ObtainSemaphore(&src->mts_Lock);

    if (src->mts_Flags & MTSF_MEMORY) {
        if (n > src->mts_MemLen - src->mts_MemPos) {
            n = src->mts_MemLen - src->mts_MemPos;
        }
        src->mts_MemPos += n;
        src->mts_Consumed += n;
        if (src->mts_MemPos >= src->mts_MemLen) {
            src->mts_Flags |= MTSF_EOF;
        }
    } else if (src->mts_Flags & MTSF_FILE) {
        src->mts_CurOff += n;
        src->mts_Consumed += n;
        if (src->mts_CurOff >= src->mts_Avail) {
            src->mts_CurOff = 0;
            src->mts_Avail = 0;
        }
    } else {
        while (n > 0 && src->mts_CurBuf != NULL) {
            ULONG left;

            left = src->mts_CurBuf->mtb_Length - src->mts_CurOff;
            if (n < left) {
                src->mts_CurOff += n;
                src->mts_Consumed += n;
                if (src->mts_Avail >= n) {
                    src->mts_Avail -= n;
                } else {
                    src->mts_Avail = 0;
                }
                n = 0;
            } else {
                n -= left;
                src->mts_Consumed += left;
                if (src->mts_Avail >= left) {
                    src->mts_Avail -= left;
                } else {
                    src->mts_Avail = 0;
                }
                src->mts_CurOff = src->mts_CurBuf->mtb_Length;
                mt_source_advance_cur(mtl, src);
            }
        }
    }

    ReleaseSemaphore(&src->mts_Lock);
}

LONG
MTWaitSource(struct MediaTypesLib *mtl, struct MTSource *src, ULONG need, ULONG flags)
{
    ULONG avail;
    LONG loops;

    if (src == NULL) {
        return MTERROR_PARAM_INVALID;
    }

    loops = 0;
    for (;;) {
        MTPeekSource(mtl, src, &avail);
        if (avail >= need) {
            return (LONG)avail;
        }

        ObtainSemaphore(&src->mts_Lock);
        if (src->mts_Flags & MTSF_ABORT) {
            ReleaseSemaphore(&src->mts_Lock);
            return MTERROR_ABORTED;
        }
        if (src->mts_Flags & MTSF_ERROR) {
            ReleaseSemaphore(&src->mts_Lock);
            return src->mts_Error ? src->mts_Error : MTERROR_INVALID_DATA;
        }
        if (src->mts_Flags & MTSF_EOF) {
            ReleaseSemaphore(&src->mts_Lock);
            return (LONG)avail; /* may be 0 */
        }
        /* Memory/file sources do not block for more data. */
        if (!(src->mts_Flags & MTSF_STREAM) || !(flags & MTWAIT_CAN_BLOCK)) {
            ReleaseSemaphore(&src->mts_Lock);
            return (LONG)avail;
        }
        ReleaseSemaphore(&src->mts_Lock);

        /* Cooperative wait — worker yields until pusher Signals. */
        if (src->mts_SignalMask != 0) {
            Wait(src->mts_SignalMask | SIGBREAKF_CTRL_C);
        } else {
            Delay(1);
        }
        loops++;
        if (loops > 100000) {
            return MTERROR_NOT_ENOUGH_DATA;
        }
    }
}
