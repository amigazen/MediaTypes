/*
 * mv_menu.c - File / View / Media menus for MediaView (gadtools).
 *
 * File   - Open, Save, Export, Quit
 * View   - zoom / rotate / flip, metadata inspector toggle
 * Media  - mediatype-specific (Fast Scale for scalable; About codec)
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/mediatypes.h>
#include <string.h>
#include <stdio.h>

#include <libraries/mtinterface.h>
#include "mediaview.h"

/* Menu command IDs (stored in NewMenu nm_UserData). */
#define MVID_OPEN           1
#define MVID_SAVE           2
#define MVID_EXPORT         3
#define MVID_QUIT           4

#define MVID_ZOOM_IN        10
#define MVID_ZOOM_OUT       11
#define MVID_ZOOM_ACTUAL    12
#define MVID_ZOOM_FIT       13
#define MVID_ROTATE_CCW     14
#define MVID_ROTATE_CW      15
#define MVID_FLIP_H         16
#define MVID_FLIP_V         17
#define MVID_META           18

#define MVID_FAST_SCALE     30
#define MVID_RERASTERIZE    31
#define MVID_ABOUT_MEDIA    32

extern struct Library *GadToolsBase;

static struct NewMenu mv_newmenu[] = {
    { NM_TITLE, (STRPTR)"File",             0, 0, 0, NULL },
    { NM_ITEM,  (STRPTR)"Open...",          (STRPTR)"O", 0, 0,
      (APTR)MVID_OPEN },
    { NM_ITEM,  NM_BARLABEL,                0, 0, 0, NULL },
    { NM_ITEM,  (STRPTR)"Save",             (STRPTR)"S", 0, 0,
      (APTR)MVID_SAVE },
    { NM_ITEM,  (STRPTR)"Export As...",     (STRPTR)"E", 0, 0,
      (APTR)MVID_EXPORT },
    { NM_ITEM,  NM_BARLABEL,                0, 0, 0, NULL },
    { NM_ITEM,  (STRPTR)"Quit",             (STRPTR)"Q", 0, 0,
      (APTR)MVID_QUIT },

    { NM_TITLE, (STRPTR)"View",             0, 0, 0, NULL },
    { NM_ITEM,  (STRPTR)"Zoom In",          (STRPTR)"=", 0, 0,
      (APTR)MVID_ZOOM_IN },
    { NM_ITEM,  (STRPTR)"Zoom Out",         (STRPTR)"-", 0, 0,
      (APTR)MVID_ZOOM_OUT },
    { NM_ITEM,  (STRPTR)"Actual Size",      (STRPTR)"0", 0, 0,
      (APTR)MVID_ZOOM_ACTUAL },
    { NM_ITEM,  (STRPTR)"Fit to Window",    (STRPTR)"F", 0, 0,
      (APTR)MVID_ZOOM_FIT },
    { NM_ITEM,  NM_BARLABEL,                0, 0, 0, NULL },
    { NM_ITEM,  (STRPTR)"Rotate Left",      (STRPTR)"[", 0, 0,
      (APTR)MVID_ROTATE_CCW },
    { NM_ITEM,  (STRPTR)"Rotate Right",     (STRPTR)"]", 0, 0,
      (APTR)MVID_ROTATE_CW },
    { NM_ITEM,  (STRPTR)"Flip Horizontal",  (STRPTR)"H", 0, 0,
      (APTR)MVID_FLIP_H },
    { NM_ITEM,  (STRPTR)"Flip Vertical",    (STRPTR)"V", 0, 0,
      (APTR)MVID_FLIP_V },
    { NM_ITEM,  NM_BARLABEL,                0, 0, 0, NULL },
    { NM_ITEM,  (STRPTR)"Metadata Inspector",(STRPTR)"M",
      CHECKIT | MENUTOGGLE, 0, (APTR)MVID_META },

    { NM_TITLE, (STRPTR)"Media",            0, 0, 0, NULL },
    { NM_ITEM,  (STRPTR)"Fast Scale",       (STRPTR)"X",
      CHECKIT | MENUTOGGLE, 0, (APTR)MVID_FAST_SCALE },
    { NM_ITEM,  (STRPTR)"Re-rasterize Now", 0, 0, 0,
      (APTR)MVID_RERASTERIZE },
    { NM_ITEM,  NM_BARLABEL,                0, 0, 0, NULL },
    { NM_ITEM,  (STRPTR)"About MediaType...", 0, 0, 0,
      (APTR)MVID_ABOUT_MEDIA },

    { NM_END,   NULL,                       0, 0, 0, NULL }
};

/*
 * Gadtools places client UserData immediately after the MenuItem struct.
 * Walk every item and apply enable / check state for the current document.
 */
static struct MenuItem *
mv_find_item(struct Menu *menus, ULONG id)
{
    struct Menu *m;
    struct MenuItem *it;
    ULONG uid;

    for (m = menus; m != NULL; m = m->NextMenu) {
        for (it = m->FirstItem; it != NULL; it = it->NextItem) {
            uid = (ULONG)GTMENUITEM_USERDATA(it);
            if (uid == id) {
                return it;
            }
        }
    }
    return NULL;
}

static VOID
mv_about_media(struct MVApp *app)
{
    struct EasyStruct es;
    struct MTEngineIface *eng;
    struct MTEngineInfo info;
    STRPTR name;
    STRPTR ver;
    STRPTR vendor;
    STRPTR lic;

    name = "unknown";
    ver = "";
    vendor = "";
    lic = "";
    eng = NULL;

    if (app != NULL && app->object != NULL && MediaTypesBase != NULL) {
        eng = (struct MTEngineIface *)GetMTInterfaceA(app->object,
            MTIID_ENGINE, NULL);
        if (eng != NULL && eng->meng_GetInfo != NULL) {
            memset(&info, 0, sizeof(info));
            if (eng->meng_GetInfo(eng, app->object, &info) == MTERROR_OK) {
                if (info.mengi_Name != NULL) {
                    name = info.mengi_Name;
                }
                if (info.mengi_Version != NULL) {
                    ver = info.mengi_Version;
                }
                if (info.mengi_Vendor != NULL) {
                    vendor = info.mengi_Vendor;
                }
                if (info.mengi_License != NULL) {
                    lic = info.mengi_License;
                }
            }
        }
    }

    sprintf((char *)app->lineBuf,
        "MIME: %s\nEngine: %s %s\nVendor: %s\nLicense: %s\n"
        "Size: %lu x %lu%s",
        app->mimeBuf[0] != '\0' ? (char *)app->mimeBuf : "(none)",
        name, ver, vendor, lic,
        app->imgW, app->imgH,
        app->scalable ? " (scalable)" : "");
    app->lineBuf[MV_LINE_MAX - 1] = '\0';

    es.es_StructSize = sizeof(struct EasyStruct);
    es.es_Flags = 0;
    es.es_Title = "About MediaType";
    es.es_TextFormat = "%s";
    es.es_GadgetFormat = "OK";
    EasyRequest(app->picWin, &es, NULL, app->lineBuf);
}

static VOID
mv_toggle_meta(struct MVApp *app)
{
    if (app == NULL) {
        return;
    }
    if (app->metaWin != NULL) {
        MVCloseMetaWindow(app);
    } else {
        if (MVOpenMetaWindow(app)) {
            MVPaintMeta(app);
        }
    }
    MVUpdateMenus(app);
}

static VOID
mv_rerasterize_now(struct MVApp *app)
{
    struct Window *w;
    LONG innerW;
    LONG innerH;
    LONG dw;
    LONG dh;
    ULONG iw;
    ULONG ih;

    if (app == NULL || !app->scalable || app->picWin == NULL) {
        return;
    }
    w = app->picWin;
    innerW = (LONG)w->Width - (LONG)w->BorderLeft - (LONG)w->BorderRight;
    innerH = (LONG)w->Height - (LONG)w->BorderTop - (LONG)w->BorderBottom;
    if (innerW < 1 || innerH < 1) {
        return;
    }
    iw = (app->nativeW != 0) ? app->nativeW : app->imgW;
    ih = (app->nativeH != 0) ? app->nativeH : app->imgH;
    if (iw == 0 || ih == 0) {
        return;
    }
    if (iw * (ULONG)innerH > ih * (ULONG)innerW) {
        dw = innerW;
        dh = (LONG)((ih * (ULONG)innerW) / iw);
    } else {
        dh = innerH;
        dw = (LONG)((iw * (ULONG)innerH) / ih);
    }
    if (dw < 1) {
        dw = 1;
    }
    if (dh < 1) {
        dh = 1;
    }
    if (MVRerasterize(app, dw, dh)) {
        MVSetPictureTitle(app);
        MVPaintPicture(app);
        MVRefreshMetaList(app);
        MVPaintMeta(app);
    }
}

VOID
MVHandleMenuPick(struct MVApp *app, UWORD code)
{
    struct MenuItem *item;
    ULONG id;

    if (app == NULL || app->menus == NULL) {
        return;
    }
    while (code != MENUNULL) {
        item = ItemAddress(app->menus, code);
        if (item == NULL) {
            break;
        }
        id = (ULONG)GTMENUITEM_USERDATA(item);
        switch (id) {
        case MVID_OPEN:
            {
                STRPTR p;

                p = MVAskFile(app);
                if (p != NULL) {
                    MVLoadFile(app, p);
                    FreeVec(p);
                    MVUpdateMenus(app);
                }
            }
            break;
        case MVID_SAVE:
            MVSaveNative(app);
            break;
        case MVID_EXPORT:
            MVExportAs(app);
            break;
        case MVID_QUIT:
            app->going = FALSE;
            break;
        case MVID_ZOOM_IN:
            MVZoomIn(app);
            break;
        case MVID_ZOOM_OUT:
            MVZoomOut(app);
            break;
        case MVID_ZOOM_ACTUAL:
            MVZoomActual(app);
            break;
        case MVID_ZOOM_FIT:
            MVZoomFit(app);
            break;
        case MVID_ROTATE_CCW:
            MVRotate(app, FALSE);
            break;
        case MVID_ROTATE_CW:
            MVRotate(app, TRUE);
            break;
        case MVID_FLIP_H:
            MVFlip(app, TRUE);
            break;
        case MVID_FLIP_V:
            MVFlip(app, FALSE);
            break;
        case MVID_META:
            mv_toggle_meta(app);
            break;
        case MVID_FAST_SCALE:
            MVToggleFastScale(app);
            MVUpdateMenus(app);
            break;
        case MVID_RERASTERIZE:
            mv_rerasterize_now(app);
            break;
        case MVID_ABOUT_MEDIA:
            mv_about_media(app);
            break;
        default:
            break;
        }
        code = item->NextSelect;
    }
}

VOID
MVUpdateMenus(struct MVApp *app)
{
    struct MenuItem *it;
    LONG hasDoc;
    LONG metaOpen;

    if (app == NULL || app->menus == NULL || app->picWin == NULL) {
        return;
    }

    ClearMenuStrip(app->picWin);

    hasDoc = (app->object != NULL && app->image != NULL) ? TRUE : FALSE;
    metaOpen = (app->metaWin != NULL) ? TRUE : FALSE;

    it = mv_find_item(app->menus, MVID_SAVE);
    if (it != NULL) {
        if (hasDoc) {
            it->Flags |= ITEMENABLED;
        } else {
            it->Flags &= ~ITEMENABLED;
        }
    }
    it = mv_find_item(app->menus, MVID_EXPORT);
    if (it != NULL) {
        if (hasDoc) {
            it->Flags |= ITEMENABLED;
        } else {
            it->Flags &= ~ITEMENABLED;
        }
    }

    it = mv_find_item(app->menus, MVID_META);
    if (it != NULL) {
        if (metaOpen) {
            it->Flags |= CHECKED;
        } else {
            it->Flags &= ~CHECKED;
        }
    }

    it = mv_find_item(app->menus, MVID_FAST_SCALE);
    if (it != NULL) {
        if (app->scalable) {
            it->Flags |= ITEMENABLED;
            if (app->fastScale) {
                it->Flags |= CHECKED;
            } else {
                it->Flags &= ~CHECKED;
            }
        } else {
            it->Flags &= ~(ITEMENABLED | CHECKED);
        }
    }

    it = mv_find_item(app->menus, MVID_RERASTERIZE);
    if (it != NULL) {
        if (app->scalable && hasDoc) {
            it->Flags |= ITEMENABLED;
        } else {
            it->Flags &= ~ITEMENABLED;
        }
    }

    it = mv_find_item(app->menus, MVID_ABOUT_MEDIA);
    if (it != NULL) {
        if (hasDoc) {
            it->Flags |= ITEMENABLED;
        } else {
            it->Flags &= ~ITEMENABLED;
        }
    }

    /* View transform items need a document. */
    {
        static const ULONG viewIds[] = {
            MVID_ZOOM_IN, MVID_ZOOM_OUT, MVID_ZOOM_ACTUAL, MVID_ZOOM_FIT,
            MVID_ROTATE_CCW, MVID_ROTATE_CW, MVID_FLIP_H, MVID_FLIP_V, 0
        };
        ULONG i;

        for (i = 0; viewIds[i] != 0; i++) {
            it = mv_find_item(app->menus, viewIds[i]);
            if (it != NULL) {
                if (hasDoc) {
                    it->Flags |= ITEMENABLED;
                } else {
                    it->Flags &= ~ITEMENABLED;
                }
            }
        }
    }

    ResetMenuStrip(app->picWin, app->menus);
}

LONG
MVCreateMenus(struct MVApp *app)
{
    struct NewMenu *nm;

    if (app == NULL || app->screen == NULL || GadToolsBase == NULL) {
        return FALSE;
    }
    if (app->menus != NULL) {
        return TRUE;
    }

    app->visInfo = GetVisualInfoA(app->screen, NULL);
    if (app->visInfo == NULL) {
        return FALSE;
    }

    /* CreateMenus mutates the NewMenu list; keep a working copy on heap
     * so we never rewrite a const/static table if we rebuild later. */
    nm = (struct NewMenu *)AllocVec(sizeof(mv_newmenu), MEMF_PUBLIC);
    if (nm == NULL) {
        FreeVisualInfo(app->visInfo);
        app->visInfo = NULL;
        return FALSE;
    }
    CopyMem(mv_newmenu, nm, sizeof(mv_newmenu));

    app->menus = CreateMenusA(nm, NULL);
    FreeVec(nm);
    if (app->menus == NULL) {
        FreeVisualInfo(app->visInfo);
        app->visInfo = NULL;
        return FALSE;
    }
    {
        struct TagItem layoutTags[2];

        layoutTags[0].ti_Tag = GTMN_NewLookMenus;
        layoutTags[0].ti_Data = TRUE;
        layoutTags[1].ti_Tag = TAG_END;
        layoutTags[1].ti_Data = 0;
        if (!LayoutMenusA(app->menus, app->visInfo, layoutTags)) {
            FreeMenus(app->menus);
            app->menus = NULL;
            FreeVisualInfo(app->visInfo);
            app->visInfo = NULL;
            return FALSE;
        }
    }
    return TRUE;
}

VOID
MVFreeMenus(struct MVApp *app)
{
    if (app == NULL) {
        return;
    }
    if (app->picWin != NULL && app->menus != NULL) {
        ClearMenuStrip(app->picWin);
    }
    if (app->menus != NULL) {
        FreeMenus(app->menus);
        app->menus = NULL;
    }
    if (app->visInfo != NULL) {
        FreeVisualInfo(app->visInfo);
        app->visInfo = NULL;
    }
}

LONG
MVAttachMenus(struct MVApp *app)
{
    if (app == NULL || app->picWin == NULL) {
        return FALSE;
    }
    if (app->menus == NULL) {
        if (!MVCreateMenus(app)) {
            return FALSE;
        }
    }
    if (SetMenuStrip(app->picWin, app->menus) == NULL) {
        return FALSE;
    }
    MVUpdateMenus(app);
    return TRUE;
}
