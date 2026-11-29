/*
 * mt_amiga.h - Pure-C helpers only where OS 3.2 has no native twin.
 *
 * Prefer system APIs at the call site (see doc/LIBC_TO_AMIGA.md):
 *   memcpy  → CopyMem / CopyMemQuick
 *   memset  → MEMF_CLEAR at AllocMem/AllocVec; BltClear for large Chip;
 *             otherwise a local CPU fill (no SetMem in NDK 3.2 exec)
 *   strncpy → utility.library/Strncpy (V47)
 *   strncat → utility.library/Strncat (V47)
 *   sprintf → utility.library/VSNPrintf (V47 libcall; avoid SNPrintf
 *             tagcall — needs __SASC_60 and often fails as an undefined
 *             linker symbol).  Pass a RawDoFmt-style APTR arg array.
 *   strcasecmp → utility.library/Stricmp
 *   strncasecmp → utility.library/Strnicmp
 *
 * The routines below are marked Pure C in that mapping (no exec/utility
 * LVO).  Keep them small; do not re-wrap CopyMem/Strncpy here.
 * Vendored trees (jpeglib, pnglib, zlib, webplib) keep their own libc.
 */

#ifndef MEDIATYPES_MT_AMIGA_H
#define MEDIATYPES_MT_AMIGA_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef PROTO_EXEC_H
#include <proto/exec.h>
#endif

/* memmove — CopyMem must not be used on overlapping regions. */
static VOID
MT_MemMove(APTR dest, CONST_APTR source, ULONG size)
{
    UBYTE *d;
    CONST UBYTE *s;

    d = (UBYTE *)dest;
    s = (CONST UBYTE *)source;
    if (d == s || size == 0) {
        return;
    }
    if (d < s) {
        while (size > 0) {
            *d++ = *s++;
            size--;
        }
    } else {
        d += size;
        s += size;
        while (size > 0) {
            *--d = *--s;
            size--;
        }
    }
}

/* memcmp — no OS twin. */
static LONG
MT_MemCmp(CONST_APTR a, CONST_APTR b, ULONG n)
{
    CONST UBYTE *p;
    CONST UBYTE *q;

    p = (CONST UBYTE *)a;
    q = (CONST UBYTE *)b;
    while (n > 0) {
        if (*p != *q) {
            return (LONG)*p - (LONG)*q;
        }
        p++;
        q++;
        n--;
    }
    return 0;
}

/* strlen — no OS twin. */
static ULONG
MT_StrLen(CONST_STRPTR s)
{
    CONST_STRPTR p;

    if (s == NULL) {
        return 0;
    }
    p = s;
    while (*p != '\0') {
        p++;
    }
    return (ULONG)(p - s);
}

/* strcmp — no OS twin (use Stricmp for case-insensitive). */
static LONG
MT_StrCmp(CONST_STRPTR a, CONST_STRPTR b)
{
    if (a == NULL) {
        return (b == NULL || *b == '\0') ? 0 : -1;
    }
    if (b == NULL) {
        return 1;
    }
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (LONG)(UBYTE)*a - (LONG)(UBYTE)*b;
}

/* strncmp — exact; use Strnicmp for case-insensitive. */
static LONG
MT_StrNCmp(CONST_STRPTR a, CONST_STRPTR b, ULONG n)
{
    if (n == 0) {
        return 0;
    }
    if (a == NULL) {
        return (b == NULL || *b == '\0') ? 0 : -1;
    }
    if (b == NULL) {
        return 1;
    }
    while (n > 0 && *a != '\0' && *a == *b) {
        a++;
        b++;
        n--;
    }
    if (n == 0) {
        return 0;
    }
    return (LONG)(UBYTE)*a - (LONG)(UBYTE)*b;
}

/*
 * memset(ptr, 0, n) for existing blocks.  Prefer MEMF_CLEAR on allocate.
 * No SetMem in NDK 3.2 exec; BltClear only for Chip/blitter-visible RAM.
 */
static VOID
MT_Clear(APTR dest, ULONG size)
{
    ULONG *lp;
    UBYTE *bp;
    ULONG nlong;

    if (dest == NULL || size == 0) {
        return;
    }
    bp = (UBYTE *)dest;
    /* Align to longword when possible (CPU longword fill per mapping doc). */
    while (size > 0 && (((ULONG)bp) & 3) != 0) {
        *bp++ = 0;
        size--;
    }
    lp = (ULONG *)bp;
    nlong = size >> 2;
    while (nlong > 0) {
        *lp++ = 0;
        nlong--;
    }
    bp = (UBYTE *)lp;
    size &= 3;
    while (size > 0) {
        *bp++ = 0;
        size--;
    }
}

/* memset with a non-zero byte (e.g. white fill). */
static VOID
MT_Set(APTR dest, ULONG size, UBYTE val)
{
    UBYTE *p;
    ULONG pat;
    ULONG *lp;
    ULONG nlong;

    if (dest == NULL || size == 0) {
        return;
    }
    if (val == 0) {
        MT_Clear(dest, size);
        return;
    }
    p = (UBYTE *)dest;
    while (size > 0 && (((ULONG)p) & 3) != 0) {
        *p++ = val;
        size--;
    }
    pat = (ULONG)val;
    pat |= pat << 8;
    pat |= pat << 16;
    lp = (ULONG *)p;
    nlong = size >> 2;
    while (nlong > 0) {
        *lp++ = pat;
        nlong--;
    }
    p = (UBYTE *)lp;
    size &= 3;
    while (size > 0) {
        *p++ = val;
        size--;
    }
}

#endif /* MEDIATYPES_MT_AMIGA_H */
