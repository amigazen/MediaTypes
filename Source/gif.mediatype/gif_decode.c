/*
 * gif_decode.c - GIF87a/GIF89a decoder for gif.mediatype (V51).
 *
 * LZW and container parse ported from AWebGo AWebGifAPL/gifsource.c.
 * Writes Fast RGB24 (or RGBA32 when any frame is transparent) into
 * MTImage via WriteMTImageRowsA.  I/O uses Peek/Consume/Wait on MTSource.
 *
 * Multi-frame: decode every image descriptor, apply GIF disposal into a
 * working canvas, snapshot each composited frame, and hand the frame
 * table to GifInst for MTM_GOTO_FRAME.  Stills keep a single master only.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <intuition/classusr.h>
#include <libraries/mediatypes.h>
#include <libraries/mtdecoder.h>
#include <libraries/mtimage.h>
#include <libraries/mtsource.h>
#include <libraries/metadataclass.h>
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#include "gif_class.h"

#define BIGEND(p) (((p)[1] << 8) | ((p)[0]))

#define GIFHDR_SIZEOF      6
#define GIFLSD_WIDTH       0
#define GIFLSD_HEIGHT      2
#define GIFLSD_PACKED      4
#define GIFLSD_BACKGROUND  5
#define GIFLSD_SIZEOF      7
#define GIFID_LEFT         0
#define GIFID_TOP          2
#define GIFID_WIDTH        4
#define GIFID_HEIGHT       6
#define GIFID_PACKED       8
#define GIFID_SIZEOF       9
#define GIFGCE_PACKED      1
#define GIFGCE_DELAYTIME   2
#define GIFGCE_TRANSPX     4
#define GIFGCE_SIZEOF      6

#define GIFDF_STOP         0x0001
#define GIFDF_EOF          0x0002
#define GIFDF_TRANSPARENT  0x0004
#define GIFDF_INTERLACED   0x0008
#define GIFDF_ANY_ALPHA    0x0010

struct GifSession
{
    struct MTDecoderIface  iface;
    struct MTSource       *source;
    struct MTImage        *image;
    Object                *object;

    ULONG                  width;
    ULONG                  height;
    ULONG                  ileft;
    ULONG                  itop;
    ULONG                  iwidth;
    ULONG                  iheight;
    UBYTE                  background;
    UBYTE                  transpcolor;
    USHORT                 flags;
    LONG                   aborted;
    LONG                   header_done;
    LONG                   decoded;
    UBYTE                  disposal;   /* 0..3 for current frame */
    ULONG                  delay_cs;
    ULONG                  netscape_loops; /* 0 = forever */

    UBYTE                  global_rgb[256][3];
    UBYTE                  local_rgb[256][3];
    LONG                   has_global;
    LONG                   has_local;

    /* LZW state (from AWeb gifsource Decoder). */
    long                   remaining;
    short                  rembits;
    UBYTE                  lastchar;
    short                  clearcode;
    short                  eofcode;
    short                  startcodesize;
    short                  codesize;
    short                  nextcode;
    UBYTE                  outstack[4096];
    UBYTE                  suffix[4096];
    short                  prefix[4096];
    short                  outsp;
    short                  lastcode;
    UBYTE                  lastgifbyte;

    UBYTE                 *canvas;      /* working composite */
    UBYTE                 *backup;      /* disposal==3 restore */
    UBYTE                 *rowbuf;
    ULONG                  bpp;

    struct GifFrame       *frames;
    ULONG                  frame_count;
    ULONG                  frame_alloc;
    LONG                   frames_owned; /* FALSE once handed to GifInst */
};

extern struct ExecBase *SysBase;

static LONG __STDARGS__ __SAVE_DS__ gif_header(APTR session);
static LONG __STDARGS__ __SAVE_DS__ gif_decode(APTR session,
    struct MTDecodeRequest *req);
static VOID __STDARGS__ __SAVE_DS__ gif_abort(APTR session);
static VOID __STDARGS__ __SAVE_DS__ gif_close(APTR session);

static LONG gif_header_i(struct GifSession *s);
static LONG gif_decode_i(struct GifSession *s);
static void gif_close_i(struct GifSession *s);

/* ---- MTSource byte I/O ------------------------------------------- */

static LONG
gif_read_byte(struct GifSession *s, UBYTE *out)
{
    ULONG avail;
    APTR win;
    LONG wrc;

    if (s == NULL || (s->flags & (GIFDF_STOP | GIFDF_EOF)) || s->aborted) {
        if (s != NULL) {
            s->flags |= GIFDF_EOF;
        }
        return FALSE;
    }
    for (;;) {
        avail = 0;
        win = PeekMTSource(s->source, &avail);
        if (win != NULL && avail > 0) {
            *out = *((UBYTE *)win);
            ConsumeMTSource(s->source, 1);
            return TRUE;
        }
        wrc = WaitMTSource(s->source, 1, 0);
        if (wrc <= 0) {
            s->flags |= GIFDF_EOF;
            return FALSE;
        }
    }
}

static LONG
gif_read_block(struct GifSession *s, UBYTE *buf, ULONG length)
{
    ULONG need;
    ULONG avail;
    ULONG got;
    APTR win;
    LONG wrc;

    if (s == NULL || length == 0) {
        return TRUE;
    }
    need = length;
    while (need > 0) {
        if (s->flags & (GIFDF_STOP | GIFDF_EOF) || s->aborted) {
            return FALSE;
        }
        avail = 0;
        win = PeekMTSource(s->source, &avail);
        if (win == NULL || avail == 0) {
            wrc = WaitMTSource(s->source, 1, 0);
            if (wrc <= 0) {
                s->flags |= GIFDF_EOF;
                return FALSE;
            }
            continue;
        }
        got = avail;
        if (got > need) {
            got = need;
        }
        if (buf != NULL) {
            CopyMem(win, buf, got);
            buf += got;
        }
        ConsumeMTSource(s->source, got);
        need -= got;
    }
    return TRUE;
}

static LONG
gif_skip_subblocks(struct GifSession *s)
{
    UBYTE c;

    for (;;) {
        if (!gif_read_byte(s, &c)) {
            return FALSE;
        }
        if (c == 0) {
            return TRUE;
        }
        if (!gif_read_block(s, NULL, c)) {
            return FALSE;
        }
    }
}

/* ---- LZW (AWebGifAPL) -------------------------------------------- */

static UBYTE
gif_read_char(struct GifSession *s)
{
    UBYTE c;

    if (s->remaining == 0) {
        if (!gif_read_byte(s, &c)) {
            s->flags |= GIFDF_EOF;
            return 0;
        }
        s->remaining = c;
        if (s->remaining == 0) {
            s->flags |= GIFDF_EOF;
            return 0;
        }
    }
    if (!gif_read_byte(s, &c)) {
        s->flags |= GIFDF_EOF;
        return 0;
    }
    s->remaining--;
    return c;
}

static int
gif_get_code(struct GifSession *s)
{
    int code;

    if (s->rembits == 0) {
        s->lastchar = gif_read_char(s);
        s->rembits = 8;
    }
    code = s->lastchar >> (8 - s->rembits);
    while (s->rembits < s->codesize) {
        s->lastchar = gif_read_char(s);
        code |= s->lastchar << s->rembits;
        s->rembits += 8;
    }
    s->rembits -= s->codesize;
    code &= (1 << s->codesize) - 1;
    return code;
}

static UBYTE
gif_get_byte(struct GifSession *s)
{
    int code;
    int curcode;

    if (s->outsp > 0) {
        return s->outstack[--s->outsp];
    }

    code = gif_get_code(s);
    if (s->flags & GIFDF_EOF) {
        return 0;
    }

    if (code == s->eofcode) {
        s->flags |= GIFDF_EOF;
        return 0;
    }

    if (code == s->clearcode) {
        while (code == s->clearcode) {
            s->nextcode = s->eofcode + 1;
            s->codesize = s->startcodesize;
            code = gif_get_code(s);
            if (s->flags & GIFDF_EOF) {
                return 0;
            }
        }
        s->lastcode = (short)code;
        s->lastgifbyte = (UBYTE)code;
        return (UBYTE)code;
    }

    if (code > s->nextcode) {
        s->flags |= GIFDF_STOP;
        return 0;
    }
    if (code == s->nextcode) {
        curcode = s->lastcode;
        if (s->outsp < (short)sizeof(s->outstack)) {
            s->outstack[s->outsp++] = s->lastgifbyte;
        }
    } else {
        curcode = code;
    }

    while (curcode > s->eofcode && curcode < (int)sizeof(s->suffix)) {
        if (s->outsp < (short)sizeof(s->outstack)) {
            s->outstack[s->outsp++] = s->suffix[curcode];
        }
        curcode = s->prefix[curcode];
    }
    s->lastgifbyte = (UBYTE)curcode;
    if (s->nextcode < 4096) {
        s->prefix[s->nextcode] = s->lastcode;
        s->suffix[s->nextcode] = s->lastgifbyte;
        s->nextcode++;
        if (s->nextcode >= (1 << s->codesize) && s->codesize < 12) {
            s->codesize++;
        }
    }
    s->lastcode = (short)code;
    return s->lastgifbyte;
}

static void
gif_set_code_size(struct GifSession *s, int codesize)
{
    s->codesize = s->startcodesize = (short)(codesize + 1);
    s->clearcode = (short)(1 << codesize);
    s->eofcode = (short)(s->clearcode + 1);
    s->nextcode = (short)(s->eofcode + 1);
    s->rembits = 0;
    s->outsp = 0;
    s->remaining = 0;
}

/* ---- Parse helpers ----------------------------------------------- */

static void
gif_palette_copy(UBYTE dst[256][3], UBYTE src[256][3])
{
    CopyMem(src, dst, 256 * 3);
}

static LONG
gif_parse_screen(struct GifSession *s)
{
    UBYTE buffer[16];
    int gctsize;
    int i;

    if (!gif_read_block(s, buffer, GIFHDR_SIZEOF)) {
        return FALSE;
    }
    if (MT_StrNCmp((char *)buffer, "GIF87a", 6) != 0 &&
        MT_StrNCmp((char *)buffer, "GIF89a", 6) != 0) {
        return FALSE;
    }
    if (!gif_read_block(s, buffer, GIFLSD_SIZEOF)) {
        return FALSE;
    }
    s->width = BIGEND(buffer + GIFLSD_WIDTH);
    s->height = BIGEND(buffer + GIFLSD_HEIGHT);
    if (s->width == 0 || s->height == 0 || s->width >= 4096) {
        return FALSE;
    }
    s->background = buffer[GIFLSD_BACKGROUND];
    gctsize = 1 << ((buffer[GIFLSD_PACKED] & 0x07) + 1);
    s->has_global = FALSE;
    if (buffer[GIFLSD_PACKED] & 0x80) {
        for (i = 0; i < gctsize; i++) {
            if (!gif_read_block(s, buffer, 3)) {
                return FALSE;
            }
            s->global_rgb[i][0] = buffer[0];
            s->global_rgb[i][1] = buffer[1];
            s->global_rgb[i][2] = buffer[2];
        }
        s->has_global = TRUE;
    }
    return TRUE;
}

/*
 * Advance to the next image descriptor.  Returns FALSE on trailer / EOF.
 * Leaves disposal, delay, transparency, and geometry ready for LZW.
 */
static LONG
gif_find_next_image(struct GifSession *s)
{
    UBYTE buffer[16];
    UBYTE c;
    int lctsize;
    int i;

    s->flags &= ~(GIFDF_TRANSPARENT | GIFDF_INTERLACED);
    s->delay_cs = 10;
    s->disposal = 0;

    for (;;) {
        if (!gif_read_byte(s, &c)) {
            return FALSE;
        }
        if (c == 0x2c) {
            break;
        }
        if (c == 0x3b) {
            s->flags |= GIFDF_EOF;
            return FALSE;
        }
        if (c == 0x21) {
            if (!gif_read_byte(s, &c)) {
                return FALSE;
            }
            if (c == 0xf9) {
                if (!gif_read_block(s, buffer, GIFGCE_SIZEOF)) {
                    return FALSE;
                }
                if (buffer[GIFGCE_PACKED] & 0x01) {
                    s->flags |= GIFDF_TRANSPARENT | GIFDF_ANY_ALPHA;
                    s->transpcolor = buffer[GIFGCE_TRANSPX];
                }
                s->disposal = (UBYTE)((buffer[GIFGCE_PACKED] >> 2) & 0x07);
                s->delay_cs = BIGEND(buffer + GIFGCE_DELAYTIME);
                if (s->delay_cs == 0) {
                    s->delay_cs = 10;
                }
            } else if (c == 0xff) {
                /* NETSCAPE2.0 / ANIMEXTS1.0 loop count */
                if (!gif_read_byte(s, &c)) {
                    return FALSE;
                }
                if (c > 0) {
                    if (!gif_read_block(s, buffer, c)) {
                        return FALSE;
                    }
                    if (c == 11 &&
                        (MT_StrNCmp((char *)buffer, "NETSCAPE2.0", 11) == 0 ||
                         MT_StrNCmp((char *)buffer, "ANIMEXTS1.0", 11) == 0)) {
                        if (!gif_read_byte(s, &c)) {
                            return FALSE;
                        }
                        while (c != 0) {
                            if (!gif_read_block(s, buffer, c)) {
                                return FALSE;
                            }
                            if (c >= 3 && buffer[0] == 0x01) {
                                s->netscape_loops = BIGEND(buffer + 1);
                                /* Spec: N means play N+1 loops; 0 = forever. */
                                if (s->netscape_loops > 0) {
                                    s->netscape_loops++;
                                }
                            }
                            if (!gif_read_byte(s, &c)) {
                                return FALSE;
                            }
                        }
                    } else {
                        if (!gif_skip_subblocks(s)) {
                            return FALSE;
                        }
                    }
                }
            } else {
                if (!gif_skip_subblocks(s)) {
                    return FALSE;
                }
            }
            continue;
        }
        return FALSE;
    }

    if (!gif_read_block(s, buffer, GIFID_SIZEOF)) {
        return FALSE;
    }
    s->ileft = BIGEND(buffer + GIFID_LEFT);
    s->itop = BIGEND(buffer + GIFID_TOP);
    s->iwidth = BIGEND(buffer + GIFID_WIDTH);
    s->iheight = BIGEND(buffer + GIFID_HEIGHT);
    if (s->ileft + s->iwidth > s->width ||
        s->itop + s->iheight > s->height ||
        s->iwidth == 0 || s->iheight == 0) {
        return FALSE;
    }
    if (buffer[GIFID_PACKED] & 0x40) {
        s->flags |= GIFDF_INTERLACED;
    }

    gif_palette_copy(s->local_rgb, s->global_rgb);
    s->has_local = s->has_global;
    lctsize = 1 << ((buffer[GIFID_PACKED] & 0x07) + 1);
    if (buffer[GIFID_PACKED] & 0x80) {
        for (i = 0; i < lctsize; i++) {
            if (!gif_read_block(s, buffer, 3)) {
                return FALSE;
            }
            s->local_rgb[i][0] = buffer[0];
            s->local_rgb[i][1] = buffer[1];
            s->local_rgb[i][2] = buffer[2];
        }
        s->has_local = TRUE;
    }

    if (!gif_read_byte(s, &c)) {
        return FALSE;
    }
    if (c < 2 || c > 9) {
        return FALSE;
    }
    gif_set_code_size(s, c);
    s->flags &= ~GIFDF_EOF; /* LZW may set EOF at end of image data */
    return TRUE;
}

static void
gif_put_pixel(struct GifSession *s, ULONG x, ULONG y, UBYTE pen)
{
    UBYTE *p;
    UBYTE *rgb;
    ULONG bpp;

    if (x >= s->width || y >= s->height || s->canvas == NULL) {
        return;
    }
    bpp = s->bpp;
    p = s->canvas + (y * s->width + x) * bpp;
    rgb = s->local_rgb[pen];
    if (bpp == 4) {
        if ((s->flags & GIFDF_TRANSPARENT) && pen == s->transpcolor) {
            return; /* leave previous composite pixel */
        }
        p[0] = rgb[0];
        p[1] = rgb[1];
        p[2] = rgb[2];
        p[3] = 255;
    } else {
        if ((s->flags & GIFDF_TRANSPARENT) && pen == s->transpcolor) {
            return;
        }
        p[0] = rgb[0];
        p[1] = rgb[1];
        p[2] = rgb[2];
    }
}

static LONG
gif_expand_frame_onto_canvas(struct GifSession *s)
{
    ULONG yi;
    LONG y;
    ULONG x;
    int step;
    int pass;
    UBYTE pen;

    step = 8;
    pass = 0;
    y = 0;

    if (s->flags & GIFDF_INTERLACED) {
        y = -8;
    }

    for (yi = 0; yi < s->iheight; yi++) {
        if (s->aborted) {
            return MTERROR_ABORTED;
        }
        if (s->flags & GIFDF_INTERLACED) {
            y += step;
            while (y >= (LONG)s->iheight) {
                pass++;
                if (pass == 1) {
                    y = 4;
                    step = 8;
                } else if (pass == 2) {
                    y = 2;
                    step = 4;
                } else if (pass == 3) {
                    y = 1;
                    step = 2;
                } else {
                    break;
                }
            }
        } else {
            y = (LONG)yi;
        }
        for (x = 0; x < s->iwidth; x++) {
            pen = gif_get_byte(s);
            if (s->flags & (GIFDF_STOP | GIFDF_EOF)) {
                if (yi == 0 && x == 0) {
                    return MTERROR_INVALID_DATA;
                }
                goto swallow;
            }
            gif_put_pixel(s, s->ileft + x, s->itop + (ULONG)y, pen);
        }
    }

swallow:
    /*
     * Finish the image-data sub-block stream: drain the current block,
     * then skip until the mandatory 0-length terminator.  Do NOT treat a
     * following introducer (0x21/0x2c/0x3b) as a length — that desyncs
     * multi-frame parse and leaves FrameCount==1.
     */
    {
        UBYTE z;

        while (s->remaining > 0) {
            if (!gif_read_byte(s, &z)) {
                break;
            }
            s->remaining--;
        }
        for (;;) {
            if (!gif_read_byte(s, &z)) {
                break;
            }
            if (z == 0) {
                break;
            }
            if (!gif_read_block(s, NULL, z)) {
                break;
            }
        }
        s->flags &= ~(GIFDF_EOF | GIFDF_STOP);
        s->remaining = 0;
        s->rembits = 0;
        s->outsp = 0;
    }
    return MTERROR_OK;
}

static void
gif_clear_rect_bg(struct GifSession *s)
{
    ULONG x;
    ULONG y;
    ULONG bpp;
    UBYTE *p;
    UBYTE *bg;

    if (s->canvas == NULL) {
        return;
    }
    bpp = s->bpp;
    bg = s->global_rgb[s->background];
    for (y = s->itop; y < s->itop + s->iheight; y++) {
        for (x = s->ileft; x < s->ileft + s->iwidth; x++) {
            p = s->canvas + (y * s->width + x) * bpp;
            if (bpp == 4) {
                p[0] = 0;
                p[1] = 0;
                p[2] = 0;
                p[3] = 0;
            } else {
                p[0] = bg[0];
                p[1] = bg[1];
                p[2] = bg[2];
            }
        }
    }
}

static LONG
gif_push_frame(struct GifSession *s)
{
    struct GifFrame *nf;
    ULONG nbytes;
    ULONG nalloc;

    nbytes = s->width * s->height * s->bpp;
    if (s->frame_count >= s->frame_alloc) {
        nalloc = s->frame_alloc ? s->frame_alloc * 2 : 4;
        nf = (struct GifFrame *)AllocVec(nalloc * sizeof(struct GifFrame),
            MEMF_PUBLIC | MEMF_CLEAR);
        if (nf == NULL) {
            return MTERROR_NO_MEMORY;
        }
        if (s->frames != NULL) {
            CopyMem(s->frames, nf, s->frame_count * sizeof(struct GifFrame));
            FreeVec(s->frames);
        }
        s->frames = nf;
        s->frame_alloc = nalloc;
    }
    nf = &s->frames[s->frame_count];
    nf->gf_Pixels = (UBYTE *)AllocVec(nbytes, MEMF_PUBLIC);
    if (nf->gf_Pixels == NULL) {
        return MTERROR_NO_MEMORY;
    }
    CopyMem(s->canvas, nf->gf_Pixels, nbytes);
    nf->gf_DelayCs = s->delay_cs;
    s->frame_count++;
    return MTERROR_OK;
}

static void
gif_free_session_frames(struct GifSession *s)
{
    ULONG i;

    if (s == NULL || s->frames == NULL) {
        return;
    }
    if (!s->frames_owned) {
        s->frames = NULL;
        s->frame_count = 0;
        s->frame_alloc = 0;
        return;
    }
    for (i = 0; i < s->frame_count; i++) {
        if (s->frames[i].gf_Pixels != NULL) {
            FreeVec(s->frames[i].gf_Pixels);
            s->frames[i].gf_Pixels = NULL;
        }
    }
    FreeVec(s->frames);
    s->frames = NULL;
    s->frame_count = 0;
    s->frame_alloc = 0;
}

VOID
GifFreeFrames(struct GifInst *inst)
{
    ULONG i;

    if (inst == NULL || inst->gi_Frames == NULL) {
        return;
    }
    for (i = 0; i < inst->gi_FrameCount; i++) {
        if (inst->gi_Frames[i].gf_Pixels != NULL) {
            FreeVec(inst->gi_Frames[i].gf_Pixels);
            inst->gi_Frames[i].gf_Pixels = NULL;
        }
    }
    FreeVec(inst->gi_Frames);
    inst->gi_Frames = NULL;
    inst->gi_FrameCount = 0;
}

static LONG
gif_write_master(struct GifSession *s, UBYTE *pixels)
{
    ULONG y;
    ULONG bpr;

    if (s->image == NULL || pixels == NULL || s->rowbuf == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    bpr = s->width * s->bpp;
    for (y = 0; y < s->height; y++) {
        if (s->aborted) {
            return MTERROR_ABORTED;
        }
        CopyMem(pixels + y * bpr, s->rowbuf, bpr);
        if (WriteMTImageRowsA(s->image, y, y + 1, s->rowbuf, bpr)
            != MTERROR_OK) {
            return MTERROR_NO_MEMORY;
        }
    }
    return MTERROR_OK;
}

static void
gif_transfer_frames(struct GifSession *s)
{
    struct GifInst *inst;
    Object *o;

    if (s == NULL || s->frame_count < 2 || s->frames == NULL) {
        return;
    }
    o = s->object;
    if (o == NULL && s->image != NULL) {
        o = s->image->mti_Object;
    }
    if (o == NULL || GifClass == NULL) {
        return;
    }
    inst = INST_DATA(GifClass, o);
    GifFreeFrames(inst);
    inst->gi_Frames = s->frames;
    inst->gi_FrameCount = s->frame_count;
    inst->gi_LoopCount = s->netscape_loops;
    inst->gi_Width = s->width;
    inst->gi_Height = s->height;
    inst->gi_Bpp = s->bpp;
    s->frames_owned = FALSE;
    s->frames = NULL;
    s->frame_count = 0;
    s->frame_alloc = 0;
}

static LONG
gif_header_i(struct GifSession *s)
{
    ULONG fmt;
    LONG rc;

    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->iface.mdi_Source != NULL) {
        s->source = s->iface.mdi_Source;
    }
    if (s->iface.mdi_Image != NULL) {
        s->image = s->iface.mdi_Image;
    }
    if (s->iface.mdi_Object != NULL) {
        s->object = (Object *)s->iface.mdi_Object;
    }
    if (s->source == NULL || s->image == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->header_done) {
        return MTERROR_OK;
    }

    if (!gif_parse_screen(s)) {
        return MTERROR_INVALID_DATA;
    }
    /* Peek first image for size/alpha; decode loop will re-enter from start
     * of image stream — we already consumed GCE+descriptor for frame 0.
     * So find first image here, then decode continues from LZW ready state. */
    if (!gif_find_next_image(s)) {
        return MTERROR_INVALID_DATA;
    }

    if (s->flags & GIFDF_ANY_ALPHA) {
        fmt = MTPF_RGBA32;
        s->bpp = 4;
        s->image->mti_Flags |= MTIF_HAS_ALPHA;
    } else {
        fmt = MTPF_RGB24;
        s->bpp = 3;
    }

    rc = SetMTImageGeometryA(s->image, s->width, s->height, fmt);
    if (rc != MTERROR_OK) {
        return rc;
    }
    s->header_done = TRUE;
    return MTERROR_OK;
}

static LONG
gif_decode_i(struct GifSession *s)
{
    ULONG nbytes;
    ULONG bpr;
    LONG rc;
    UBYTE prev_disposal;
    LONG first;

    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (!s->header_done) {
        rc = gif_header_i(s);
        if (rc != MTERROR_OK) {
            return rc;
        }
    }
    if (s->decoded) {
        return MTERROR_OK;
    }

    nbytes = s->width * s->height * s->bpp;
    bpr = s->width * s->bpp;
    s->canvas = (UBYTE *)AllocVec(nbytes, MEMF_PUBLIC | MEMF_CLEAR);
    s->backup = (UBYTE *)AllocVec(nbytes, MEMF_PUBLIC | MEMF_CLEAR);
    s->rowbuf = (UBYTE *)AllocVec(bpr + 16, MEMF_PUBLIC | MEMF_CLEAR);
    if (s->canvas == NULL || s->backup == NULL || s->rowbuf == NULL) {
        gif_close_i(s);
        return MTERROR_NO_MEMORY;
    }

    /* First-frame canvas: opaque background or clear alpha. */
    if (s->bpp == 3) {
        ULONG i;
        UBYTE *bg = s->global_rgb[s->background];

        for (i = 0; i < s->width * s->height; i++) {
            s->canvas[i * 3 + 0] = bg[0];
            s->canvas[i * 3 + 1] = bg[1];
            s->canvas[i * 3 + 2] = bg[2];
        }
    }

    first = TRUE;
    prev_disposal = 0;
    for (;;) {
        if (!first) {
            if (!gif_find_next_image(s)) {
                break;
            }
            /* Later frames may introduce transparency → need RGBA.  If we
             * started RGB24 and discover alpha mid-stream, keep RGB24 and
             * skip transparent pens (under-composite still correct). */
        }
        first = FALSE;

        if (s->disposal == 3) {
            CopyMem(s->canvas, s->backup, nbytes);
        }

        rc = gif_expand_frame_onto_canvas(s);
        if (rc != MTERROR_OK) {
            return rc;
        }

        rc = gif_push_frame(s);
        if (rc != MTERROR_OK) {
            return rc;
        }

        /* Apply disposal to prepare canvas for the next frame. */
        if (s->disposal == 2) {
            gif_clear_rect_bg(s);
        } else if (s->disposal == 3) {
            CopyMem(s->backup, s->canvas, nbytes);
        }
        prev_disposal = s->disposal;
        (void)prev_disposal;

        if (s->aborted) {
            return MTERROR_ABORTED;
        }
    }

    if (s->frame_count == 0) {
        return MTERROR_INVALID_DATA;
    }

    /* Upgrade geometry to RGBA if any GCE requested transparency. */
    if ((s->flags & GIFDF_ANY_ALPHA) && s->bpp == 3) {
        /* Already chose bpp in header from first GCE; keep consistent. */
    }

    rc = gif_write_master(s, s->frames[0].gf_Pixels);
    if (rc != MTERROR_OK) {
        return rc;
    }

    ObtainSemaphore(&s->image->mti_Lock);
    s->image->mti_FrameCount = s->frame_count;
    s->image->mti_CurrentFrame = 0;
    s->image->mti_FrameDelay = s->frames[0].gf_DelayCs;
    s->image->mti_LoopCount = s->netscape_loops;
    s->image->mti_PlayMode = MTPLAY_OFF;
    s->image->mti_AnimGeneration = 0;
    ReleaseSemaphore(&s->image->mti_Lock);

    if (s->frame_count > 1) {
        gif_transfer_frames(s);
    } else {
        gif_free_session_frames(s);
    }

    s->decoded = TRUE;
    return MTERROR_OK;
}

static void
gif_close_i(struct GifSession *s)
{
    if (s == NULL) {
        return;
    }
    if (s->canvas != NULL) {
        FreeVec(s->canvas);
        s->canvas = NULL;
    }
    if (s->backup != NULL) {
        FreeVec(s->backup);
        s->backup = NULL;
    }
    if (s->rowbuf != NULL) {
        FreeVec(s->rowbuf);
        s->rowbuf = NULL;
    }
    gif_free_session_frames(s);
}

static LONG __STDARGS__ __SAVE_DS__
gif_header(APTR session)
{
    return gif_header_i((struct GifSession *)session);
}

static LONG __STDARGS__ __SAVE_DS__
gif_decode(APTR session, struct MTDecodeRequest *req)
{
    (void)req;
    return gif_decode_i((struct GifSession *)session);
}

static VOID __STDARGS__ __SAVE_DS__
gif_abort(APTR session)
{
    struct GifSession *s;

    s = (struct GifSession *)session;
    if (s != NULL) {
        s->aborted = TRUE;
        s->flags |= GIFDF_STOP;
    }
}

static VOID __STDARGS__ __SAVE_DS__
gif_close(APTR session)
{
    gif_close_i((struct GifSession *)session);
}

struct MTDecoderIface *
GifCreateDecoder(struct MTSource *src, struct MTImage *img)
{
    struct GifSession *s;

    s = (struct GifSession *)AllocVec(sizeof(struct GifSession),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (s == NULL) {
        return NULL;
    }
    s->source = src;
    s->image = img;
    s->frames_owned = TRUE;
    s->iface.mdi_Version = MTDI_VERSION;
    s->iface.mdi_Session = s;
    s->iface.mdi_Source = src;
    s->iface.mdi_Image = img;
    s->iface.mdi_Header = gif_header;
    s->iface.mdi_Decode = gif_decode;
    s->iface.mdi_Encode = NULL;
    s->iface.mdi_Metadata = NULL;
    s->iface.mdi_Abort = gif_abort;
    s->iface.mdi_Close = gif_close;
    return &s->iface;
}

VOID
GifFreeDecoder(struct MTDecoderIface *iface)
{
    struct GifSession *s;

    if (iface == NULL) {
        return;
    }
    s = (struct GifSession *)iface->mdi_Session;
    if (s != NULL) {
        gif_close_i(s);
        FreeVec(s);
    }
}
