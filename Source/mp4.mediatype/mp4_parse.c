/*
 * mp4_parse.c - Light ISO BMFF (ftyp/moov/trak) enumerator.
 *
 * Walks top-level boxes for ftyp + moov, then each trak's tkhd/mdia
 * (mdhd, hdlr, stsd).  No sample tables, no fragment (moof) timeline —
 * FastForward owns demux clocks later.
 *
 * MEMORY sources are parsed in place (Peek, no Consume).  FILE/stream
 * sources are copied into a heap spool up to MP4_SPOOL_MAX so moov-at-end
 * still works without a seek API on MTSource.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <mediatypes/mt_amiga.h>
#include <proto/intuition.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/mtsource.h>
#include <proto/mediatypes.h>

#include "mp4_class.h"

#define FOURCC(a,b,c,d) \
    ((((ULONG)(a))<<24)|(((ULONG)(b))<<16)|(((ULONG)(c))<<8)|((ULONG)(d)))

static ULONG
mp4_be16(const UBYTE *p)
{
    return ((ULONG)p[0] << 8) | (ULONG)p[1];
}

static ULONG
mp4_be32(const UBYTE *p)
{
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) |
           ((ULONG)p[2] << 8) | (ULONG)p[3];
}

/*
 * Read a 64-bit big-endian size; Amiga ULONG path clamps to 0xFFFFFFFF
 * (boxes larger than that are skipped as opaque).
 */
static ULONG
mp4_box_size(const UBYTE *p, ULONG avail, ULONG *hdr)
{
    ULONG size;

    if (avail < 8) {
        return 0;
    }
    size = mp4_be32(p);
    *hdr = 8;
    if (size == 1) {
        if (avail < 16) {
            return 0;
        }
        /* High 32 bits must be 0 for our ULONG path. */
        if (mp4_be32(p + 8) != 0) {
            return 0;
        }
        size = mp4_be32(p + 12);
        *hdr = 16;
    } else if (size == 0) {
        size = avail; /* extends to end of buffer */
    }
    if (size < *hdr || size > avail) {
        return 0;
    }
    return size;
}

static VOID
mp4_fourcc_str(ULONG fcc, char *out)
{
    out[0] = (char)((fcc >> 24) & 0xFF);
    out[1] = (char)((fcc >> 16) & 0xFF);
    out[2] = (char)((fcc >> 8) & 0xFF);
    out[3] = (char)(fcc & 0xFF);
    out[4] = '\0';
}

static VOID
mp4_set_mime(struct Mp4Track *tr)
{
    if (tr->mt_Handler == FOURCC('v','i','d','e')) {
        if (tr->mt_Codec == FOURCC('a','v','c','1') ||
            tr->mt_Codec == FOURCC('a','v','c','3')) {
            Strncpy(tr->mt_Mime, "video/H264", sizeof(tr->mt_Mime));
        } else if (tr->mt_Codec == FOURCC('h','e','v','1') ||
                   tr->mt_Codec == FOURCC('h','v','c','1')) {
            Strncpy(tr->mt_Mime, "video/H265", sizeof(tr->mt_Mime));
        } else if (tr->mt_Codec == FOURCC('a','v','0','1')) {
            Strncpy(tr->mt_Mime, "video/AV1", sizeof(tr->mt_Mime));
        } else if (tr->mt_Codec == FOURCC('v','p','0','9')) {
            Strncpy(tr->mt_Mime, "video/VP9", sizeof(tr->mt_Mime));
        } else {
            Strncpy(tr->mt_Mime, "video/mp4", sizeof(tr->mt_Mime));
        }
    } else if (tr->mt_Handler == FOURCC('s','o','u','n')) {
        if (tr->mt_Codec == FOURCC('m','p','4','a')) {
            Strncpy(tr->mt_Mime, "audio/mp4", sizeof(tr->mt_Mime));
        } else if (tr->mt_Codec == FOURCC('O','p','u','s')) {
            Strncpy(tr->mt_Mime, "audio/opus", sizeof(tr->mt_Mime));
        } else if (tr->mt_Codec == FOURCC('a','c','-','3')) {
            Strncpy(tr->mt_Mime, "audio/ac3", sizeof(tr->mt_Mime));
        } else {
            Strncpy(tr->mt_Mime, "audio/mp4", sizeof(tr->mt_Mime));
        }
    } else if (tr->mt_Handler == FOURCC('s','b','t','l') ||
               tr->mt_Handler == FOURCC('s','u','b','t') ||
               tr->mt_Handler == FOURCC('t','e','x','t')) {
        Strncpy(tr->mt_Mime, "application/ttml+xml", sizeof(tr->mt_Mime));
    } else {
        Strncpy(tr->mt_Mime, "application/octet-stream", sizeof(tr->mt_Mime));
    }
}

static VOID
mp4_set_name(struct Mp4Track *tr, ULONG index)
{
    char h[5];
    char c[5];
    char *p;
    char digits[12];
    int nd;
    ULONG v;

    mp4_fourcc_str(tr->mt_Handler, h);
    mp4_fourcc_str(tr->mt_Codec, c);

    /* trak.<idx>.<handler>.<codec> into fixed mt_Name[] */
    Strncpy(tr->mt_Name, "trak.", sizeof(tr->mt_Name));
    p = tr->mt_Name + 5;
    v = index;
    nd = 0;
    if (v == 0) {
        digits[nd++] = '0';
    } else {
        while (v > 0 && nd < 10) {
            digits[nd++] = (char)('0' + (v % 10));
            v /= 10;
        }
    }
    while (nd > 0) {
        nd--;
        *p++ = digits[nd];
    }
    *p++ = '.';
    *p++ = h[0];
    *p++ = h[1];
    *p++ = h[2];
    *p++ = h[3];
    *p++ = '.';
    *p++ = c[0];
    *p++ = c[1];
    *p++ = c[2];
    *p++ = c[3];
    *p = '\0';
}

/* Find first child box of type inside [data, data+len). */
static const UBYTE *
mp4_find_box(const UBYTE *data, ULONG len, ULONG want, ULONG *out_size,
    ULONG *out_hdr)
{
    ULONG off;

    off = 0;
    while (off + 8 <= len) {
        ULONG hdr;
        ULONG size;
        ULONG type;

        size = mp4_box_size(data + off, len - off, &hdr);
        if (size == 0) {
            return NULL;
        }
        type = mp4_be32(data + off + 4);
        if (type == want) {
            if (out_size) {
                *out_size = size;
            }
            if (out_hdr) {
                *out_hdr = hdr;
            }
            return data + off;
        }
        off += size;
    }
    return NULL;
}

static VOID
mp4_parse_stsd(const UBYTE *box, ULONG size, ULONG hdr, struct Mp4Track *tr)
{
    const UBYTE *p;
    ULONG body;
    ULONG entry_count;

    body = size - hdr;
    p = box + hdr;
    /* FullBox: version/flags (4) + entry_count (4) */
    if (body < 8) {
        return;
    }
    entry_count = mp4_be32(p + 4);
    p += 8;
    body -= 8;
    if (entry_count == 0 || body < 8) {
        return;
    }
    /* First sample entry: size + type */
    tr->mt_Codec = mp4_be32(p + 4);
    /*
     * VisualSampleEntry: after 6+2 reserved/data_ref, width/height at
     * offset 24 from sample-entry start (ISO 14496-12).
     * AudioSampleEntry has channelcount/samplerate instead — leave 0.
     */
    if (tr->mt_Handler == FOURCC('v','i','d','e') && body >= 32) {
        tr->mt_Width = mp4_be16(p + 24);
        tr->mt_Height = mp4_be16(p + 26);
    }
}

static VOID
mp4_parse_mdia(const UBYTE *mdia, ULONG size, ULONG hdr, struct Mp4Track *tr)
{
    const UBYTE *body;
    ULONG body_len;
    const UBYTE *box;
    ULONG bsize;
    ULONG bhdr;

    body = mdia + hdr;
    body_len = size - hdr;

    box = mp4_find_box(body, body_len, FOURCC('m','d','h','d'), &bsize, &bhdr);
    if (box != NULL && bsize >= bhdr + 4) {
        const UBYTE *p;
        ULONG ver;

        p = box + bhdr;
        ver = p[0];
        if (ver == 0 && bsize >= bhdr + 24) {
            tr->mt_Timescale = mp4_be32(p + 12);
            tr->mt_Duration = mp4_be32(p + 16);
        } else if (ver == 1 && bsize >= bhdr + 36) {
            tr->mt_Timescale = mp4_be32(p + 20);
            /* duration is 64-bit; keep low 32 */
            tr->mt_Duration = mp4_be32(p + 28);
        }
    }

    box = mp4_find_box(body, body_len, FOURCC('h','d','l','r'), &bsize, &bhdr);
    if (box != NULL && bsize >= bhdr + 12) {
        /* FullBox + pre_defined + handler_type */
        tr->mt_Handler = mp4_be32(box + bhdr + 8);
    }

    box = mp4_find_box(body, body_len, FOURCC('m','i','n','f'), &bsize, &bhdr);
    if (box != NULL) {
        const UBYTE *stbl;
        ULONG stbl_sz;
        ULONG stbl_hdr;
        const UBYTE *stsd;
        ULONG stsd_sz;
        ULONG stsd_hdr;

        stbl = mp4_find_box(box + bhdr, bsize - bhdr,
            FOURCC('s','t','b','l'), &stbl_sz, &stbl_hdr);
        if (stbl != NULL) {
            stsd = mp4_find_box(stbl + stbl_hdr, stbl_sz - stbl_hdr,
                FOURCC('s','t','s','d'), &stsd_sz, &stsd_hdr);
            if (stsd != NULL) {
                mp4_parse_stsd(stsd, stsd_sz, stsd_hdr, tr);
            }
        }
    }
}

static VOID
mp4_parse_trak(const UBYTE *trak, ULONG size, ULONG hdr, struct Mp4Inst *inst)
{
    const UBYTE *body;
    ULONG body_len;
    const UBYTE *box;
    ULONG bsize;
    ULONG bhdr;
    struct Mp4Track *tr;

    if (inst->mi_TrackCount >= MP4_MAX_TRACKS) {
        return;
    }
    tr = &inst->mi_Tracks[inst->mi_TrackCount];
    MT_Clear(tr, sizeof(*tr));

    body = trak + hdr;
    body_len = size - hdr;

    box = mp4_find_box(body, body_len, FOURCC('t','k','h','d'), &bsize, &bhdr);
    if (box != NULL && bsize >= bhdr + 4) {
        const UBYTE *p;
        ULONG ver;

        p = box + bhdr;
        ver = p[0];
        if (ver == 0 && bsize >= bhdr + 84) {
            tr->mt_TrackID = mp4_be32(p + 12);
            /* width/height fixed16.16 at end of tkhd v0 */
            tr->mt_Width = mp4_be32(p + 76) >> 16;
            tr->mt_Height = mp4_be32(p + 80) >> 16;
        } else if (ver == 1 && bsize >= bhdr + 96) {
            tr->mt_TrackID = mp4_be32(p + 20);
            tr->mt_Width = mp4_be32(p + 88) >> 16;
            tr->mt_Height = mp4_be32(p + 92) >> 16;
        }
    }

    box = mp4_find_box(body, body_len, FOURCC('m','d','i','a'), &bsize, &bhdr);
    if (box != NULL) {
        mp4_parse_mdia(box, bsize, bhdr, tr);
    }

    mp4_set_mime(tr);
    mp4_set_name(tr, inst->mi_TrackCount);
    inst->mi_TrackCount++;
}

static VOID
mp4_parse_moov(const UBYTE *moov, ULONG size, ULONG hdr, struct Mp4Inst *inst)
{
    const UBYTE *body;
    ULONG body_len;
    ULONG off;

    body = moov + hdr;
    body_len = size - hdr;

    /* mvhd for movie timescale/duration */
    {
        const UBYTE *mvhd;
        ULONG bsize;
        ULONG bhdr;

        mvhd = mp4_find_box(body, body_len, FOURCC('m','v','h','d'),
            &bsize, &bhdr);
        if (mvhd != NULL && bsize >= bhdr + 4) {
            const UBYTE *p;
            ULONG ver;

            p = mvhd + bhdr;
            ver = p[0];
            if (ver == 0 && bsize >= bhdr + 24) {
                inst->mi_MovieTimescale = mp4_be32(p + 12);
                inst->mi_MovieDuration = mp4_be32(p + 16);
            } else if (ver == 1 && bsize >= bhdr + 36) {
                inst->mi_MovieTimescale = mp4_be32(p + 20);
                inst->mi_MovieDuration = mp4_be32(p + 28);
            }
        }
    }

    off = 0;
    while (off + 8 <= body_len) {
        ULONG bhdr;
        ULONG bsize;
        ULONG type;

        bsize = mp4_box_size(body + off, body_len - off, &bhdr);
        if (bsize == 0) {
            break;
        }
        type = mp4_be32(body + off + 4);
        if (type == FOURCC('t','r','a','k')) {
            mp4_parse_trak(body + off, bsize, bhdr, inst);
        }
        off += bsize;
    }
}

static LONG
mp4_parse_buffer(struct Mp4Inst *inst, const UBYTE *buf, ULONG len)
{
    ULONG off;

    inst->mi_HaveMoov = FALSE;

    if (buf == NULL || len < 16) {
        return FALSE;
    }

    /* Require leading ftyp (sniff already checked; re-validate). */
    if (mp4_be32(buf + 4) != FOURCC('f','t','y','p')) {
        return FALSE;
    }

    {
        ULONG hdr;
        ULONG size;
        const UBYTE *p;

        size = mp4_box_size(buf, len, &hdr);
        if (size == 0 || size < hdr + 8) {
            return FALSE;
        }
        p = buf + hdr;
        inst->mi_MajorBrand = mp4_be32(p);
        inst->mi_MinorVersion = mp4_be32(p + 4);
    }

    off = 0;
    while (off + 8 <= len) {
        ULONG hdr;
        ULONG size;
        ULONG type;

        size = mp4_box_size(buf + off, len - off, &hdr);
        if (size == 0) {
            break;
        }
        type = mp4_be32(buf + off + 4);
        if (type == FOURCC('m','o','o','v')) {
            mp4_parse_moov(buf + off, size, hdr, inst);
            inst->mi_HaveMoov = TRUE;
            return TRUE;
        }
        off += size;
    }
    /* ftyp ok but no moov in this buffer (mdat-first / truncated peek). */
    return TRUE;
}

/*
 * Copy FILE/stream bytes into mi_Spool without relying on MTSource seek.
 * MEMORY sources are not copied — parse uses the Peek window directly.
 */
static LONG
mp4_spool_from_source(struct Mp4Inst *inst, struct MTSource *src)
{
    UBYTE *spool;
    ULONG cap;
    ULONG used;
    ULONG avail;
    APTR win;

    cap = 65536;
    if (cap > MP4_SPOOL_MAX) {
        cap = MP4_SPOOL_MAX;
    }
    spool = (UBYTE *)AllocVec(cap, MEMF_PUBLIC);
    if (spool == NULL) {
        return FALSE;
    }
    used = 0;

    for (;;) {
        win = PeekMTSource(src, &avail);
        if (win == NULL || avail == 0) {
            break;
        }
        if (used + avail > MP4_SPOOL_MAX) {
            avail = MP4_SPOOL_MAX - used;
            if (avail == 0) {
                break;
            }
        }
        if (used + avail > cap) {
            UBYTE *nbuf;
            ULONG ncap;

            ncap = cap * 2;
            if (ncap < used + avail) {
                ncap = used + avail;
            }
            if (ncap > MP4_SPOOL_MAX) {
                ncap = MP4_SPOOL_MAX;
            }
            nbuf = (UBYTE *)AllocVec(ncap, MEMF_PUBLIC);
            if (nbuf == NULL) {
                FreeVec(spool);
                return FALSE;
            }
            if (used > 0) {
                CopyMem(spool, nbuf, used);
            }
            FreeVec(spool);
            spool = nbuf;
            cap = ncap;
            if (used + avail > cap) {
                avail = cap - used;
            }
        }
        CopyMem(win, spool + used, avail);
        used += avail;
        ConsumeMTSource(src, avail);
        if (used >= MP4_SPOOL_MAX) {
            break;
        }
    }

    inst->mi_Spool = spool;
    inst->mi_SpoolLen = used;
    return (used >= 16) ? TRUE : FALSE;
}

static VOID
mp4_bind_handle(struct Mp4Inst *inst)
{
    inst->mi_Handle.mch_Version = MCHF_VERSION;
    inst->mi_Handle.mch_ContainerType = MTCONT_MP4;
    inst->mi_Handle.mch_Container = inst;
    inst->mi_Handle.mch_StreamInfo = inst->mi_Tracks;
    /* Elementary tracks: NewMTSubstreamObjectA waits on FastForward. */
    inst->mi_Handle.mch_Flags = MCHF_ELEMENTARY;
}

LONG
Mp4EnsureParsed(Object *obj, struct Mp4Inst *inst)
{
    struct MTSource *src;
    ULONG storage;
    APTR win;
    ULONG avail;
    LONG ok;

    if (inst == NULL) {
        return FALSE;
    }
    if (inst->mi_Parsed) {
        return inst->mi_ParseFailed ? FALSE : TRUE;
    }
    inst->mi_Parsed = TRUE;
    inst->mi_ParseFailed = TRUE;

    if (inst->mi_Tracks == NULL) {
        inst->mi_Tracks = (struct Mp4Track *)AllocVec(
            sizeof(struct Mp4Track) * MP4_MAX_TRACKS, MEMF_PUBLIC | MEMF_CLEAR);
        if (inst->mi_Tracks == NULL) {
            return FALSE;
        }
    }

    src = NULL;
    storage = 0;
    if (MediaTypesBase != NULL &&
        GetAttr(MTA_MTSource, obj, &storage) && storage != 0) {
        src = (struct MTSource *)storage;
    }
    if (src == NULL) {
        return FALSE;
    }

    win = PeekMTSource(src, &avail);
    if (win != NULL && avail >= 16) {
        ok = mp4_parse_buffer(inst, (const UBYTE *)win, avail);
        if (ok && inst->mi_HaveMoov) {
            /*
             * Full moov visible in the Peek window (typical MEMORY source
             * or moov-at-front FILE).  Do not Consume — leave bytes for a
             * future FastForward demux on the same MTSource.
             */
            inst->mi_ParseFailed = FALSE;
            mp4_bind_handle(inst);
            return TRUE;
        }
        /* Partial window (mdat-first FILE peek): reset and spool. */
        inst->mi_TrackCount = 0;
        inst->mi_HaveMoov = FALSE;
        inst->mi_MajorBrand = 0;
        MT_Clear(inst->mi_Tracks, sizeof(struct Mp4Track) * MP4_MAX_TRACKS);
    }

    if (!mp4_spool_from_source(inst, src)) {
        return FALSE;
    }
    ok = mp4_parse_buffer(inst, inst->mi_Spool, inst->mi_SpoolLen);
    if (!ok || !inst->mi_HaveMoov) {
        return FALSE;
    }

    inst->mi_ParseFailed = FALSE;
    mp4_bind_handle(inst);
    return TRUE;
}

VOID
Mp4FreeInst(struct Mp4Inst *inst)
{
    if (inst == NULL) {
        return;
    }
    if (inst->mi_Tracks != NULL) {
        FreeVec(inst->mi_Tracks);
        inst->mi_Tracks = NULL;
    }
    if (inst->mi_Spool != NULL) {
        FreeVec(inst->mi_Spool);
        inst->mi_Spool = NULL;
    }
    inst->mi_TrackCount = 0;
    inst->mi_SpoolLen = 0;
    MT_Clear(&inst->mi_Handle, sizeof(inst->mi_Handle));
}
