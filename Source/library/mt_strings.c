/*
 * mt_strings.c - GetMTString catalog strings.
 */

#include <exec/types.h>
#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>

static STRPTR MTStrings[] = {
    "Unknown media type",
    "Could not open media",
    "Could not save media",
    "Not ready",
    "Aborted",
    "Ownership error",
    NULL
};

STRPTR
MTGetString(struct MediaTypesLib *mtl, ULONG id)
{
    (void)mtl;
    if (id < 6) {
        return MTStrings[id];
    }
    return (STRPTR)"";
}
