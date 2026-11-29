/*
 * mediadtype.h - MediaType CLI shared types.
 */

#ifndef MEDIADTYPE_H
#define MEDIADTYPE_H

#include <exec/types.h>
#include <dos/dos.h>
#include <intuition/classusr.h>
#include <libraries/mediatypes.h>

#define MTCLI_VERSTRING  "$VER: MediaType 51.3 (22.11.2026)"
#define MTCLI_SNIFF_MAX  8192UL
#define MTCLI_LINE_MAX   256
#define MTCLI_ID_MAX     8
#define MTCLI_VAL_MAX    200

/* Mode bits from ReadArgs */
#define MTMODE_MIME      (1L<<0)
#define MTMODE_DT        (1L<<1)
#define MTMODE_META      (1L<<2)
#define MTMODE_VERBOSE   (1L<<3)
#define MTMODE_QUIET     (1L<<4)

struct MTProbeResult
{
    STRPTR              path;
    ULONG               size;
    struct MediaType   *mt;          /* retained; caller ReleaseMediaType */
    STRPTR              mime;        /* points into MimeAlias or static */
    STRPTR              basename;
    STRPTR              name;
    ULONG               groupID;
    ULONG               interfaces;
    ULONG               flags;       /* mtn_Flags */
    LONG                known;       /* TRUE if MediaTypes identified */
};

struct MTDtResult
{
    UBYTE               basename[64];
    ULONG               groupID;
    LONG                known;
};

/* mt_probe.c */
LONG MTProbeIdentify(STRPTR path, struct MTProbeResult *out);
VOID MTProbeRelease(struct MTProbeResult *out);
Object *MTProbeOpenObject(STRPTR path);
LONG MTProbeExtractMeta(Object *o);
STRPTR MTProbePrimaryMime(struct MediaType *mt);

/* mt_dtprobe.c */
LONG MTDtProbe(STRPTR path, struct MTDtResult *out);
VOID MTDtClose(void);

/* mt_out.c */
VOID MTOutMime(STRPTR mime, ULONG modes);
VOID MTOutDt(STRPTR basename, ULONG modes);
VOID MTOutStructured(struct MTProbeResult *pr, Object *o, ULONG modes);
VOID MTOutError(ULONG modes, STRPTR msg);

#endif /* MEDIADTYPE_H */
