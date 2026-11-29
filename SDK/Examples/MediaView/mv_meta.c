/*
 * mv_meta.c - metadata inspector window.
 *
 * Shows synthetic file/image info plus any ListMTMetadata entries.
 * All format buffers live in MVApp (never stack).
 */

#include <exec/types.h>
#include <exec/lists.h>
#include <intuition/intuition.h>
#include <graphics/gfx.h>
#include <graphics/text.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/mediatypes.h>
#include <libraries/capabilityclass.h>
#include <string.h>
#include <stdio.h>

#include "mediaview.h"

static CONST_STRPTR
mv_pixfmt_name(ULONG fmt)
{
    switch (fmt) {
    case MTPF_CLUT8:  return "CLUT8";
    case MTPF_GRAY8:  return "GRAY8";
    case MTPF_GRAY16: return "GRAY16";
    case MTPF_RGB15:  return "RGB15";
    case MTPF_RGB16:  return "RGB16";
    case MTPF_RGB24:  return "RGB24";
    case MTPF_RGBA32: return "RGBA32";
    case MTPF_ARGB32: return "ARGB32";
    case MTPF_BITMAP: return "BITMAP";
    case MTPF_MASK1:  return "MASK1";
    default:          return "unknown";
    }
}

static VOID
mv_add_info(struct MVApp *app, CONST_STRPTR line)
{
    if (app == NULL || line == NULL || app->infoCount >= MV_INFO_MAX) {
        return;
    }
    strncpy((char *)app->infoLine[app->infoCount], (char *)line,
        sizeof(app->infoLine[0]) - 1);
    app->infoLine[app->infoCount][sizeof(app->infoLine[0]) - 1] = '\0';
    app->infoCount++;
}

static CONST_STRPTR
mv_method_name(ULONG id)
{
    switch (id) {
    case MTM_FRAMEBOX:         return "FrameBox";
    case MTM_PROCLAYOUT:       return "ProcLayout";
    case MTM_ASYNCLAYOUT:      return "AsyncLayout";
    case MTM_SELECT:           return "Select";
    case MTM_CLEARSELECTED:    return "ClearSelected";
    case MTM_COPY:             return "Copy";
    case MTM_PRINT:            return "Print";
    case MTM_ABORTPRINT:       return "AbortPrint";
    case MTM_GOTO:             return "Goto";
    case MTM_TRIGGER:          return "Trigger";
    case MTM_OBTAINDRAWINFO:   return "ObtainDrawInfo";
    case MTM_DRAW:             return "Draw";
    case MTM_RELEASEDRAWINFO:  return "ReleaseDrawInfo";
    case MTM_WRITE:            return "Write/Encode";
    case MTM_PUSHDATA:         return "PushData";
    case MTM_FLUSHDATA:        return "FlushData";
    case MTM_ABORTLOAD:        return "AbortLoad";
    case MTM_OBTAINDECODER:    return "ObtainDecoder";
    case MTM_RELEASEDECODER:   return "ReleaseDecoder";
    case MTM_GETINTERFACE:     return "GetInterface";
    case MTM_GETMETADATA:      return "GetMetadata";
    case MTM_SETMETADATA:      return "SetMetadata";
    case MTM_LISTMETADATA:     return "ListMetadata";
    case MTM_EXTRACTMETADATA:  return "ExtractMetadata";
    default:                   return NULL;
    }
}

static VOID
mv_add_method_id(struct MVApp *app, ULONG id)
{
    CONST_STRPTR name;

    name = mv_method_name(id);
    if (name != NULL) {
        sprintf((char *)app->lineBuf, "  Method: %s", name);
    } else {
        sprintf((char *)app->lineBuf, "  Method: 0x%08lx", id);
    }
    app->lineBuf[MV_LINE_MAX - 1] = '\0';
    mv_add_info(app, app->lineBuf);
}

static VOID
mv_add_method_list(struct MVApp *app, CONST ULONG *methods)
{
    LONG i;

    if (methods == NULL) {
        return;
    }
    for (i = 0; methods[i] != 0; i++) {
        mv_add_method_id(app, methods[i]);
        if (app->infoCount >= MV_INFO_MAX) {
            return;
        }
    }
}

static LONG
mv_lib_has_ifaces(void)
{
    if (MediaTypesBase == NULL) {
        return FALSE;
    }
    if (MediaTypesBase->lib_Version > 51) {
        return TRUE;
    }
    if (MediaTypesBase->lib_Version == 51 &&
        MediaTypesBase->lib_Revision >= 1) {
        return TRUE;
    }
    return FALSE;
}

/*
 * List domains, runtime interfaces, and BOOPSI/MTCA methods the object
 * (and its MediaType) advertise — decode, encode, metadata, draw, etc.
 */
static VOID
mv_build_capabilities(struct MVApp *app)
{
    ULONG ifbits;
    struct MediaType *mt;
    struct Node *n;
    struct Node *fn;
    struct MTCapability *cap;
    struct MTWriteCapability *wf;
    struct MTPictureIface *pic;
    struct MTDecoderAccessIface *dec;
    struct MTMetadataIface *meta;
    struct MTEngineIface *eng;
    struct MTInterface *iface;
    ULONG *methods;
    CONST_STRPTR kind;

    if (app == NULL || app->object == NULL || MediaTypesBase == NULL) {
        return;
    }

    mv_add_info(app, "--- capabilities ---");

    ifbits = 0;
    GetMTAttrs(app->object, MTA_SupportedInterfaces, &ifbits, TAG_END);
    if (ifbits != 0) {
        app->lineBuf[0] = '\0';
        strcpy((char *)app->lineBuf, "Domains:");
        if (ifbits & MTI_IDENTITY) {
            strcat((char *)app->lineBuf, " Identity");
        }
        if (ifbits & MTI_SOURCE) {
            strcat((char *)app->lineBuf, " Source");
        }
        if (ifbits & MTI_METADATA) {
            strcat((char *)app->lineBuf, " Metadata");
        }
        if (ifbits & MTI_PRESENTATION) {
            strcat((char *)app->lineBuf, " Presentation");
        }
        if (ifbits & MTI_DOCUMENT) {
            strcat((char *)app->lineBuf, " Document");
        }
        if (ifbits & MTI_TIMELINE) {
            strcat((char *)app->lineBuf, " Timeline");
        }
        if (ifbits & MTI_CONTAINER) {
            strcat((char *)app->lineBuf, " Container");
        }
        if (ifbits & MTI_FILTER) {
            strcat((char *)app->lineBuf, " Filter");
        }
        app->lineBuf[MV_LINE_MAX - 1] = '\0';
        mv_add_info(app, app->lineBuf);
    }

    /* Runtime interfaces → high-level operations + their BOOPSI methods. */
    if (mv_lib_has_ifaces()) {
        pic = (struct MTPictureIface *)GetMTInterfaceA(app->object,
            MTIID_PICTURE, NULL);
        if (pic != NULL) {
            kind = (pic->mpic_If.mif_Flags & MIFF_NATIVE) ? "native" : "adapter";
            sprintf((char *)app->lineBuf, "Interface: picture (%s)", kind);
            app->lineBuf[MV_LINE_MAX - 1] = '\0';
            mv_add_info(app, app->lineBuf);
            if (pic->mpic_Decode != NULL) {
                mv_add_info(app, "  Op: Decode");
            }
            if (pic->mpic_GetInfo != NULL) {
                mv_add_info(app, "  Op: GetInfo");
            }
            if (pic->mpic_ObtainImage != NULL) {
                mv_add_info(app, "  Op: ObtainImage");
            }
            if (pic->mpic_Draw != NULL) {
                mv_add_info(app, "  Op: Draw");
            }
            mv_add_method_list(app, pic->mpic_If.mif_Methods);
        }

        dec = (struct MTDecoderAccessIface *)GetMTInterfaceA(app->object,
            MTIID_DECODER, NULL);
        if (dec != NULL) {
            kind = (dec->mdac_If.mif_Flags & MIFF_NATIVE) ? "native" : "adapter";
            sprintf((char *)app->lineBuf, "Interface: decoder (%s)", kind);
            app->lineBuf[MV_LINE_MAX - 1] = '\0';
            mv_add_info(app, app->lineBuf);
            if (dec->mdac_Obtain != NULL) {
                mv_add_info(app, "  Op: ObtainDecoder");
            }
            if (dec->mdac_Release != NULL) {
                mv_add_info(app, "  Op: ReleaseDecoder");
            }
            mv_add_method_list(app, dec->mdac_If.mif_Methods);
        }

        meta = (struct MTMetadataIface *)GetMTInterfaceA(app->object,
            MTIID_METADATA, NULL);
        if (meta != NULL) {
            kind = (meta->mmif_If.mif_Flags & MIFF_NATIVE) ? "native" : "adapter";
            sprintf((char *)app->lineBuf, "Interface: metadata (%s)", kind);
            app->lineBuf[MV_LINE_MAX - 1] = '\0';
            mv_add_info(app, app->lineBuf);
            if (meta->mmif_Get != NULL) {
                mv_add_info(app, "  Op: GetMetadata");
            }
            if (meta->mmif_Set != NULL) {
                mv_add_info(app, "  Op: SetMetadata");
            }
            if (meta->mmif_List != NULL) {
                mv_add_info(app, "  Op: ListMetadata");
            }
            if (meta->mmif_GetCoverArt != NULL) {
                mv_add_info(app, "  Op: GetCoverArt");
            }
            mv_add_method_list(app, meta->mmif_If.mif_Methods);
        }

        eng = (struct MTEngineIface *)GetMTInterfaceA(app->object,
            MTIID_ENGINE, NULL);
        if (eng != NULL) {
            kind = (eng->meng_If.mif_Flags & MIFF_NATIVE) ? "native" : "adapter";
            sprintf((char *)app->lineBuf, "Interface: engine (%s)", kind);
            app->lineBuf[MV_LINE_MAX - 1] = '\0';
            mv_add_info(app, app->lineBuf);
            if (eng->meng_GetInfo != NULL) {
                mv_add_info(app, "  Op: GetEngineInfo");
            }
            mv_add_method_list(app, eng->meng_If.mif_Methods);
        }

        iface = GetMTInterfaceA(app->object, MTIID_SEGMENTS, NULL);
        if (iface != NULL) {
            kind = (iface->mif_Flags & MIFF_NATIVE) ? "native" : "adapter";
            sprintf((char *)app->lineBuf, "Interface: segments (%s)", kind);
            app->lineBuf[MV_LINE_MAX - 1] = '\0';
            mv_add_info(app, app->lineBuf);
            mv_add_method_list(app, iface->mif_Methods);
        }
    }

    /* MTCA / builtin capability list on the MediaType (esp. Write/Encode). */
    mt = NULL;
    GetMTAttrs(app->object, MTA_MediaType, (ULONG *)&mt, TAG_END);
    if (mt != NULL) {
        for (n = mt->mtn_CapabilityList.lh_Head;
            n->ln_Succ != NULL; n = n->ln_Succ) {
            cap = (struct MTCapability *)n;
            if (cap->mc_Name != NULL && cap->mc_Name[0] != '\0') {
                sprintf((char *)app->lineBuf, "Capability: %s", cap->mc_Name);
            } else {
                CONST_STRPTR nm;

                nm = mv_method_name(cap->mc_MethodID);
                if (nm != NULL) {
                    sprintf((char *)app->lineBuf, "Capability: %s", nm);
                } else {
                    sprintf((char *)app->lineBuf, "Capability: 0x%08lx",
                        cap->mc_MethodID);
                }
            }
            app->lineBuf[MV_LINE_MAX - 1] = '\0';
            mv_add_info(app, app->lineBuf);

            if (cap->mc_MethodID == MTM_WRITE) {
                for (fn = cap->mc_WriteFormats.lh_Head;
                    fn->ln_Succ != NULL; fn = fn->ln_Succ) {
                    wf = (struct MTWriteCapability *)fn;
                    if (wf->mwc_MIME != NULL && wf->mwc_MIME[0] != '\0') {
                        sprintf((char *)app->lineBuf, "  Encode as: %s%s",
                            wf->mwc_MIME,
                            (wf->mwc_Flags & MWCF_NATIVE) ? " (native)" : "");
                    } else {
                        sprintf((char *)app->lineBuf, "  Encode as: (native)%s",
                            (wf->mwc_Flags & MWCF_LOSSY) ? " lossy" : "");
                    }
                    app->lineBuf[MV_LINE_MAX - 1] = '\0';
                    mv_add_info(app, app->lineBuf);
                    if (app->infoCount >= MV_INFO_MAX) {
                        break;
                    }
                }
            }
            if (app->infoCount >= MV_INFO_MAX) {
                break;
            }
        }
    }

    /* Classic GetMTMethods() array when the class publishes MTA_Methods. */
    methods = GetMTMethods(app->object);
    if (methods != NULL && methods[0] != 0) {
        mv_add_info(app, "Published methods:");
        mv_add_method_list(app, methods);
    }
}

static VOID
mv_build_info(struct MVApp *app)
{
    struct MTEngineIface *eng;
    struct MTEngineInfo einfo;
    LONG rc;

    app->infoCount = 0;
    if (app->path[0] != '\0') {
        sprintf((char *)app->lineBuf, "Path: %s", app->path);
        app->lineBuf[MV_LINE_MAX - 1] = '\0';
        mv_add_info(app, app->lineBuf);
    }
    if (app->fileLen > 0) {
        sprintf((char *)app->lineBuf, "Size: %lu bytes", app->fileLen);
        app->lineBuf[MV_LINE_MAX - 1] = '\0';
        mv_add_info(app, app->lineBuf);
    }
    if (app->imgW > 0 && app->imgH > 0) {
        sprintf((char *)app->lineBuf, "Dimensions: %lu x %lu",
            app->imgW, app->imgH);
        app->lineBuf[MV_LINE_MAX - 1] = '\0';
        mv_add_info(app, app->lineBuf);
    }
    if (app->imgPixFmt != 0) {
        sprintf((char *)app->lineBuf, "PixFmt: %s (%lu)",
            mv_pixfmt_name(app->imgPixFmt), app->imgPixFmt);
        app->lineBuf[MV_LINE_MAX - 1] = '\0';
        mv_add_info(app, app->lineBuf);
    }

    /* Engine identity via interface (library 51.1+). */
    if (app->object != NULL && mv_lib_has_ifaces()) {
        eng = (struct MTEngineIface *)GetMTInterfaceA(app->object,
            MTIID_ENGINE, NULL);
        if (eng != NULL && eng->meng_GetInfo != NULL) {
            memset(&einfo, 0, sizeof(einfo));
            rc = eng->meng_GetInfo(eng, app->object, &einfo);
            if (rc == MTERROR_OK && einfo.mengi_Name != NULL) {
                sprintf((char *)app->lineBuf, "Engine: %s%s%s",
                    einfo.mengi_Name,
                    (einfo.mengi_Version && einfo.mengi_Version[0])
                        ? " " : "",
                    (einfo.mengi_Version && einfo.mengi_Version[0])
                        ? (char *)einfo.mengi_Version : "");
                app->lineBuf[MV_LINE_MAX - 1] = '\0';
                mv_add_info(app, app->lineBuf);
                if (einfo.mengi_Vendor != NULL && einfo.mengi_Vendor[0]) {
                    sprintf((char *)app->lineBuf, "Vendor: %s",
                        einfo.mengi_Vendor);
                    app->lineBuf[MV_LINE_MAX - 1] = '\0';
                    mv_add_info(app, app->lineBuf);
                }
                if (einfo.mengi_Copyright != NULL &&
                    einfo.mengi_Copyright[0]) {
                    sprintf((char *)app->lineBuf, "Copyright: %s",
                        einfo.mengi_Copyright);
                    app->lineBuf[MV_LINE_MAX - 1] = '\0';
                    mv_add_info(app, app->lineBuf);
                }
                if (einfo.mengi_SourceURL != NULL &&
                    einfo.mengi_SourceURL[0]) {
                    sprintf((char *)app->lineBuf, "Source: %s",
                        einfo.mengi_SourceURL);
                    app->lineBuf[MV_LINE_MAX - 1] = '\0';
                    mv_add_info(app, app->lineBuf);
                }
                if (einfo.mengi_License != NULL && einfo.mengi_License[0]) {
                    sprintf((char *)app->lineBuf, "License: %s",
                        einfo.mengi_License);
                    app->lineBuf[MV_LINE_MAX - 1] = '\0';
                    mv_add_info(app, app->lineBuf);
                }
            }
        }
    }

    mv_build_capabilities(app);
}

static VOID
mv_id_to_str(ULONG id, UBYTE *buf)
{
    buf[0] = (UBYTE)((id >> 24) & 0xFF);
    buf[1] = (UBYTE)((id >> 16) & 0xFF);
    buf[2] = (UBYTE)((id >> 8) & 0xFF);
    buf[3] = (UBYTE)(id & 0xFF);
    buf[4] = '\0';
}

static VOID
mv_format_entry(struct MVApp *app, struct MTMetadata *m)
{
    CONST_STRPTR key;
    struct MTRational *rat;

    if (app == NULL || m == NULL) {
        return;
    }
    mv_id_to_str(m->mm_ID, app->idBuf);
    key = m->mm_NativeKey;
    app->valBuf[0] = '\0';

    switch (m->mm_Type) {
    case MMVT_STRING:
        if (m->mm_Data != NULL) {
            strncpy((char *)app->valBuf, (char *)m->mm_Data, MV_VAL_MAX - 1);
            app->valBuf[MV_VAL_MAX - 1] = '\0';
        }
        break;
    case MMVT_LONG:
        if (m->mm_Data != NULL) {
            sprintf((char *)app->valBuf, "%lu", *((ULONG *)m->mm_Data));
        }
        break;
    case MMVT_SLONG:
        if (m->mm_Data != NULL) {
            sprintf((char *)app->valBuf, "%ld", *((LONG *)m->mm_Data));
        }
        break;
    case MMVT_RATIONAL:
        rat = (struct MTRational *)m->mm_Data;
        if (rat != NULL) {
            sprintf((char *)app->valBuf, "%ld/%ld",
                rat->mr_Num, rat->mr_Den);
        }
        break;
    case MMVT_DATE:
        if (m->mm_Data != NULL) {
            sprintf((char *)app->valBuf, "date %lu",
                *((ULONG *)m->mm_Data));
        }
        break;
    case MMVT_BINARY:
        sprintf((char *)app->valBuf, "<%lu bytes%s%s>",
            m->mm_Length,
            m->mm_MIME ? " " : "",
            m->mm_MIME ? (char *)m->mm_MIME : "");
        break;
    default:
        sprintf((char *)app->valBuf, "(type %lu, %lu bytes)",
            m->mm_Type, m->mm_Length);
        break;
    }
    app->valBuf[MV_VAL_MAX - 1] = '\0';

    if (key != NULL && key[0] != '\0') {
        sprintf((char *)app->lineBuf, "%s [%s]  %s",
            app->idBuf, key, app->valBuf);
    } else {
        sprintf((char *)app->lineBuf, "%s  %s", app->idBuf, app->valBuf);
    }
    app->lineBuf[MV_LINE_MAX - 1] = '\0';
}

LONG
MVOpenMetaWindow(struct MVApp *app)
{
    struct Window *w;

    if (app == NULL || app->screen == NULL) {
        return FALSE;
    }
    if (app->metaWin != NULL) {
        return TRUE;
    }

    w = OpenWindowTags(NULL,
        WA_PubScreen, (ULONG)app->screen,
        WA_Title, (ULONG)"MediaView - Metadata",
        WA_DragBar, TRUE,
        WA_DepthGadget, TRUE,
        WA_CloseGadget, TRUE,
        WA_SizeGadget, TRUE,
        WA_SizeBBottom, TRUE,
        WA_Activate, FALSE,
        WA_SimpleRefresh, TRUE,
        WA_IDCMP, MV_META_IDCMP,
        WA_MinWidth, 200L,
        WA_MinHeight, 100L,
        WA_MaxWidth, ~0L,
        WA_MaxHeight, ~0L,
        WA_InnerWidth, 360L,
        WA_InnerHeight, 200L,
        WA_Left, 40L,
        WA_Top, 40L,
        TAG_END);
    if (w == NULL) {
        return FALSE;
    }
    app->metaWin = w;
    return TRUE;
}

VOID
MVCloseMetaWindow(struct MVApp *app)
{
    if (app == NULL) {
        return;
    }
    if (app->metaWin != NULL) {
        CloseWindow(app->metaWin);
        app->metaWin = NULL;
    }
}

VOID
MVRefreshMetaList(struct MVApp *app)
{
    struct Node *n;
    LONG count;

    if (app == NULL) {
        return;
    }
    if (app->metaList != NULL) {
        FreeMTMetadataList(app->metaList);
        app->metaList = NULL;
    }
    app->metaTop = 0;
    app->metaLines = 0;
    app->metaListCount = 0;
    app->infoCount = 0;

    if (app->object == NULL && app->path[0] == '\0') {
        return;
    }

    mv_build_info(app);

    if (app->object != NULL) {
        /* LVO path — same data the MTIID_METADATA adapter would return. */
        app->metaList = ListMTMetadataA(app->object, NULL);
        MVDebug(app, "ListMTMetadataA -> %08lx", (ULONG)app->metaList);
        if (app->metaList != NULL) {
            count = 0;
            for (n = app->metaList->lh_Head;
                n->ln_Succ != NULL; n = n->ln_Succ) {
                count++;
            }
            app->metaListCount = count;
            MVDebug(app, "metadata entry count=%ld", count);
            if (count > 0) {
                mv_add_info(app, "--- codec metadata ---");
            }
        }
    }

    app->metaLines = app->infoCount + app->metaListCount;
    MVDebug(app, "meta display lines=%ld (info=%ld list=%ld)",
        app->metaLines, app->infoCount, app->metaListCount);
}

VOID
MVMetaScroll(struct MVApp *app, LONG delta)
{
    LONG visible;
    LONG maxTop;
    struct Window *w;

    if (app == NULL || app->metaWin == NULL) {
        return;
    }
    w = app->metaWin;
    visible = ((LONG)w->Height - (LONG)w->BorderTop - (LONG)w->BorderBottom)
        / (LONG)(w->RPort->TxHeight + 2);
    if (visible < 1) {
        visible = 1;
    }
    maxTop = app->metaLines - visible;
    if (maxTop < 0) {
        maxTop = 0;
    }
    app->metaTop += delta;
    if (app->metaTop < 0) {
        app->metaTop = 0;
    }
    if (app->metaTop > maxTop) {
        app->metaTop = maxTop;
    }
    MVPaintMeta(app);
}

VOID
MVPaintMeta(struct MVApp *app)
{
    struct Window *w;
    struct RastPort *rp;
    struct Node *n;
    struct MTMetadata *m;
    LONG y;
    LONG bottom;
    LONG skip;
    LONG th;
    LONG i;
    STRPTR text;
    ULONG tlen;

    if (app == NULL || app->metaWin == NULL) {
        return;
    }
    w = app->metaWin;
    rp = w->RPort;
    th = rp->TxHeight + 2;
    bottom = (LONG)w->Height - (LONG)w->BorderBottom - 2;

    SetAPen(rp, 0);
    RectFill(rp,
        w->BorderLeft, w->BorderTop,
        w->Width - w->BorderRight - 1,
        w->Height - w->BorderBottom - 1);

    SetAPen(rp, 1);
    SetDrMd(rp, JAM1);

    if (app->metaLines <= 0) {
        Move(rp, w->BorderLeft + 4, w->BorderTop + rp->TxBaseline + 2);
        Text(rp, "No file loaded.", 15);
        return;
    }

    skip = app->metaTop;
    y = (LONG)w->BorderTop + rp->TxBaseline + 2;

    /* First: synthetic info lines. */
    for (i = 0; i < app->infoCount; i++) {
        if (skip > 0) {
            skip--;
            continue;
        }
        if (y + (th - rp->TxBaseline) > bottom) {
            return;
        }
        text = app->infoLine[i];
        tlen = (ULONG)strlen((char *)text);
        Move(rp, w->BorderLeft + 4, y);
        Text(rp, text, tlen);
        y += th;
    }

    /* Then: codec metadata list entries. */
    if (app->metaList == NULL || app->metaListCount <= 0) {
        return;
    }
    for (n = app->metaList->lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        if (skip > 0) {
            skip--;
            continue;
        }
        if (y + (th - rp->TxBaseline) > bottom) {
            break;
        }
        m = (struct MTMetadata *)n;
        mv_format_entry(app, m);
        tlen = (ULONG)strlen((char *)app->lineBuf);
        Move(rp, w->BorderLeft + 4, y);
        Text(rp, app->lineBuf, tlen);
        y += th;
    }
}
