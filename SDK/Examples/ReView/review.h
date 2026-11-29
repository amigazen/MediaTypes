/*
 * review.h - ReView: Reaction MediaView using mediatype.gadget.
 */

#ifndef REVIEW_H
#define REVIEW_H

#include <exec/types.h>
#include <exec/libraries.h>
#include <intuition/intuition.h>
#include <intuition/classusr.h>
#include <libraries/asl.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>

#define RV_NAME       "ReView"
#define RV_VERSTRING  "$VER: ReView 51.0 (14.11.2026)"

#define RV_TITLE_MAX  280
#define RV_PATH_MAX   256
#define RV_LINE_MAX   256

enum
{
    GID_ROOT = 0,
    GID_VIEW,
    GID_OPEN,
    GID_FIT,
    GID_ACTUAL,
    GID_ZOOMIN,
    GID_ZOOMOUT,
    GID_QUIT,
    GID_LAST
};

enum
{
    OID_MAIN = 0,
    OID_LAST
};

struct RVApp
{
    Object         *windowObj;
    struct Window  *window;
    struct Gadget  *viewGad;
    struct MsgPort *appPort;

    UBYTE           path[RV_PATH_MAX];
    UBYTE           title[RV_TITLE_MAX];
    UBYTE           dbgBuf[RV_LINE_MAX];
    LONG            going;
};

LONG RVOpenLibs(void);
VOID RVCloseLibs(void);
LONG RVBuildWindow(struct RVApp *app);
VOID RVDisposeWindow(struct RVApp *app);
LONG RVLoadFile(struct RVApp *app, STRPTR path);
VOID RVAskOpen(struct RVApp *app);
VOID RVEventLoop(struct RVApp *app);
VOID RVDebug(struct RVApp *app, STRPTR fmt, ...);
VOID RVSetTitle(struct RVApp *app);

#endif /* REVIEW_H */
