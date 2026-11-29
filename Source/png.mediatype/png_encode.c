/*
 * png_encode.c - libpng encoder for png.mediatype (V51).
 *
 * Writes MTImage Fast RGB24 / RGBA32 to a DOS file handle (MTM_WRITE /
 * mdi_Encode with MERF_FILEHANDLE).  No stdio; custom png_write_fn.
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
#include <libraries/pngmediatype.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#include "png.h"
#include "mt_png_pragmas.h"
#include "png_class.h"

struct PngEncodeCtx
{
    BPTR        fh;
    LONG        aborted;
    jmp_buf     jmp;
    LONG        jmp_valid;
};

extern struct ExecBase *SysBase;

static void * __SAVE_DS__ png_enc_malloc(png_structp png, png_alloc_size_t size);
static void __SAVE_DS__ png_enc_free(png_structp png, void *ptr);
static void __SAVE_DS__ png_enc_write(png_structp png, png_bytep data,
    png_size_t length);
static void __SAVE_DS__ png_enc_flush(png_structp png);
static void __SAVE_DS__ png_enc_error(png_structp png, png_const_charp msg);

static void * __SAVE_DS__
png_enc_malloc(png_structp png, png_alloc_size_t size)
{
    ULONG *blk;

    (void)png;
    if (size == 0 || size > 0x00FFFFFFUL) {
        return NULL;
    }
    blk = (ULONG *)AllocVec((ULONG)size + sizeof(ULONG),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (blk == NULL) {
        return NULL;
    }
    blk[0] = (ULONG)size + sizeof(ULONG);
    return (void *)(blk + 1);
}

static void __SAVE_DS__
png_enc_free(png_structp png, void *ptr)
{
    ULONG *blk;

    (void)png;
    if (ptr == NULL) {
        return;
    }
    blk = ((ULONG *)ptr) - 1;
    FreeVec(blk);
}

static void __SAVE_DS__
png_enc_write(png_structp png, png_bytep data, png_size_t length)
{
    struct PngEncodeCtx *ctx;
    LONG n;

    ctx = (struct PngEncodeCtx *)png_get_io_ptr(png);
    if (ctx == NULL || ctx->fh == 0 || ctx->aborted) {
        png_error(png, "write abort");
    }
    n = Write(ctx->fh, data, (LONG)length);
    if (n < 0 || (ULONG)n != (ULONG)length) {
        png_error(png, "write failed");
    }
}

static void __SAVE_DS__
png_enc_flush(png_structp png)
{
    (void)png;
}

static void __SAVE_DS__
png_enc_error(png_structp png, png_const_charp msg)
{
    struct PngEncodeCtx *ctx;

    (void)msg;
    ctx = (struct PngEncodeCtx *)png_get_error_ptr(png);
    if (ctx != NULL && ctx->jmp_valid) {
        longjmp(ctx->jmp, 1);
    }
}

/*
 * Encode img into fh.  attrs may carry MTPNG_ZLevel (0..9).
 * Returns MTERROR_*.
 */
LONG
PngEncodeImageA(struct MTImage *img, BPTR fh, struct TagItem *attrs)
{
    struct PngEncodeCtx ctx;
    png_structp png;
    png_infop info;
    ULONG y;
    ULONG w;
    ULONG h;
    ULONG bpp;
    ULONG stride;
    ULONG zlevel;
    int color_type;
    UBYTE *row;

    if (img == NULL || fh == 0) {
        return MTERROR_PARAM_INVALID;
    }
    if (img->mti_Master == NULL || img->mti_Width == 0 ||
        img->mti_ReadyRows == 0) {
        return MTERROR_NOTREADY;
    }
    if (img->mti_PixFmt != MTPF_RGB24 && img->mti_PixFmt != MTPF_RGBA32) {
        return MTERROR_NOT_AVAILABLE;
    }

    w = img->mti_Width;
    h = img->mti_ReadyRows;
    if (h > img->mti_Height && img->mti_Height > 0) {
        h = img->mti_Height;
    }
    bpp = (img->mti_PixFmt == MTPF_RGBA32) ? 4UL : 3UL;
    stride = w * bpp;
    color_type = (bpp == 4) ? PNG_COLOR_TYPE_RGB_ALPHA : PNG_COLOR_TYPE_RGB;

    zlevel = GetTagData(MTPNG_ZLevel, 6, attrs);
    if (zlevel > 9) {
        zlevel = 9;
    }

    MT_Clear(&ctx, sizeof(ctx));
    ctx.fh = fh;

    png = png_create_write_struct_2(PNG_LIBPNG_VER_STRING, &ctx,
        png_enc_error, NULL, &ctx, png_enc_malloc, png_enc_free);
    if (png == NULL) {
        return MTERROR_NO_MEMORY;
    }
    info = png_create_info_struct(png);
    if (info == NULL) {
        png_destroy_write_struct(&png, NULL);
        return MTERROR_NO_MEMORY;
    }

    ctx.jmp_valid = TRUE;
    if (setjmp(ctx.jmp) != 0) {
        png_destroy_write_struct(&png, &info);
        return MTERROR_COULDNT_SAVE;
    }

    png_set_write_fn(png, &ctx, png_enc_write, png_enc_flush);
    png_set_compression_level(png, (int)zlevel);
    png_set_IHDR(png, info, (png_uint_32)w, (png_uint_32)h, 8, color_type,
        PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
    png_write_info(png, info);

    for (y = 0; y < h; y++) {
        if (ctx.aborted) {
            png_destroy_write_struct(&png, &info);
            return MTERROR_ABORTED;
        }
        row = (UBYTE *)img->mti_Master + y * stride;
        png_write_row(png, row);
    }
    png_write_end(png, info);
    png_destroy_write_struct(&png, &info);
    return MTERROR_OK;
}
