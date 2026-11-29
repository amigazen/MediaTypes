/*
 * mt_builtin.c - Built-in MediaType registrations for MVP testing.
 *
 * Ensures image/png, image/jpeg, image/gif, image/webp,
 * image/svg+xml, picture.datatype bridges (ILBM/BMP via pictdt),
 * and multiplex containers (mp4 / mkv / ogg / mpegts)
 * resolve even before descriptors are installed under DEVS:MediaTypes.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <mediatypes/mt_amiga.h>
#include <proto/alib.h>
#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/capabilityclass.h>
#include <libraries/mtinterface.h>
#include <mediatypes/mt_internal.h>

/*
 * Classic DTDesc mask: one WORD per file byte; value is the expected
 * unsigned byte (or -1 for don't-care). PNG signature 89 50 4E 47 0D 0A 1A 0A.
 */
static WORD png_mask[] = {
    0x0089, 0x0050, 0x004E, 0x0047,
    0x000D, 0x000A, 0x001A, 0x000A
};

/* JPEG / JFIF: FF D8 FF */
static WORD jpeg_mask[] = {
    0x00FF, 0x00D8, 0x00FF
};

/* GIF87a / GIF89a: 'G' 'I' 'F' '8' */
static WORD gif_mask[] = {
    0x0047, 0x0049, 0x0046, 0x0038
};

/* WebP: 'R' 'I' 'F' 'F' .... 'W' 'E' 'B' 'P' */
static WORD webp_mask[] = {
    0x0052, 0x0049, 0x0046, 0x0046,
    (WORD)-1, (WORD)-1, (WORD)-1, (WORD)-1,
    0x0057, 0x0045, 0x0042, 0x0050
};

/* IFF ILBM: 'F' 'O' 'R' 'M' .... 'I' 'L' 'B' 'M' */
static WORD ilbm_mask[] = {
    0x0046, 0x004F, 0x0052, 0x004D,
    (WORD)-1, (WORD)-1, (WORD)-1, (WORD)-1,
    0x0049, 0x004C, 0x0042, 0x004D
};

/* Windows BMP: 'B' 'M' */
static WORD bmp_mask[] = {
    0x0042, 0x004D
};

/*
 * ISO BMFF / MP4 / MOV: big-endian size (don't-care) then 'f' 't' 'y' 'p'.
 * Brands (isom/mp41/avc1/qt  /iso2/…) live past the fixed mask.
 */
static WORD mp4_mask[] = {
    (WORD)-1, (WORD)-1, (WORD)-1, (WORD)-1,
    0x0066, 0x0074, 0x0079, 0x0070
};

/* Matroska / WebM EBML header */
static WORD mkv_mask[] = {
    0x001A, 0x0045, 0x00DF, 0x00A3
};

/* OggS */
static WORD ogg_mask[] = {
    0x004F, 0x0067, 0x0067, 0x0053
};

/*
 * SVG has no fixed magic bytes (may start with whitespace, BOM, <?xml,
 * or <svg).  Built-in sniff uses mtn_Function with MaskLen 0 on the
 * ASCII list: scan the probe buffer for a case-insensitive "<svg".
 */
/*
 * MPEG audio frame sync (after optional ID3v2).  Top 11 bits = 1s;
 * layer bits must not be 00 (reserved).
 *
 * Only accept a sync at the logical start of the audio (byte 0 or
 * immediately after ID3v2), with a tiny leading-junk window.  Scanning
 * kilobytes of payload false-matches PNG/JPEG IDAT entropy (0xFFEx) and
 * steals image/* away from png/jpeg.mediatype.
 */
static ULONG
mt_builtin_mp3_sniff(struct MTHookContext *ctx)
{
    UBYTE *buf;
    ULONG len;
    ULONG i;
    ULONG start;
    ULONG limit;

    if (ctx == NULL || ctx->mthc_Buffer == NULL) {
        return FALSE;
    }
    buf = (UBYTE *)ctx->mthc_Buffer;
    len = ctx->mthc_BufferLength;
    if (len < 4) {
        return FALSE;
    }
    /* Known non-MP3 magics - never claim these. */
    if (buf[0] == 0x89 && buf[1] == 0x50) { /* PNG */
        return FALSE;
    }
    if (buf[0] == 0xFF && buf[1] == 0xD8) { /* JPEG SOI */
        return FALSE;
    }
    if (buf[0] == 'G' && buf[1] == 'I' && buf[2] == 'F') {
        return FALSE;
    }
    if (buf[0] == 'R' && buf[1] == 'I' && buf[2] == 'F' && buf[3] == 'F') {
        return FALSE;
    }
    if (buf[0] == 'O' && buf[1] == 'g' && buf[2] == 'g' && buf[3] == 'S') {
        return FALSE;
    }

    start = 0;
    if (len >= 10 && buf[0] == 'I' && buf[1] == 'D' && buf[2] == '3') {
        ULONG id3len;

        id3len = ((ULONG)(buf[6] & 0x7F) << 21) |
                 ((ULONG)(buf[7] & 0x7F) << 14) |
                 ((ULONG)(buf[8] & 0x7F) << 7) |
                 ((ULONG)(buf[9] & 0x7F));
        start = 10 + id3len;
        if (start + 4 > len) {
            return FALSE; /* truncated ID3 - do not hunt inside random bytes */
        }
    }
    /* At most 32 bytes of junk before the first frame (not 8KB of payload). */
    limit = start + 32;
    if (limit + 1 > len) {
        limit = (len >= 1) ? (len - 1) : 0;
    }
    for (i = start; i < limit; i++) {
        if (buf[i] == 0xFF && (buf[i + 1] & 0xE0) == 0xE0) {
            /* Reject layer=00 (reserved). */
            if ((buf[i + 1] & 0x06) != 0) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

/*
 * MPEG-TS: sync byte 0x47 every 188 bytes.  A 1-byte mask alone steals
 * GIF87a/GIF89a ('G'...).  Function sniffer requires a second sync when
 * the probe is long enough, and always rejects GIF.
 */
static ULONG
mt_builtin_mpegts_sniff(struct MTHookContext *ctx)
{
    UBYTE *buf;
    ULONG len;

    if (ctx == NULL || ctx->mthc_Buffer == NULL) {
        return FALSE;
    }
    buf = (UBYTE *)ctx->mthc_Buffer;
    len = ctx->mthc_BufferLength;
    if (len < 1 || buf[0] != 0x47) {
        return FALSE;
    }
    if (len >= 6 && buf[1] == 'I' && buf[2] == 'F' && buf[3] == '8') {
        return FALSE;
    }
    if (len >= 189) {
        return (buf[188] == 0x47) ? TRUE : FALSE;
    }
    return FALSE;
}

static ULONG
mt_builtin_svg_sniff(struct MTHookContext *ctx)
{
    STRPTR buf;
    ULONG len;
    ULONG i;

    if (ctx == NULL || ctx->mthc_Buffer == NULL) {
        return FALSE;
    }
    buf = ctx->mthc_Buffer;
    len = ctx->mthc_BufferLength;
    if (len < 4) {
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

static void
mt_builtin_add_iface(struct MediaType *mt, ULONG id, UWORD ver, UWORD flags)
{
    struct MTIfaceEntry *ie;

    ie = (struct MTIfaceEntry *)AllocMem(sizeof(struct MTIfaceEntry),
        MEMF_CLEAR);
    if (ie == NULL) {
        return;
    }
    ie->mie_ID = id;
    ie->mie_Version = ver;
    ie->mie_Flags = flags;
    AddTail(&mt->mtn_IfaceList, (struct Node *)ie);
}

static void
mt_builtin_add_write(struct MediaType *mt, STRPTR mime, ULONG wflags)
{
    struct MTCapability *cap;
    struct MTWriteCapability *wf;
    STRPTR mimeCopy;
    ULONG mlen;

    if (mt == NULL || mime == NULL) {
        return;
    }
    /*
     * MTCapabilityFreeMediaType FreeMem's mwc_MIME — must be heap, never
     * a static literal (Expunge used to guru on "image/png").
     */
    mlen = MT_StrLen(mime);
    mimeCopy = (STRPTR)AllocMem(mlen + 1, MEMF_PUBLIC);
    if (mimeCopy == NULL) {
        return;
    }
    CopyMem(mime, mimeCopy, mlen + 1);

    cap = (struct MTCapability *)AllocMem(sizeof(struct MTCapability),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (cap == NULL) {
        FreeMem(mimeCopy, mlen + 1);
        return;
    }
    NewList(&cap->mc_WriteFormats);
    cap->mc_MethodID = MTM_WRITE;
    cap->mc_Flags = MTCF_NATIVE_FORMAT | MTCF_RUNTIME;
    wf = (struct MTWriteCapability *)AllocMem(sizeof(struct MTWriteCapability),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (wf == NULL) {
        FreeMem(cap, sizeof(struct MTCapability));
        FreeMem(mimeCopy, mlen + 1);
        return;
    }
    wf->mwc_Flags = MWCF_NATIVE | wflags;
    wf->mwc_GroupID = GID_PICTURE;
    wf->mwc_MIME = mimeCopy;
    AddTail(&cap->mc_WriteFormats, (struct Node *)wf);
    AddTail(&mt->mtn_CapabilityList, (struct Node *)cap);
}

static void
mt_builtin_picture_ifaces(struct MediaType *mt, BOOL segments)
{
    mt_builtin_add_iface(mt, MTIID_PICTURE, MTIV_PICTURE, 0);
    mt_builtin_add_iface(mt, MTIID_DECODER, MTIV_DECODER, 0);
    mt_builtin_add_iface(mt, MTIID_METADATA, MTIV_METADATA, 0);
    mt_builtin_add_iface(mt, MTIID_ENGINE, MTIV_ENGINE, MTIEF_NATIVE);
    if (segments) {
        mt_builtin_add_iface(mt, MTIID_SEGMENTS, MTIV_SEGMENTS, 0);
    }
    mt->mtn_Flags |= MTNF_IFACE_EXPLICIT;
}

static struct MediaType *
mt_builtin_alloc_ex(CONST_STRPTR name, CONST_STRPTR base, ULONG id,
    WORD *mask, ULONG masklen, UWORD pri, ULONG group, ULONG ifaces)
{
    struct MediaType *mt;
    struct MediaTypeHeader *hdr;

    mt = (struct MediaType *)AllocMem(sizeof(struct MediaType) +
        sizeof(struct MediaTypeHeader), MEMF_CLEAR);
    if (mt == NULL) {
        return NULL;
    }
    mt->mtn_Length = sizeof(struct MediaType) + sizeof(struct MediaTypeHeader);
    hdr = (struct MediaTypeHeader *)((UBYTE *)mt + sizeof(struct MediaType));
    hdr->mth_Name = (STRPTR)name;
    hdr->mth_BaseName = (STRPTR)base;
    hdr->mth_Pattern = NULL;
    hdr->mth_Mask = mask;
    hdr->mth_MaskLen = (WORD)masklen;
    hdr->mth_GroupID = group;
    hdr->mth_ID = id;
    hdr->mth_Flags = MTF_BINARY;
    hdr->mth_Priority = pri;

    mt->mtn_Header = hdr;
    NewList(&mt->mtn_ToolList);
    NewList(&mt->mtn_MimeList);
    NewList(&mt->mtn_CapabilityList);
    NewList(&mt->mtn_IfaceList);
    mt->mtn_Interfaces = ifaces;
    return mt;
}

static struct MediaType *
mt_builtin_alloc(CONST_STRPTR name, CONST_STRPTR base, ULONG id,
    WORD *mask, ULONG masklen, UWORD pri)
{
    return mt_builtin_alloc_ex(name, base, id, mask, masklen, pri,
        GID_PICTURE,
        MTI_IDENTITY | MTI_SOURCE | MTI_PRESENTATION | MTI_METADATA);
}

void
MTRegisterBuiltins(struct MediaTypesLib *mtl)
{
    struct MediaType *mt;

    if (mtl == NULL || mtl->mtl_Token == NULL) {
        return;
    }

    if (MTMimeFind(mtl, "image/png") == NULL) {
        mt = mt_builtin_alloc("PNG Image", "png", MAKE_ID('P','N','G',' '),
            png_mask, 8, 20);
        if (mt != NULL) {
            /*
             * Header lives in the MediaType allocation and mtn_Length
             * covers both, so MTRegistryFree releases it.
             */
            mt_builtin_picture_ifaces(mt, TRUE);
            mt_builtin_add_write(mt, "image/png",
                MWCF_PRODUCES_SCANLINES | MWCF_CONSUMES_SCANLINES);
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "image/png");
            MTMimeAddAlias(mtl, mt, "image/x-png");
        }
    }

    if (MTMimeFind(mtl, "image/jpeg") == NULL) {
        mt = mt_builtin_alloc("JPEG Image", "jpeg", MAKE_ID('J','P','E','G'),
            jpeg_mask, 3, 20);
        if (mt != NULL) {
            mt_builtin_picture_ifaces(mt, TRUE);
            mt_builtin_add_write(mt, "image/jpeg",
                MWCF_LOSSY | MWCF_PROGRESSIVE |
                MWCF_PRODUCES_SCANLINES | MWCF_CONSUMES_SCANLINES);
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "image/jpeg");
            MTMimeAddAlias(mtl, mt, "image/jpg");
            MTMimeAddAlias(mtl, mt, "image/pjpeg");
        }
    }

    if (MTMimeFind(mtl, "image/gif") == NULL) {
        mt = mt_builtin_alloc("GIF Image", "gif", MAKE_ID('G','I','F',' '),
            gif_mask, 4, 20);
        if (mt != NULL) {
            /* Decode-only MVP (first frame); no MTM_WRITE yet. */
            mt_builtin_picture_ifaces(mt, TRUE);
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "image/gif");
        }
    }

    if (MTMimeFind(mtl, "image/webp") == NULL) {
        mt = mt_builtin_alloc("WebP Image", "webp", MAKE_ID('W','E','B','P'),
            webp_mask, 12, 20);
        if (mt != NULL) {
            /* Decode-only MVP (lossy + lossless stills); no MTM_WRITE yet. */
            mt_builtin_picture_ifaces(mt, TRUE);
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "image/webp");
        }
    }

    if (MTMimeFind(mtl, "image/svg+xml") == NULL) {
        mt = mt_builtin_alloc("SVG Image", "svg", MAKE_ID('S','V','G',' '),
            NULL, 0, 15);
        if (mt != NULL) {
            /* Decode-only MVP (vector → RGB24); ASCII sniffer. */
            mt->mtn_Header->mth_Flags = MTF_ASCII;
            mt->mtn_Function = mt_builtin_svg_sniff;
            mt->mtn_Flags |= MTNF_SCALABLE;
            mt_builtin_picture_ifaces(mt, FALSE);
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_ASCIIList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "image/svg+xml");
            MTMimeAddAlias(mtl, mt, "image/svg");
        }
    }

    /*
     * picture.datatype bridge (pictdt.mediatype).  Priority below the
     * native codecs so PNG/JPEG/GIF/WebP still win when both match.
     */
    if (MTMimeFind(mtl, "image/x-ilbm") == NULL) {
        mt = mt_builtin_alloc("ILBM Image", "pictdt", MAKE_ID('I','L','B','M'),
            ilbm_mask, 12, 5);
        if (mt != NULL) {
            mt->mtn_Header->mth_Flags = MTF_IFF;
            mt_builtin_picture_ifaces(mt, FALSE);
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_IFFList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "image/x-ilbm");
            MTMimeAddAlias(mtl, mt, "image/iff");
        }
    }

    if (MTMimeFind(mtl, "image/bmp") == NULL) {
        mt = mt_builtin_alloc("BMP Image", "pictdt", MAKE_ID('B','M','P',' '),
            bmp_mask, 2, 5);
        if (mt != NULL) {
            mt_builtin_picture_ifaces(mt, FALSE);
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "image/bmp");
            MTMimeAddAlias(mtl, mt, "image/x-bmp");
        }
    }

    /*
     * ISO BMFF multiplex container (mp4.mediatype).  Enumerates tracks via
     * MTM_GETCONTAINERINFO; sample demux / decode belongs to FastForward.
     */
    if (MTMimeFind(mtl, "video/mp4") == NULL) {
        mt = mt_builtin_alloc_ex("MP4 Container", "mp4",
            MAKE_ID('M','P','4',' '),
            mp4_mask, 8, 20, GID_MOVIE,
            MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_CONTAINER);
        if (mt != NULL) {
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "video/mp4");
            MTMimeAddAlias(mtl, mt, "audio/mp4");
            MTMimeAddAlias(mtl, mt, "application/mp4");
            MTMimeAddAlias(mtl, mt, "video/quicktime");
        }
    }

    if (MTMimeFind(mtl, "video/x-matroska") == NULL) {
        mt = mt_builtin_alloc_ex("Matroska Container", "mkv",
            MAKE_ID('M','K','V',' '),
            mkv_mask, 4, 20, GID_MOVIE,
            MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_CONTAINER);
        if (mt != NULL) {
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "video/x-matroska");
            MTMimeAddAlias(mtl, mt, "audio/x-matroska");
            MTMimeAddAlias(mtl, mt, "video/webm");
            MTMimeAddAlias(mtl, mt, "audio/webm");
        }
    }

    if (MTMimeFind(mtl, "application/ogg") == NULL) {
        mt = mt_builtin_alloc_ex("Ogg Container", "ogg",
            MAKE_ID('O','g','g','S'),
            ogg_mask, 4, 20, GID_MOVIE,
            MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_CONTAINER);
        if (mt != NULL) {
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "application/ogg");
            MTMimeAddAlias(mtl, mt, "audio/ogg");
            MTMimeAddAlias(mtl, mt, "video/ogg");
        }
    }

    if (MTMimeFind(mtl, "video/mp2t") == NULL) {
        mt = mt_builtin_alloc_ex("MPEG-TS Container", "mpegts",
            MAKE_ID('M','P','2','T'),
            NULL, 0, 10, GID_MOVIE,
            MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_CONTAINER);
        if (mt != NULL) {
            /* MaskLen 0 + function — see mt_builtin_mpegts_sniff. */
            mt->mtn_Function = mt_builtin_mpegts_sniff;
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "video/mp2t");
            MTMimeAddAlias(mtl, mt, "video/MP2T");
            MTMimeAddAlias(mtl, mt, "video/mpegts");
        }
    }

    /*
     * MPEG audio (mp3.mediatype) — soundtrack; mpega.library decode.
     * Function sniffer on both lists: bare frames are binary (0xFF…);
     * ID3v2-prefixed files look ASCII and only walk t_ASCIIList.
     */
    if (MTMimeFind(mtl, "audio/mpeg") == NULL) {
        mt = mt_builtin_alloc_ex("MPEG Audio", "mp3",
            MAKE_ID('M','P','3',' '),
            NULL, 0, 20, GID_SOUND,
            MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_TIMELINE);
        if (mt != NULL) {
            mt->mtn_Function = mt_builtin_mp3_sniff;
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_BinaryList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
            MTMimeAddAlias(mtl, mt, "audio/mpeg");
            MTMimeAddAlias(mtl, mt, "audio/mp3");
            MTMimeAddAlias(mtl, mt, "audio/x-mpeg");
            MTMimeAddAlias(mtl, mt, "audio/mpeg3");
        }
        mt = mt_builtin_alloc_ex("MPEG Audio", "mp3",
            MAKE_ID('M','P','3','A'),
            NULL, 0, 20, GID_SOUND,
            MTI_IDENTITY | MTI_SOURCE | MTI_METADATA | MTI_TIMELINE);
        if (mt != NULL) {
            mt->mtn_Header->mth_Flags = MTF_ASCII;
            mt->mtn_Function = mt_builtin_mp3_sniff;
            ObtainSemaphore(&mtl->mtl_Token->t_Lock);
            AddHead(&mtl->mtl_Token->t_ASCIIList, (struct Node *)mt);
            ReleaseSemaphore(&mtl->mtl_Token->t_Lock);
        }
    }
}
