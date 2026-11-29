/*
 * review.c - ReView main: native Reaction window hosting mediatype.gadget.
 *
 * Usage:
 *   ReView FILE
 *   ReView                 ; ASL requester
 *   (Workbench: drop a file on the icon)
 *
 * Keys (when the window is active):
 *   +/= zoom in   - zoom out   0 actual   1/f fit
 *   o open        q quit
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <intuition/screens.h>
#include <graphics/gfxbase.h>
#include <libraries/asl.h>
#include <workbench/startup.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <classes/window.h>
#include <gadgets/layout.h>
#include <gadgets/button.h>
#include <gadgets/mediatype.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/asl.h>
#include <proto/window.h>
#include <proto/layout.h>
#include <proto/button.h>
#include <proto/mediatypegadget.h>
#include <stdarg.h>
#include <string.h>
#include <stdio.h>

#include "review.h"

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *UtilityBase;
struct Library *AslBase;
struct Library *WindowBase;
struct Library *LayoutBase;
struct Library *ButtonBase;
struct Library *MediaTypeGadgetBase;

/* DOSBase / SysBase come from LIB:c.o */

static const char *rv_template = "FILE,PUBSCREEN/K";
static const char verstag[] = RV_VERSTRING;

VOID
RVDebug(struct RVApp *app, STRPTR fmt, ...)
{
    va_list ap;
    UBYTE *buf;
    static UBYTE s_dbg[RV_LINE_MAX];

    if (fmt == NULL) {
        return;
    }
    if (app != NULL) {
        buf = app->dbgBuf;
    } else {
        buf = s_dbg;
    }
    va_start(ap, fmt);
    vsprintf((char *)buf, (char *)fmt, ap);
    va_end(ap);
    buf[RV_LINE_MAX - 1] = '\0';
    Printf("%s\n", buf);
    Flush(Output());
}

LONG
RVOpenLibs(void)
{
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
    UtilityBase = OpenLibrary("utility.library", 37);
    AslBase = OpenLibrary("asl.library", 37);
    WindowBase = OpenLibrary("window.class", 0);
    LayoutBase = OpenLibrary("gadgets/layout.gadget", 0);
    ButtonBase = OpenLibrary("gadgets/button.gadget", 0);
    MediaTypeGadgetBase = OpenLibrary("gadgets/mediatype.gadget", 51);

    if (IntuitionBase == NULL || GfxBase == NULL || UtilityBase == NULL ||
        WindowBase == NULL || LayoutBase == NULL || ButtonBase == NULL ||
        MediaTypeGadgetBase == NULL) {
        RVDebug(NULL, "ReView: failed to open required libraries/classes");
        return FALSE;
    }
    return TRUE;
}

VOID
RVCloseLibs(void)
{
    if (MediaTypeGadgetBase != NULL) {
        CloseLibrary(MediaTypeGadgetBase);
        MediaTypeGadgetBase = NULL;
    }
    if (ButtonBase != NULL) {
        CloseLibrary(ButtonBase);
        ButtonBase = NULL;
    }
    if (LayoutBase != NULL) {
        CloseLibrary(LayoutBase);
        LayoutBase = NULL;
    }
    if (WindowBase != NULL) {
        CloseLibrary(WindowBase);
        WindowBase = NULL;
    }
    if (AslBase != NULL) {
        CloseLibrary(AslBase);
        AslBase = NULL;
    }
    if (UtilityBase != NULL) {
        CloseLibrary(UtilityBase);
        UtilityBase = NULL;
    }
    if (GfxBase != NULL) {
        CloseLibrary((struct Library *)GfxBase);
        GfxBase = NULL;
    }
    if (IntuitionBase != NULL) {
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = NULL;
    }
}

VOID
RVSetTitle(struct RVApp *app)
{
    ULONG w;
    ULONG h;
    ULONG mode;
    ULONG pct;

    if (app == NULL || app->windowObj == NULL) {
        return;
    }
    w = 0;
    h = 0;
    mode = MTGZM_FIT;
    pct = 100;
    if (app->viewGad != NULL) {
        GetAttr(MTGADGET_Width, (Object *)app->viewGad, &w);
        GetAttr(MTGADGET_Height, (Object *)app->viewGad, &h);
        GetAttr(MTGADGET_ZoomMode, (Object *)app->viewGad, &mode);
        GetAttr(MTGADGET_ZoomPct, (Object *)app->viewGad, &pct);
    }

    if (app->path[0] != '\0') {
        if (mode == (ULONG)MTGZM_FIT) {
            sprintf((char *)app->title, "%s - %lux%lu (fit)",
                app->path, w, h);
        } else if (mode == (ULONG)MTGZM_ACTUAL) {
            sprintf((char *)app->title, "%s - %lux%lu (100%%)",
                app->path, w, h);
        } else {
            sprintf((char *)app->title, "%s - %lux%lu (%lu%%)",
                app->path, w, h, pct);
        }
    } else {
        strcpy((char *)app->title, RV_NAME);
    }
    app->title[RV_TITLE_MAX - 1] = '\0';
    SetAttrs(app->windowObj, WA_Title, app->title, TAG_END);
}

LONG
RVLoadFile(struct RVApp *app, STRPTR path)
{
    struct Screen *scr;

    if (app == NULL || app->viewGad == NULL || path == NULL || path[0] == '\0') {
        return FALSE;
    }

    strncpy((char *)app->path, (char *)path, RV_PATH_MAX - 1);
    app->path[RV_PATH_MAX - 1] = '\0';

    scr = NULL;
    if (app->window != NULL) {
        scr = app->window->WScreen;
    }

    RVDebug(app, "loading %s", app->path);
    SetGadgetAttrs(app->viewGad, app->window, NULL,
        MTGADGET_Screen, scr,
        MTGADGET_SourceFile, app->path,
        MTGADGET_ZoomMode, MTGZM_FIT,
        TAG_END);

    RVSetTitle(app);
    return TRUE;
}

VOID
RVAskOpen(struct RVApp *app)
{
    struct FileRequester *fr;
    UBYTE name[RV_PATH_MAX];

    if (app == NULL || AslBase == NULL) {
        return;
    }
    fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_TitleText, (ULONG)"Open media",
        ASLFR_DoPatterns, TRUE,
        ASLFR_InitialDrawer, (ULONG)"",
        TAG_END);
    if (fr == NULL) {
        return;
    }
    if (AslRequest(fr, NULL)) {
        name[0] = '\0';
        if (fr->fr_Drawer != NULL && fr->fr_Drawer[0] != '\0') {
            strncpy((char *)name, (char *)fr->fr_Drawer, RV_PATH_MAX - 2);
            name[RV_PATH_MAX - 2] = '\0';
            AddPart(name, fr->fr_File, RV_PATH_MAX);
        } else if (fr->fr_File != NULL) {
            strncpy((char *)name, (char *)fr->fr_File, RV_PATH_MAX - 1);
            name[RV_PATH_MAX - 1] = '\0';
        }
        if (name[0] != '\0') {
            RVLoadFile(app, name);
        }
    }
    FreeAslRequest(fr);
}

LONG
RVBuildWindow(struct RVApp *app)
{
    Object *view;

    if (app == NULL) {
        return FALSE;
    }

    app->appPort = CreateMsgPort();
    if (app->appPort == NULL) {
        return FALSE;
    }

    view = NULL;
    app->windowObj = WindowObject,
        WA_ScreenTitle, RV_NAME,
        WA_Title, RV_NAME,
        WA_Activate, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_CloseGadget, TRUE,
        WA_SizeGadget, TRUE,
        WA_InnerWidth, 480,
        WA_InnerHeight, 360,
        WA_MinWidth, 320,
        WA_MinHeight, 240,
        WA_MaxWidth, -1,
        WA_MaxHeight, -1,
        WA_IDCMP, IDCMP_VANILLAKEY | IDCMP_NEWSIZE,
        WINDOW_IconifyGadget, TRUE,
        WINDOW_IconTitle, RV_NAME,
        WINDOW_AppPort, app->appPort,
        WINDOW_Position, WPOS_CENTERMOUSE,
        WINDOW_ParentGroup, VLayoutObject,
            LAYOUT_SpaceOuter, TRUE,
            LAYOUT_DeferLayout, TRUE,

            LAYOUT_AddChild, view = MediaTypeGadgetObject,
                GA_ID, GID_VIEW,
                GA_RelVerify, TRUE,
                MTGADGET_MinWidth, 200,
                MTGADGET_MinHeight, 150,
            MediaTypeGadgetEnd,
            CHILD_WeightedHeight, 100,

            LAYOUT_AddChild, HLayoutObject,
                LAYOUT_EvenSize, TRUE,

                LAYOUT_AddChild, ButtonObject,
                    GA_ID, GID_OPEN,
                    GA_RelVerify, TRUE,
                    GA_Text, "_Open",
                ButtonEnd,

                LAYOUT_AddChild, ButtonObject,
                    GA_ID, GID_FIT,
                    GA_RelVerify, TRUE,
                    GA_Text, "_Fit",
                ButtonEnd,

                LAYOUT_AddChild, ButtonObject,
                    GA_ID, GID_ACTUAL,
                    GA_RelVerify, TRUE,
                    GA_Text, "_1:1",
                ButtonEnd,

                LAYOUT_AddChild, ButtonObject,
                    GA_ID, GID_ZOOMIN,
                    GA_RelVerify, TRUE,
                    GA_Text, "+",
                ButtonEnd,

                LAYOUT_AddChild, ButtonObject,
                    GA_ID, GID_ZOOMOUT,
                    GA_RelVerify, TRUE,
                    GA_Text, "-",
                ButtonEnd,

                LAYOUT_AddChild, ButtonObject,
                    GA_ID, GID_QUIT,
                    GA_RelVerify, TRUE,
                    GA_Text, "_Quit",
                ButtonEnd,
            LayoutEnd,
            CHILD_WeightedHeight, 0,

        End,
    EndWindow;

    if (app->windowObj == NULL) {
        DeleteMsgPort(app->appPort);
        app->appPort = NULL;
        return FALSE;
    }

    app->viewGad = (struct Gadget *)view;
    return TRUE;
}

VOID
RVDisposeWindow(struct RVApp *app)
{
    if (app == NULL) {
        return;
    }
    if (app->windowObj != NULL) {
        DisposeObject(app->windowObj);
        app->windowObj = NULL;
    }
    app->window = NULL;
    app->viewGad = NULL;
    if (app->appPort != NULL) {
        DeleteMsgPort(app->appPort);
        app->appPort = NULL;
    }
}

static VOID
rv_do_zoom(struct RVApp *app, ULONG method)
{
    if (app == NULL || app->viewGad == NULL || app->window == NULL) {
        return;
    }
    DoGadgetMethod(app->viewGad, app->window, NULL, method, NULL);
    RVSetTitle(app);
}

static VOID
rv_handle_gadget(struct RVApp *app, ULONG gid, LONG *done)
{
    switch (gid) {
    case GID_OPEN:
        RVAskOpen(app);
        break;
    case GID_FIT:
        rv_do_zoom(app, MTGM_FIT);
        break;
    case GID_ACTUAL:
        rv_do_zoom(app, MTGM_ACTUAL);
        break;
    case GID_ZOOMIN:
        rv_do_zoom(app, MTGM_ZOOMIN);
        break;
    case GID_ZOOMOUT:
        rv_do_zoom(app, MTGM_ZOOMOUT);
        break;
    case GID_QUIT:
        *done = TRUE;
        break;
    default:
        break;
    }
}

static VOID
rv_handle_key(struct RVApp *app, UWORD code, LONG *done)
{
    switch (code) {
    case 'q':
    case 'Q':
    case 27:
        *done = TRUE;
        break;
    case 'o':
    case 'O':
        RVAskOpen(app);
        break;
    case '+':
    case '=':
        rv_do_zoom(app, MTGM_ZOOMIN);
        break;
    case '-':
    case '_':
        rv_do_zoom(app, MTGM_ZOOMOUT);
        break;
    case '0':
        rv_do_zoom(app, MTGM_ACTUAL);
        break;
    case '1':
    case 'f':
    case 'F':
        rv_do_zoom(app, MTGM_FIT);
        break;
    default:
        break;
    }
}

VOID
RVEventLoop(struct RVApp *app)
{
    ULONG signal;
    ULONG appSig;
    ULONG wait;
    ULONG result;
    UWORD code;
    LONG done;

    if (app == NULL || app->windowObj == NULL) {
        return;
    }

    if (app->window == NULL) {
        app->window = (struct Window *)RA_OpenWindow(app->windowObj);
    }
    if (app->window == NULL) {
        RVDebug(app, "RA_OpenWindow failed");
        return;
    }

    GetAttr(WINDOW_SigMask, app->windowObj, &signal);
    appSig = 1UL << app->appPort->mp_SigBit;
    done = FALSE;
    app->going = TRUE;

    while (!done && app->going) {
        wait = Wait(signal | appSig | SIGBREAKF_CTRL_C);
        if (wait & SIGBREAKF_CTRL_C) {
            done = TRUE;
            break;
        }

        while ((result = RA_HandleInput(app->windowObj, &code)) != WMHI_LASTMSG) {
            switch (result & WMHI_CLASSMASK) {
            case WMHI_CLOSEWINDOW:
                done = TRUE;
                break;

            case WMHI_GADGETUP:
                rv_handle_gadget(app, result & WMHI_GADGETMASK, &done);
                break;

            case WMHI_VANILLAKEY:
                rv_handle_key(app, code, &done);
                break;

            case WMHI_NEWSIZE:
                RVSetTitle(app);
                break;

            case WMHI_ICONIFY:
                RA_Iconify(app->windowObj);
                app->window = NULL;
                break;

            case WMHI_UNICONIFY:
                app->window = (struct Window *)RA_OpenWindow(app->windowObj);
                if (app->window != NULL) {
                    GetAttr(WINDOW_SigMask, app->windowObj, &signal);
                } else {
                    done = TRUE;
                }
                break;

            default:
                break;
            }
        }
    }
}

static LONG
rv_from_wb(struct RVApp *app, struct WBStartup *wb)
{
    struct WBArg *arg;
    BPTR old;

    if (wb == NULL || wb->sm_NumArgs < 2) {
        return FALSE;
    }
    arg = &wb->sm_ArgList[1];
    if (arg->wa_Lock == 0 || arg->wa_Name == NULL) {
        return FALSE;
    }
    old = CurrentDir(arg->wa_Lock);
    NameFromLock(arg->wa_Lock, app->path, RV_PATH_MAX);
    AddPart(app->path, arg->wa_Name, RV_PATH_MAX);
    CurrentDir(old);
    return TRUE;
}

int
main(int argc, char **argv)
{
    struct RVApp app;
    struct RDArgs *rdargs;
    LONG args[2];
    LONG haveFile;
    struct WBStartup *wb;

    memset(&app, 0, sizeof(app));
    haveFile = FALSE;
    (void)verstag;

    if (!RVOpenLibs()) {
        RVCloseLibs();
        return RETURN_FAIL;
    }

    if (!RVBuildWindow(&app)) {
        RVDebug(NULL, "ReView: window object failed");
        RVCloseLibs();
        return RETURN_FAIL;
    }

    if (argc == 0) {
        wb = (struct WBStartup *)argv;
        if (rv_from_wb(&app, wb)) {
            haveFile = TRUE;
        }
    } else {
        args[0] = 0;
        args[1] = 0;
        rdargs = ReadArgs((STRPTR)rv_template, args, NULL);
        if (rdargs != NULL) {
            if (args[0] != 0) {
                strncpy((char *)app.path, (char *)args[0], RV_PATH_MAX - 1);
                app.path[RV_PATH_MAX - 1] = '\0';
                haveFile = TRUE;
            }
            FreeArgs(rdargs);
        }
    }

    app.window = (struct Window *)RA_OpenWindow(app.windowObj);
    if (app.window == NULL) {
        RVDebug(&app, "RA_OpenWindow failed");
        RVDisposeWindow(&app);
        RVCloseLibs();
        return RETURN_FAIL;
    }

    if (haveFile) {
        RVLoadFile(&app, app.path);
    } else {
        RVAskOpen(&app);
    }

    RVEventLoop(&app);

    RVDisposeWindow(&app);
    RVCloseLibs();
    return RETURN_OK;
}
