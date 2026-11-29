/*
 * mt_buffer.c - MTBuffer create / retain / release / grant (V51).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/tasks.h>
#include <proto/exec.h>
#include <proto/utility.h>

#include <mediatypes/mt_internal.h>

struct MTBuffer *
MTCreateBufferA(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    struct MTBuffer *buf;
    struct TagItem *tstate;
    struct TagItem *tag;
    ULONG length;
    APTR data;
    struct Hook *hook;
    APTR userdata;
    ULONG memflags;
    LONG writable;
    LONG clear;
    ULONG flags;

    length = 0;
    data = NULL;
    hook = NULL;
    userdata = NULL;
    memflags = MEMF_PUBLIC | MEMF_CLEAR;
    writable = FALSE;
    clear = TRUE;
    flags = 0;

    if (mtl == NULL) {
        return NULL;
    }

    tstate = attrs;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        switch (tag->ti_Tag) {
        case MTBA_Length:
            length = tag->ti_Data;
            break;
        case MTBA_Data:
            data = (APTR)tag->ti_Data;
            break;
        case MTBA_ReleaseHook:
            hook = (struct Hook *)tag->ti_Data;
            break;
        case MTBA_UserData:
            userdata = (APTR)tag->ti_Data;
            break;
        case MTBA_MemFlags:
            memflags = tag->ti_Data;
            break;
        case MTBA_Writable:
            writable = tag->ti_Data ? TRUE : FALSE;
            break;
        case MTBA_Clear:
            clear = tag->ti_Data ? TRUE : FALSE;
            break;
        default:
            break;
        }
    }

    buf = (struct MTBuffer *)MTPoolAlloc(mtl, sizeof(struct MTBuffer), MEMF_PUBLIC | MEMF_CLEAR);
    if (buf == NULL) {
        return NULL;
    }

    buf->mtb_Magic = MTBF_MAGIC;
    buf->mtb_RefCount = 1;
    buf->mtb_Owner = FindTask(NULL);
    buf->mtb_ReleaseHook = hook;
    buf->mtb_UserData = userdata;
    buf->mtb_Pool = mtl->mtl_Pool;

    if (data != NULL) {
        /* Zero-copy wrap of caller memory. */
        if (length == 0) {
            MTPoolFreeVec(mtl, buf);
            return NULL;
        }
        buf->mtb_Data = data;
        buf->mtb_Length = length;
        flags = MTBF_WRAPPED;
        if (!writable) {
            flags |= MTBF_IMMUTABLE;
            buf->mtb_Writer = NULL;
        } else {
            buf->mtb_Writer = buf->mtb_Owner;
        }
    } else {
        if (length == 0) {
            MTPoolFreeVec(mtl, buf);
            return NULL;
        }
        if (!clear) {
            memflags &= ~MEMF_CLEAR;
        }
        buf->mtb_Data = MTPoolAlloc(mtl, length, memflags);
        if (buf->mtb_Data == NULL) {
            MTPoolFreeVec(mtl, buf);
            return NULL;
        }
        buf->mtb_Length = length;
        flags = MTBF_POOLED;
        if (memflags & MEMF_CHIP) {
            flags |= MTBF_CHIP;
        } else {
            flags |= MTBF_FAST;
        }
        if (!writable) {
            flags |= MTBF_IMMUTABLE;
            buf->mtb_Writer = NULL;
        } else {
            buf->mtb_Writer = buf->mtb_Owner;
        }
    }

    buf->mtb_Flags = flags;
    return buf;
}

VOID
MTRetainBuffer(struct MediaTypesLib *mtl, struct MTBuffer *buf)
{
    if (buf == NULL || buf->mtb_Magic != MTBF_MAGIC) {
        return;
    }
    ObtainSemaphore(&mtl->mtl_Lock[MT_BUFFER_LOCK]);
    buf->mtb_RefCount++;
    ReleaseSemaphore(&mtl->mtl_Lock[MT_BUFFER_LOCK]);
}

VOID
MTReleaseBuffer(struct MediaTypesLib *mtl, struct MTBuffer *buf)
{
    LONG refs;
    struct Hook *hook;
    APTR userdata;
    APTR data;
    ULONG flags;
    ULONG length;

    if (buf == NULL || buf->mtb_Magic != MTBF_MAGIC) {
        return;
    }

    ObtainSemaphore(&mtl->mtl_Lock[MT_BUFFER_LOCK]);
    buf->mtb_RefCount--;
    refs = buf->mtb_RefCount;
    ReleaseSemaphore(&mtl->mtl_Lock[MT_BUFFER_LOCK]);

    if (refs > 0) {
        return;
    }

    /* Last reference — only the logical owner should reach ref 0 after
     * releasing their hold; enforce magic clear against double-free. */
    hook = buf->mtb_ReleaseHook;
    userdata = buf->mtb_UserData;
    data = buf->mtb_Data;
    flags = buf->mtb_Flags;
    length = buf->mtb_Length;
    buf->mtb_Magic = 0;
    buf->mtb_Data = NULL;

    if (flags & MTBF_WRAPPED) {
        if (hook != NULL) {
            CallHookPkt(hook, buf, userdata);
        }
    } else if ((flags & MTBF_POOLED) && data != NULL) {
        MTPoolFreeVec(mtl, data);
    }

    (void)length;
    MTPoolFreeVec(mtl, buf);
}

LONG
MTGrantBuffer(struct MediaTypesLib *mtl, struct MTBuffer *buf, struct Task *dest)
{
    struct Task *self;

    if (mtl == NULL || buf == NULL || dest == NULL || buf->mtb_Magic != MTBF_MAGIC) {
        return FALSE;
    }

    self = FindTask(NULL);
    ObtainSemaphore(&mtl->mtl_Lock[MT_BUFFER_LOCK]);
    if (buf->mtb_Owner != self) {
        ReleaseSemaphore(&mtl->mtl_Lock[MT_BUFFER_LOCK]);
        MTSetLastError(mtl, MTERROR_OWNERSHIP, 0, NULL);
        return FALSE;
    }
    /* Prefer exclusive grant (ref==1). Immutable shared buffers keep refs
     * but still transfer Owner for free responsibility. */
    buf->mtb_Flags |= MTBF_GRANTED;
    buf->mtb_Owner = dest;
    if (buf->mtb_Writer == self) {
        buf->mtb_Writer = dest;
    }
    buf->mtb_Flags &= ~MTBF_GRANTED;
    ReleaseSemaphore(&mtl->mtl_Lock[MT_BUFFER_LOCK]);
    return TRUE;
}
