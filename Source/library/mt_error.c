/*
 * mt_error.c - last-error reporting for mediatypes.library.
 */

#include <exec/types.h>
#include <proto/exec.h>

#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>

void
MTSetLastError(struct MediaTypesLib *mtl, LONG code, LONG sub, STRPTR str)
{
    if (mtl == NULL) {
        return;
    }
    mtl->mtl_LastError.mei_Code = code;
    mtl->mtl_LastError.mei_SubCode = sub;
    mtl->mtl_LastError.mei_String = str;
}

LONG
MTGetLastErrorInfo(struct MediaTypesLib *mtl, struct MTErrorInfo *info)
{
    if (mtl == NULL || info == NULL) {
        return 0;
    }
    info->mei_Code = mtl->mtl_LastError.mei_Code;
    info->mei_SubCode = mtl->mtl_LastError.mei_SubCode;
    info->mei_String = mtl->mtl_LastError.mei_String;
    return 1;
}
