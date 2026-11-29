/*
 * svg_decode.c - SVG decoder for svg.mediatype (V51).
 *
 * Copyright (C) 2026 amigazen project.  BSD license.
 *
 * SVG is XML, so it cannot be rasterized incrementally: the whole document
 * has to be available before the first pixel can be drawn.  The flow is
 *
 *   header: drain MTSource (Peek / Wait / Consume) until EOF into one
 *           feed buffer, then rasterize at the intrinsic size so the
 *           MTImage geometry is known when MTEV_HEADER is posted.
 *   decode: if the request asks for a different output size
 *           (MTDecodeRequest mdr_OutWidth / mdr_OutHeight) re-rasterize
 *           at that size, then SetMTImageGeometryA + WriteMTImageRowsA
 *           the finished RGB24 framebuffer in bands.
 *
 * The feed buffer is kept pristine; every rasterization runs on a private
 * work copy because XmlParse is destructive (it NUL-terminates names in
 * place).  The rasterizer itself lives in svg_render.c.
 *
 * Calling conventions:
 *   mdi_* vectors -> __STDARGS__ __SAVE_DS__ (same as the other codecs).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <string.h>

#include <libraries/mediatypes.h>
#include <libraries/mtdecoder.h>
#include <libraries/mtimage.h>
#include <libraries/mtsource.h>
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include "svg_class.h"
#include "svg_render.h"

/* Same ceiling the rasterizer applies to XML input. */
#define SVG_FEED_MAX    (2L * 1024L * 1024L)

/* Rows handed to WriteMTImageRowsA per call; lets us honour mdi_Abort
 * between bands and lets viewers see the image appear in steps. */
#define SVG_BAND_ROWS   32UL

struct SvgSession
{
    struct MTDecoderIface   iface;
    struct MTSource        *source;
    struct MTImage         *image;

    UBYTE                  *feed;       /* complete SVG text as received */
    ULONG                   feed_len;
    ULONG                   feed_cap;

    UBYTE                  *rgb;        /* rasterized R8G8B8 framebuffer */
    LONG                    width;
    LONG                    height;
    LONG                    bpr;
    LONG                    pref_w;     /* preferred size rgb was rendered for */
    LONG                    pref_h;

    LONG                    header_done;
    LONG                    decoded;
    LONG                    aborted;
};

extern struct ExecBase *SysBase;

static LONG __STDARGS__ __SAVE_DS__ svg_header(APTR session);
static LONG __STDARGS__ __SAVE_DS__ svg_decode(APTR session,
    struct MTDecodeRequest *req);
static VOID __STDARGS__ __SAVE_DS__ svg_abort(APTR session);
static VOID __STDARGS__ __SAVE_DS__ svg_close(APTR session);

static LONG svg_header_i(struct SvgSession *s);
static LONG svg_decode_i(struct SvgSession *s, struct MTDecodeRequest *req);
static void svg_close_i(struct SvgSession *s);
static LONG svg_load(struct SvgSession *s);
static LONG svg_ensure_feed(struct SvgSession *s, ULONG need);
static LONG svg_looks_like_svg(const UBYTE *buf, ULONG len);
static LONG svg_render(struct SvgSession *s, LONG pw, LONG ph);

/* Grow the feed buffer (doubling, 8K minimum) so it holds `need` bytes. */
static LONG
svg_ensure_feed(struct SvgSession *s, ULONG need)
{
    UBYTE *nbuf;
    ULONG ncap;

    if (s == NULL) {
        return FALSE;
    }
    if (need <= s->feed_cap) {
        return TRUE;
    }
    ncap = s->feed_cap != 0 ? s->feed_cap : 8192UL;
    while (ncap < need) {
        ncap *= 2;
    }
    nbuf = (UBYTE *)AllocVec(ncap, MEMF_PUBLIC);
    if (nbuf == NULL) {
        return FALSE;
    }
    if (s->feed_len > 0 && s->feed != NULL) {
        CopyMem(s->feed, nbuf, s->feed_len);
    }
    if (s->feed != NULL) {
        FreeVec(s->feed);
    }
    s->feed = nbuf;
    s->feed_cap = ncap;
    return TRUE;
}

/*
 * Drain MTSource until EOF (WaitMTSource returns <= 0) or the 2 MB cap.
 * Bytes past the cap are not consumed; the truncated document is still
 * handed to the (lenient) XML parser.
 */
static LONG
svg_load(struct SvgSession *s)
{
    ULONG avail;
    ULONG got;
    APTR win;
    LONG wrc;

    if (s == NULL || s->source == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    for (;;) {
        if (s->aborted) {
            return MTERROR_ABORTED;
        }
        if (s->feed_len >= (ULONG)SVG_FEED_MAX) {
            break;
        }
        avail = 0;
        win = PeekMTSource(s->source, &avail);
        if (win == NULL || avail == 0) {
            wrc = WaitMTSource(s->source, 1, 0);
            if (wrc <= 0) {
                break;                  /* EOF (or source error) */
            }
            avail = 0;
            win = PeekMTSource(s->source, &avail);
            if (win == NULL || avail == 0) {
                continue;
            }
        }
        got = avail;
        if (s->feed_len + got > (ULONG)SVG_FEED_MAX) {
            got = (ULONG)SVG_FEED_MAX - s->feed_len;
        }
        if (!svg_ensure_feed(s, s->feed_len + got)) {
            return MTERROR_NO_MEMORY;
        }
        CopyMem(win, s->feed + s->feed_len, got);
        ConsumeMTSource(s->source, got);
        s->feed_len += got;
    }
    if (s->feed_len == 0) {
        return MTERROR_NOT_ENOUGH_DATA;
    }
    return MTERROR_OK;
}

/*
 * The XML parser is deliberately lenient and would "succeed" on any text,
 * producing a blank 300x300 picture.  Reject non-SVG data up front by
 * requiring an <svg element (case-insensitive) somewhere in the document.
 */
static LONG
svg_looks_like_svg(const UBYTE *buf, ULONG len)
{
    ULONG i;

    if (buf == NULL || len < 4) {
        return FALSE;
    }
    for (i = 0; i + 4 <= len; i++) {
        if (buf[i] == '<' &&
            (buf[i + 1] == 's' || buf[i + 1] == 'S') &&
            (buf[i + 2] == 'v' || buf[i + 2] == 'V') &&
            (buf[i + 3] == 'g' || buf[i + 3] == 'G')) {
            return TRUE;
        }
    }
    return FALSE;
}

/*
 * (Re)rasterize the feed at the preferred size (0 = intrinsic).  Works on a
 * private copy so the feed stays intact for a possible second render.
 * Replaces any previous framebuffer only on success.
 */
static LONG
svg_render(struct SvgSession *s, LONG pw, LONG ph)
{
    UBYTE *work;
    UBYTE *rgb;
    LONG w;
    LONG h;
    LONG bpr;
    LONG rc;

    if (s == NULL || s->feed == NULL || s->feed_len == 0) {
        return MTERROR_PARAM_INVALID;
    }
    work = (UBYTE *)AllocVec(s->feed_len + 1UL, MEMF_PUBLIC);
    if (work == NULL) {
        return MTERROR_NO_MEMORY;
    }
    CopyMem(s->feed, work, s->feed_len);
    work[s->feed_len] = 0;

    rgb = NULL;
    w = 0;
    h = 0;
    bpr = 0;
    rc = SvgRasterizeRGB24(work, (LONG)s->feed_len, pw, ph,
        &rgb, &w, &h, &bpr);
    FreeVec(work);
    if (rc != MTERROR_OK) {
        if (rgb != NULL) {
            FreeVec(rgb);
        }
        return rc;
    }
    if (rgb == NULL || w <= 0 || h <= 0) {
        if (rgb != NULL) {
            FreeVec(rgb);
        }
        return MTERROR_INVALID_DATA;
    }

    if (s->rgb != NULL) {
        FreeVec(s->rgb);
    }
    s->rgb = rgb;
    s->width = w;
    s->height = h;
    s->bpr = bpr;
    s->pref_w = pw;
    s->pref_h = ph;
    return MTERROR_OK;
}

static LONG
svg_header_i(struct SvgSession *s)
{
    LONG rc;

    if (s == NULL || s->source == NULL || s->image == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->header_done) {
        return MTERROR_OK;
    }
    if (MediaTypesBase == NULL) {
        return MTERROR_NOT_AVAILABLE;
    }

    rc = svg_load(s);
    if (rc != MTERROR_OK) {
        return rc;
    }
    if (!svg_looks_like_svg(s->feed, s->feed_len)) {
        return MTERROR_INVALID_DATA;
    }
    if (s->aborted) {
        return MTERROR_ABORTED;
    }

    rc = svg_render(s, 0, 0);
    if (rc != MTERROR_OK) {
        return rc;
    }
    rc = SetMTImageGeometryA(s->image, (ULONG)s->width, (ULONG)s->height,
        MTPF_RGB24);
    if (rc != MTERROR_OK) {
        return rc;
    }
    s->header_done = TRUE;
    return MTERROR_OK;
}

static LONG
svg_decode_i(struct SvgSession *s, struct MTDecodeRequest *req)
{
    LONG rc;
    LONG pw;
    LONG ph;
    ULONG y;
    ULONG y1;

    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->decoded) {
        return MTERROR_OK;
    }
    if (s->aborted) {
        return MTERROR_ABORTED;
    }
    if (!s->header_done) {
        rc = svg_header_i(s);
        if (rc != MTERROR_OK) {
            return rc;
        }
    }

    /* Honour a requested output size: SVG is resolution independent so
     * it is rasterized directly at that size instead of being rescaled. */
    pw = 0;
    ph = 0;
    if (req != NULL) {
        pw = (LONG)req->mdr_OutWidth;
        ph = (LONG)req->mdr_OutHeight;
    }
    if ((pw > 0 || ph > 0) && (pw != s->pref_w || ph != s->pref_h)) {
        rc = svg_render(s, pw, ph);
        if (rc != MTERROR_OK) {
            return rc;
        }
        rc = SetMTImageGeometryA(s->image, (ULONG)s->width,
            (ULONG)s->height, MTPF_RGB24);
        if (rc != MTERROR_OK) {
            return rc;
        }
    }
    if (s->rgb == NULL) {
        return MTERROR_BAD_HANDLE;
    }

    for (y = 0; y < (ULONG)s->height; y += SVG_BAND_ROWS) {
        if (s->aborted) {
            return MTERROR_ABORTED;
        }
        y1 = y + SVG_BAND_ROWS;
        if (y1 > (ULONG)s->height) {
            y1 = (ULONG)s->height;
        }
        if (WriteMTImageRowsA(s->image, y, y1,
                s->rgb + y * (ULONG)s->bpr, (ULONG)s->bpr) != MTERROR_OK) {
            return MTERROR_NO_MEMORY;
        }
    }

    s->decoded = TRUE;
    return MTERROR_OK;
}

static void
svg_close_i(struct SvgSession *s)
{
    if (s == NULL) {
        return;
    }
    if (s->rgb != NULL) {
        FreeVec(s->rgb);
        s->rgb = NULL;
    }
    if (s->feed != NULL) {
        FreeVec(s->feed);
        s->feed = NULL;
    }
    s->feed_len = 0;
    s->feed_cap = 0;
}

static LONG __STDARGS__ __SAVE_DS__
svg_header(APTR session)
{
    return svg_header_i((struct SvgSession *)session);
}

static LONG __STDARGS__ __SAVE_DS__
svg_decode(APTR session, struct MTDecodeRequest *req)
{
    return svg_decode_i((struct SvgSession *)session, req);
}

static VOID __STDARGS__ __SAVE_DS__
svg_abort(APTR session)
{
    struct SvgSession *s;

    s = (struct SvgSession *)session;
    if (s != NULL) {
        s->aborted = TRUE;
    }
}

static VOID __STDARGS__ __SAVE_DS__
svg_close(APTR session)
{
    svg_close_i((struct SvgSession *)session);
}

struct MTDecoderIface *
SvgCreateDecoder(struct MTSource *src, struct MTImage *img)
{
    struct SvgSession *s;

    s = (struct SvgSession *)AllocVec(sizeof(struct SvgSession),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (s == NULL) {
        return NULL;
    }
    s->source = src;
    s->image = img;

    s->iface.mdi_Version = MTDI_VERSION;
    s->iface.mdi_Session = s;
    s->iface.mdi_Source = src;
    s->iface.mdi_Image = img;
    s->iface.mdi_Header = svg_header;
    s->iface.mdi_Decode = svg_decode;
    s->iface.mdi_Encode = NULL;
    s->iface.mdi_Metadata = NULL;
    s->iface.mdi_Abort = svg_abort;
    s->iface.mdi_Close = svg_close;
    return &s->iface;
}

VOID
SvgFreeDecoder(struct MTDecoderIface *iface)
{
    struct SvgSession *s;

    if (iface == NULL) {
        return;
    }
    s = (struct SvgSession *)iface->mdi_Session;
    if (s != NULL) {
        svg_close_i(s);
        FreeVec(s);
    }
}
