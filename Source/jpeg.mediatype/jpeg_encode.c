/*
 * jpeg_encode.c - libjpeg encoder for jpeg.mediatype (V51).
 *
 * Writes MTImage Fast RGB24 / RGBA32 (alpha stripped) to a DOS file
 * handle via a custom jpeg_destination_mgr (no stdio).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <setjmp.h>
#include <libraries/mediatypes.h>
#include <libraries/mtdecoder.h>
#include <libraries/mtimage.h>
#include <libraries/jpegmediatype.h>
#include <mediatypes/compiler.h>

/* jpeglib.h needs size_t (stddef) and a FILE typedef before include. */
#include <stddef.h>
#define FILE void
#undef GLOBAL
#include "jpeglib.h"
#include "jerror.h"

#include "jpeg_class.h"

#define JPEG_ENC_BUFSIZE    4096

struct JpegEncodeCtx
{
    struct jpeg_destination_mgr  dest;
    struct jpeg_compress_struct  cinfo;
    struct jpeg_error_mgr        jerr;
    jmp_buf                      jmp;
    LONG                         jmp_valid;
    BPTR                         fh;
    UBYTE                       *buf;
    ULONG                        buflen;
    LONG                         aborted;
};

extern struct ExecBase *SysBase;

static void __SAVE_DS__ jpeg_enc_error_exit(j_common_ptr cinfo);
static void __SAVE_DS__ jpeg_enc_init_dest(j_compress_ptr cinfo);
static boolean __SAVE_DS__ jpeg_enc_empty_output(j_compress_ptr cinfo);
static void __SAVE_DS__ jpeg_enc_term_dest(j_compress_ptr cinfo);

static void __SAVE_DS__
jpeg_enc_error_exit(j_common_ptr cinfo)
{
    struct JpegEncodeCtx *ctx;

    ctx = (struct JpegEncodeCtx *)cinfo->client_data;
    if (ctx != NULL && ctx->jmp_valid) {
        longjmp(ctx->jmp, 1);
    }
}

static void __SAVE_DS__
jpeg_enc_init_dest(j_compress_ptr cinfo)
{
    struct JpegEncodeCtx *ctx;

    ctx = (struct JpegEncodeCtx *)cinfo->client_data;
    ctx->dest.next_output_byte = ctx->buf;
    ctx->dest.free_in_buffer = ctx->buflen;
}

static boolean __SAVE_DS__
jpeg_enc_empty_output(j_compress_ptr cinfo)
{
    struct JpegEncodeCtx *ctx;
    LONG n;

    ctx = (struct JpegEncodeCtx *)cinfo->client_data;
    if (ctx->aborted || ctx->fh == 0) {
        return FALSE;
    }
    n = Write(ctx->fh, ctx->buf, (LONG)ctx->buflen);
    if (n < 0 || (ULONG)n != ctx->buflen) {
        return FALSE;
    }
    ctx->dest.next_output_byte = ctx->buf;
    ctx->dest.free_in_buffer = ctx->buflen;
    return TRUE;
}

static void __SAVE_DS__
jpeg_enc_term_dest(j_compress_ptr cinfo)
{
    struct JpegEncodeCtx *ctx;
    ULONG datacount;
    LONG n;

    ctx = (struct JpegEncodeCtx *)cinfo->client_data;
    datacount = ctx->buflen - (ULONG)ctx->dest.free_in_buffer;
    if (datacount > 0 && ctx->fh != 0 && !ctx->aborted) {
        n = Write(ctx->fh, ctx->buf, (LONG)datacount);
        if (n < 0 || (ULONG)n != datacount) {
            ERREXIT(cinfo, JERR_FILE_WRITE);
        }
    }
}

/*
 * Encode img into fh.  attrs may carry MTJPEG_Quality (1..100) and
 * MTJPEG_Progressive.  Returns MTERROR_*.
 */
LONG
JpegEncodeImageA(struct MTImage *img, BPTR fh, struct TagItem *attrs)
{
    struct JpegEncodeCtx *ctx;
    ULONG y;
    ULONG w;
    ULONG h;
    ULONG quality;
    LONG progressive;
    LONG rc;
    JSAMPROW rowptr[1];
    UBYTE *src;
    UBYTE *rowbuf;
    ULONG src_bpp;
    ULONG x;

    if (img == NULL || fh == 0) {
        return MTERROR_PARAM_INVALID;
    }
    if (img->mti_Master == NULL || img->mti_Width == 0 ||
        img->mti_ReadyRows == 0) {
        return MTERROR_NOTREADY;
    }
    if (img->mti_PixFmt != MTPF_RGB24 && img->mti_PixFmt != MTPF_RGBA32 &&
        img->mti_PixFmt != MTPF_ARGB32) {
        return MTERROR_NOT_AVAILABLE;
    }

    w = img->mti_Width;
    h = img->mti_ReadyRows;
    if (h > img->mti_Height && img->mti_Height > 0) {
        h = img->mti_Height;
    }
    src_bpp = (img->mti_PixFmt == MTPF_RGB24) ? 3UL : 4UL;

    quality = GetTagData(MTJPEG_Quality, 75, attrs);
    if (quality < 1) {
        quality = 1;
    }
    if (quality > 100) {
        quality = 100;
    }
    progressive = (LONG)GetTagData(MTJPEG_Progressive, FALSE, attrs);

    ctx = (struct JpegEncodeCtx *)AllocVec(sizeof(struct JpegEncodeCtx),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (ctx == NULL) {
        return MTERROR_NO_MEMORY;
    }
    ctx->buflen = JPEG_ENC_BUFSIZE;
    ctx->buf = (UBYTE *)AllocVec(ctx->buflen, MEMF_PUBLIC);
    if (ctx->buf == NULL) {
        FreeVec(ctx);
        return MTERROR_NO_MEMORY;
    }
    /* RGB output row (alpha stripped when source has 4 bytes/pixel). */
    rowbuf = (UBYTE *)AllocVec(w * 3UL + 16UL, MEMF_PUBLIC);
    if (rowbuf == NULL) {
        FreeVec(ctx->buf);
        FreeVec(ctx);
        return MTERROR_NO_MEMORY;
    }

    ctx->fh = fh;
    ctx->cinfo.err = jpeg_std_error(&ctx->jerr);
    ctx->jerr.error_exit = jpeg_enc_error_exit;
    ctx->cinfo.client_data = ctx;

    ctx->jmp_valid = TRUE;
    if (setjmp(ctx->jmp) != 0) {
        jpeg_destroy_compress(&ctx->cinfo);
        FreeVec(rowbuf);
        FreeVec(ctx->buf);
        FreeVec(ctx);
        return MTERROR_COULDNT_SAVE;
    }

    jpeg_create_compress(&ctx->cinfo);

    ctx->dest.init_destination = jpeg_enc_init_dest;
    ctx->dest.empty_output_buffer = jpeg_enc_empty_output;
    ctx->dest.term_destination = jpeg_enc_term_dest;
    ctx->cinfo.dest = &ctx->dest;

    ctx->cinfo.image_width = (JDIMENSION)w;
    ctx->cinfo.image_height = (JDIMENSION)h;
    ctx->cinfo.input_components = 3;
    ctx->cinfo.in_color_space = JCS_RGB;
    jpeg_set_defaults(&ctx->cinfo);
    jpeg_set_quality(&ctx->cinfo, (int)quality, TRUE);
    if (progressive) {
        jpeg_simple_progression(&ctx->cinfo);
    }

    jpeg_start_compress(&ctx->cinfo, TRUE);
    rowptr[0] = rowbuf;
    while (ctx->cinfo.next_scanline < ctx->cinfo.image_height) {
        if (ctx->aborted) {
            jpeg_destroy_compress(&ctx->cinfo);
            FreeVec(rowbuf);
            FreeVec(ctx->buf);
            FreeVec(ctx);
            return MTERROR_ABORTED;
        }
        y = (ULONG)ctx->cinfo.next_scanline;
        src = (UBYTE *)img->mti_Master + y * w * src_bpp;
        if (src_bpp == 3) {
            rowptr[0] = src;
        } else if (img->mti_PixFmt == MTPF_ARGB32) {
            for (x = 0; x < w; x++) {
                rowbuf[x * 3 + 0] = src[x * 4 + 1];
                rowbuf[x * 3 + 1] = src[x * 4 + 2];
                rowbuf[x * 3 + 2] = src[x * 4 + 3];
            }
            rowptr[0] = rowbuf;
        } else {
            /* RGBA32 */
            for (x = 0; x < w; x++) {
                rowbuf[x * 3 + 0] = src[x * 4 + 0];
                rowbuf[x * 3 + 1] = src[x * 4 + 1];
                rowbuf[x * 3 + 2] = src[x * 4 + 2];
            }
            rowptr[0] = rowbuf;
        }
        if (jpeg_write_scanlines(&ctx->cinfo, rowptr, 1) != 1) {
            jpeg_destroy_compress(&ctx->cinfo);
            FreeVec(rowbuf);
            FreeVec(ctx->buf);
            FreeVec(ctx);
            return MTERROR_COULDNT_SAVE;
        }
    }
    jpeg_finish_compress(&ctx->cinfo);
    jpeg_destroy_compress(&ctx->cinfo);

    FreeVec(rowbuf);
    FreeVec(ctx->buf);
    FreeVec(ctx);
    rc = MTERROR_OK;
    return rc;
}
