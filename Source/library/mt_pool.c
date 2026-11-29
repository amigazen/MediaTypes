/*
 * mt_pool.c - Exec memory pool for mediatypes (V51).
 *
 * Each pooled block stores its size in a header so FreePooled can be
 * called correctly (AmigaOS requires memSize). Replaces V50 AllocMem
 * grow-by-copy.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>

#include <mediatypes/mt_internal.h>

struct MTPoolHdr
{
    ULONG mph_Size;     /* total bytes including this header */
};

LONG
MTPoolInit(struct MediaTypesLib *mtl)
{
    if (mtl == NULL) {
        return FALSE;
    }
    if (mtl->mtl_Pool != NULL) {
        return TRUE;
    }
    mtl->mtl_Pool = CreatePool(MEMF_PUBLIC | MEMF_CLEAR, MT_POOL_PUDDLE, MT_POOL_THRESH);
    return (mtl->mtl_Pool != NULL) ? TRUE : FALSE;
}

void
MTPoolFree(struct MediaTypesLib *mtl)
{
    if (mtl == NULL || mtl->mtl_Pool == NULL) {
        return;
    }
    DeletePool(mtl->mtl_Pool);
    mtl->mtl_Pool = NULL;
}

APTR
MTPoolAlloc(struct MediaTypesLib *mtl, ULONG size, ULONG flags)
{
    struct MTPoolHdr *hdr;
    ULONG total;

    if (mtl == NULL || size == 0) {
        return NULL;
    }
    if (mtl->mtl_Pool == NULL) {
        if (!MTPoolInit(mtl)) {
            total = size + sizeof(struct MTPoolHdr);
            hdr = (struct MTPoolHdr *)AllocMem(total,
                flags ? flags : (MEMF_PUBLIC | MEMF_CLEAR));
            if (hdr == NULL) {
                return NULL;
            }
            hdr->mph_Size = total | 0x80000000UL;
            return (APTR)(hdr + 1);
        }
    }

    /* Chip RAM cannot come from the PUBLIC pool — use AllocMem. */
    if (flags & MEMF_CHIP) {
        total = size + sizeof(struct MTPoolHdr);
        hdr = (struct MTPoolHdr *)AllocMem(total, flags | MEMF_CLEAR);
        if (hdr == NULL) {
            return NULL;
        }
        /* High bit marks AllocMem so FreePooled is never used on it. */
        hdr->mph_Size = total | 0x80000000UL;
        return (APTR)(hdr + 1);
    }

    total = size + sizeof(struct MTPoolHdr);
    hdr = (struct MTPoolHdr *)AllocPooled(mtl->mtl_Pool, total);
    if (hdr == NULL) {
        return NULL;
    }
    hdr->mph_Size = total;
    return (APTR)(hdr + 1);
}

void
MTPoolFreeVec(struct MediaTypesLib *mtl, APTR mem)
{
    struct MTPoolHdr *hdr;

    if (mem == NULL) {
        return;
    }
    hdr = ((struct MTPoolHdr *)mem) - 1;
    if (mtl != NULL && mtl->mtl_Pool != NULL) {
        /* Try FreePooled first; if the block was AllocMem (Chip), FreePooled
         * would be wrong. Chip blocks are allocated with MEMF_CHIP and we
         * detect via a side channel: store 0 in mph_Size high nibble? Simpler:
         * always FreeMem for Chip-sized flag — callers pass through
         * MTBuffer which tracks MTBF_CHIP. For pool API, attempt:
         * if CreatePool exists, non-chip went to pool. Chip used AllocMem.
         * We stash MEMF_CHIP by ORing 0x80000000 into mph_Size. */
        if (hdr->mph_Size & 0x80000000UL) {
            FreeMem(hdr, hdr->mph_Size & ~0x80000000UL);
            return;
        }
        FreePooled(mtl->mtl_Pool, hdr, hdr->mph_Size);
        return;
    }
    FreeMem(hdr, hdr->mph_Size & ~0x80000000UL);
}
