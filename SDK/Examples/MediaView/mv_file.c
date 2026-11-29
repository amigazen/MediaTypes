/*
 * mv_file.c - ASL file requester and Workbench arg path helpers.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <libraries/asl.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/asl.h>
#include <string.h>

#include "mediaview.h"

extern struct Library *AslBase;

static STRPTR
mv_asl_build_path(struct FileRequester *fr)
{
    STRPTR result;

    result = AllocVec(256, MEMF_PUBLIC | MEMF_CLEAR);
    if (result == NULL || fr == NULL) {
        return result;
    }
    strcpy((char *)result, (char *)fr->fr_Drawer);
    if (result[0] != '\0' &&
        result[strlen((char *)result) - 1] != ':' &&
        result[strlen((char *)result) - 1] != '/') {
        strcat((char *)result, "/");
    }
    strcat((char *)result, (char *)fr->fr_File);
    return result;
}

STRPTR
MVAskFile(struct MVApp *app)
{
    struct FileRequester *fr;
    STRPTR result;

    (void)app;
    result = NULL;
    if (AslBase == NULL) {
        return NULL;
    }
    /*
     * Pattern covers every known MediaTypes codec extension plus common
     * picture.datatype formats (pictdt).  Clear the gadget to `#?` for all.
     */
    fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_TitleText, (ULONG)"Open media file",
        ASLFR_DoPatterns, TRUE,
        ASLFR_InitialPattern, (ULONG)
            "#?.(png|jpg|jpeg|jpe|gif|webp|svg|ilbm|iff|bmp|pcx|tga|ham|"
            "PNG|JPG|JPEG|GIF|WEBP|SVG|ILBM|IFF|BMP|PCX|TGA|HAM)",
        TAG_END);
    if (fr == NULL) {
        return NULL;
    }
    if (AslRequest(fr, NULL)) {
        result = mv_asl_build_path(fr);
    }
    FreeAslRequest(fr);
    return result;
}

STRPTR
MVAskSaveFile(struct MVApp *app, STRPTR title, STRPTR pattern,
    STRPTR initialFile)
{
    struct FileRequester *fr;
    STRPTR result;

    (void)app;
    result = NULL;
    if (AslBase == NULL) {
        return NULL;
    }
    if (title == NULL) {
        title = "Save media file";
    }
    if (pattern == NULL) {
        pattern = "#?.(png|jpg|jpeg)";
    }
    fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_TitleText, (ULONG)title,
        ASLFR_DoSaveMode, TRUE,
        ASLFR_DoPatterns, TRUE,
        ASLFR_InitialPattern, (ULONG)pattern,
        ASLFR_InitialFile, (ULONG)(initialFile ? initialFile : (STRPTR)""),
        TAG_END);
    if (fr == NULL) {
        return NULL;
    }
    if (AslRequest(fr, NULL)) {
        result = mv_asl_build_path(fr);
    }
    FreeAslRequest(fr);
    return result;
}

LONG
MVPathFromWB(struct MVApp *app, struct WBStartup *wb)
{
    struct WBArg *wa;
    BPTR oldcd;
    LONG ok;

    ok = FALSE;
    if (wb == NULL || wb->sm_NumArgs < 2) {
        return FALSE;
    }
    wa = &wb->sm_ArgList[1];
    if (wa->wa_Lock == 0) {
        return FALSE;
    }
    oldcd = CurrentDir(wa->wa_Lock);
    if (wa->wa_Name != NULL && wa->wa_Name[0] != '\0') {
        strncpy((char *)app->path, (char *)wa->wa_Name, sizeof(app->path) - 1);
        app->path[sizeof(app->path) - 1] = '\0';
        ok = TRUE;
    }
    CurrentDir(oldcd);
    /*
     * Prefer a full path via NameFromLock on a lock of the file so
     * NewMTObject can Lock() it again after we leave the WB directory.
     */
    if (ok) {
        BPTR flock;

        flock = Lock(app->path, ACCESS_READ);
        if (flock != 0) {
            if (NameFromLock(flock, app->nameBuf, sizeof(app->nameBuf))) {
                strncpy((char *)app->path, (char *)app->nameBuf,
                    sizeof(app->path) - 1);
                app->path[sizeof(app->path) - 1] = '\0';
            }
            UnLock(flock);
        } else {
            /* Build drawer+name from the WB arg lock. */
            if (NameFromLock(wa->wa_Lock, app->nameBuf,
                sizeof(app->nameBuf))) {
                strncpy((char *)app->path, (char *)app->nameBuf,
                    sizeof(app->path) - 1);
                app->path[sizeof(app->path) - 1] = '\0';
                if (app->path[0] != '\0' &&
                    app->path[strlen((char *)app->path) - 1] != ':' &&
                    app->path[strlen((char *)app->path) - 1] != '/') {
                    strcat((char *)app->path, "/");
                }
                if (wa->wa_Name != NULL) {
                    strncat((char *)app->path, (char *)wa->wa_Name,
                        sizeof(app->path) - strlen((char *)app->path) - 1);
                }
            }
        }
    }
    return ok;
}
