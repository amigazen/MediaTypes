/*
 * MediaType.c - CLI identify tool for mediatypes.library / datatypes.library.
 *
 * ReadArgs: FILE/A/M,MIME/S,DT=DATATYPE/S,META/S,VERBOSE/S,QUIET/S
 * Mode priority: MIME > DT > structured (META adds metadata dump).
 */

#include <exec/types.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <intuition/classusr.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/mediatypes.h>
#include <libraries/mediatypes.h>
#include <libraries/metadataclass.h>

#include "mediadtype.h"

/* DOSBase comes from LIB:c.o — do not define or OpenLibrary it here. */
struct Library *MediaTypesBase = NULL;
struct Library *UtilityBase = NULL;

static const char g_ver[] = MTCLI_VERSTRING;

#define TEMPLATE "FILE/A/M,MIME/S,DT=DATATYPE/S,META/S,VERBOSE/S,QUIET/S"

enum
{
    ARG_FILE = 0,
    ARG_MIME,
    ARG_DT,
    ARG_META,
    ARG_VERBOSE,
    ARG_QUIET,
    ARG_COUNT
};

static ULONG
mt_modes_from_args(LONG *args)
{
    ULONG modes;

    modes = 0;
    if (args[ARG_MIME]) {
        modes |= MTMODE_MIME;
    }
    if (args[ARG_DT]) {
        modes |= MTMODE_DT;
    }
    if (args[ARG_META]) {
        modes |= MTMODE_META;
    }
    if (args[ARG_VERBOSE]) {
        modes |= MTMODE_VERBOSE;
    }
    if (args[ARG_QUIET]) {
        modes |= MTMODE_QUIET;
    }
    return modes;
}

static VOID
mt_clear_args(LONG *args)
{
    LONG i;

    for (i = 0; i < ARG_COUNT; i++) {
        args[i] = 0;
    }
}

static LONG
mt_process_one(STRPTR path, ULONG modes, LONG *anyWarn)
{
    struct MTProbeResult pr;
    struct MTDtResult dt;
    Object *obj;
    LONG ok;

    if (path == NULL || path[0] == '\0') {
        *anyWarn = TRUE;
        return RETURN_WARN;
    }

    /* MIME mode: cheap MediaTypes identify only. */
    if ((modes & MTMODE_MIME) != 0) {
        ok = MTProbeIdentify(path, &pr);
        if (!ok) {
            MTOutMime(NULL, modes);
            MTOutError(modes, "MediaType: unknown type");
            *anyWarn = TRUE;
            MTProbeRelease(&pr);
            return RETURN_WARN;
        }
        MTOutMime(pr.mime, modes);
        MTProbeRelease(&pr);
        return RETURN_OK;
    }

    /* DT mode: classic datatypes.library basename. */
    if ((modes & MTMODE_DT) != 0) {
        ok = MTDtProbe(path, &dt);
        if (!ok) {
            MTOutDt(NULL, modes);
            MTOutError(modes, "MediaType: datatypes miss");
            *anyWarn = TRUE;
            return RETURN_WARN;
        }
        MTOutDt((STRPTR)dt.basename, modes);
        return RETURN_OK;
    }

    /* Structured (+ optional META / VERBOSE). */
    ok = MTProbeIdentify(path, &pr);
    obj = NULL;
    if ((modes & MTMODE_META) != 0) {
        obj = MTProbeOpenObject(path);
        if (obj != NULL) {
            /* Embedded scan (no pixel decode) before ListMTMetadata. */
            MTProbeExtractMeta(obj);
        }
    }

    if (!ok && obj == NULL) {
        MTOutStructured(&pr, NULL, modes);
        MTOutError(modes, "MediaType: unknown type");
        *anyWarn = TRUE;
        MTProbeRelease(&pr);
        return RETURN_WARN;
    }

    MTOutStructured(&pr, obj, modes);

    if (obj != NULL) {
        DisposeMTObject(obj);
    }
    MTProbeRelease(&pr);

    if (!ok) {
        *anyWarn = TRUE;
        return RETURN_WARN;
    }
    return RETURN_OK;
}

int
main(int argc, char **argv)
{
    struct RDArgs *rdargs;
    LONG args[ARG_COUNT];
    STRPTR *files;
    ULONG modes;
    LONG anyWarn;
    LONG rc;
    LONG i;
    UBYTE errBuf[80];

    (void)argc;
    (void)argv;
    (void)g_ver;

    mt_clear_args(args);
    rdargs = ReadArgs(TEMPLATE, args, NULL);
    if (rdargs == NULL) {
        Fault(IoErr(), NULL, (STRPTR)errBuf, sizeof(errBuf));
        Printf("MediaType: %s\n", errBuf);
        Printf("Usage: MediaType FILE/A/M[,MIME/S][,DT=DATATYPE/S]"
            "[,META/S][,VERBOSE/S][,QUIET/S]\n");
        return RETURN_FAIL;
    }

    modes = mt_modes_from_args(args);

    /* VSNPrintf / Strncpy (mt_out) need utility.library V47 (OS 3.2). */
    UtilityBase = OpenLibrary("utility.library", 47);
    if (UtilityBase == NULL) {
        Printf("MediaType: cannot open utility.library V47+\n");
        FreeArgs(rdargs);
        return RETURN_FAIL;
    }

    /*
     * Pure DT mode uses only datatypes.library.
     * MIME and structured modes need mediatypes.library.
     */
    if (!((modes & MTMODE_DT) != 0 && (modes & MTMODE_MIME) == 0)) {
        MediaTypesBase = OpenLibrary(MEDIATYPESNAME, MEDIATYPES_VERSION);
        if (MediaTypesBase == NULL) {
            Printf("MediaType: cannot open mediatypes.library\n");
            CloseLibrary(UtilityBase);
            UtilityBase = NULL;
            FreeArgs(rdargs);
            return RETURN_FAIL;
        }
    }

    files = (STRPTR *)args[ARG_FILE];
    anyWarn = FALSE;
    rc = RETURN_OK;

    if (files == NULL) {
        rc = RETURN_FAIL;
    } else {
        for (i = 0; files[i] != NULL; i++) {
            if (i > 0 && (modes & (MTMODE_MIME | MTMODE_DT)) == 0) {
                Printf("\n");
            }
            if (mt_process_one(files[i], modes, &anyWarn) == RETURN_FAIL) {
                rc = RETURN_FAIL;
                break;
            }
        }
    }

    if (rc == RETURN_OK && anyWarn) {
        rc = RETURN_WARN;
    }

    MTDtClose();
    if (MediaTypesBase != NULL) {
        CloseLibrary(MediaTypesBase);
        MediaTypesBase = NULL;
    }
    if (UtilityBase != NULL) {
        CloseLibrary(UtilityBase);
        UtilityBase = NULL;
    }
    FreeArgs(rdargs);
    return (int)rc;
}
