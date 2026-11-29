/*
 * mt_dtprobe.c - classic datatypes.library basename probe.
 */

#include <exec/types.h>
#include <dos/dos.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/datatypes.h>

#include "mediadtype.h"

struct Library *DataTypesBase = NULL;

LONG
MTDtProbe(STRPTR path, struct MTDtResult *out)
{
    BPTR lock;
    struct DataType *dtn;
    struct DataTypeHeader *hdr;
    struct TagItem tags[2];
    STRPTR bn;
    LONG i;

    if (out == NULL || path == NULL) {
        return FALSE;
    }

    out->basename[0] = '\0';
    out->groupID = 0;
    out->known = FALSE;

    if (DataTypesBase == NULL) {
        DataTypesBase = OpenLibrary("datatypes.library", 39);
        if (DataTypesBase == NULL) {
            return FALSE;
        }
    }

    lock = Lock(path, ACCESS_READ);
    if (lock == NULL) {
        return FALSE;
    }

    tags[0].ti_Tag = TAG_DONE;
    dtn = ObtainDataTypeA(DTST_FILE, (APTR)lock, tags);
    if (dtn != NULL) {
        hdr = dtn->dtn_Header;
        if (hdr != NULL) {
            out->groupID = hdr->dth_GroupID;
            bn = hdr->dth_BaseName;
            if (bn != NULL) {
                for (i = 0; i < 63 && bn[i] != '\0'; i++) {
                    out->basename[i] = bn[i];
                }
                out->basename[i] = '\0';
                if (out->basename[0] != '\0') {
                    out->known = TRUE;
                }
            }
        }
        ReleaseDataType(dtn);
    }

    UnLock(lock);
    return out->known;
}

VOID
MTDtClose(void)
{
    if (DataTypesBase != NULL) {
        CloseLibrary(DataTypesBase);
        DataTypesBase = NULL;
    }
}
