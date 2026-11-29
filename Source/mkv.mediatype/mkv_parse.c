/*
 * mkv_parse.c - Light EBML Matroska/WebM Tracks enumerator.
 *
 * Finds EBML header + Segment/Tracks/TrackEntry.  No Cue/Cluster demux —
 * FastForward owns that later.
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
#include <libraries/containerclass.h>
#include <proto/mediatypes.h>

#include "mkv_class.h"

#ifndef MAKE_ID
#define MAKE_ID(a,b,c,d) \
    ((((ULONG)(a))<<24)|(((ULONG)(b))<<16)|(((ULONG)(c))<<8)|((ULONG)(d)))
#endif

/* Element IDs (Matroska) */
#define EBML_ID_EBML        0x1A45DFA3UL
#define EBML_ID_SEGMENT     0x18538067UL
#define EBML_ID_TRACKS      0x1654AE6BUL
#define EBML_ID_TRACKENTRY  0xAEUL
#define EBML_ID_TRACKNUMBER 0xD7UL
#define EBML_ID_TRACKTYPE   0x83UL
#define EBML_ID_CODECID     0x86UL
#define EBML_ID_VIDEO       0xE0UL
#define EBML_ID_AUDIO       0xE1UL
#define EBML_ID_PIXELWIDTH  0xB0UL
#define EBML_ID_PIXELHEIGHT 0xBAUL

#define MKV_TRACK_VIDEO  1
#define MKV_TRACK_AUDIO  2
#define MKV_TRACK_SUB    0x11

static ULONG
mkv_read_vint(const UBYTE *p, ULONG avail, ULONG *consumed, ULONG *out_lenmask)
{
    ULONG len;
    ULONG i;
    ULONG val;
    UBYTE b0;

    if (avail == 0 || p == NULL) {
        return 0;
    }
    b0 = p[0];
    if (b0 == 0) {
        return 0;
    }
    len = 1;
    while (len < 8 && (b0 & (0x80 >> (len - 1))) == 0) {
        len++;
    }
    if (len > avail) {
        return 0;
    }
    if (out_lenmask) {
        *out_lenmask = 0xFF >> len;
    }
    val = (ULONG)(b0 & (0xFF >> len));
    for (i = 1; i < len; i++) {
        val = (val << 8) | p[i];
    }
    if (consumed) {
        *consumed = len;
    }
    return val;
}

static ULONG
mkv_read_id(const UBYTE *p, ULONG avail, ULONG *consumed)
{
    ULONG len;
    ULONG i;
    ULONG id;
    UBYTE b0;

    if (avail == 0) {
        return 0;
    }
    b0 = p[0];
    if (b0 == 0) {
        return 0;
    }
    len = 1;
    while (len < 4 && (b0 & (0x80 >> (len - 1))) == 0) {
        len++;
    }
    if (len > avail) {
        return 0;
    }
    id = 0;
    for (i = 0; i < len; i++) {
        id = (id << 8) | p[i];
    }
    if (consumed) {
        *consumed = len;
    }
    return id;
}

static ULONG
mkv_uval(const UBYTE *p, ULONG len)
{
    ULONG v;
    ULONG i;

    v = 0;
    for (i = 0; i < len && i < 8; i++) {
        v = (v << 8) | p[i];
    }
    return v;
}

static VOID
mkv_set_mime(struct MkvTrack *tr)
{
    if (tr->mt_Handler == MAKE_ID('v','i','d','e')) {
        if (MT_StrNCmp(tr->mt_CodecId, "V_VP8", 5) == 0) {
            Strncpy(tr->mt_Mime, "video/VP8", sizeof(tr->mt_Mime));
        } else if (MT_StrNCmp(tr->mt_CodecId, "V_VP9", 5) == 0) {
            Strncpy(tr->mt_Mime, "video/VP9", sizeof(tr->mt_Mime));
        } else if (MT_StrNCmp(tr->mt_CodecId, "V_AV1", 5) == 0) {
            Strncpy(tr->mt_Mime, "video/AV1", sizeof(tr->mt_Mime));
        } else if (MT_StrNCmp(tr->mt_CodecId, "V_MPEG4/ISO/AVC", 15) == 0) {
            Strncpy(tr->mt_Mime, "video/H264", sizeof(tr->mt_Mime));
        } else if (MT_StrNCmp(tr->mt_CodecId, "V_MPEGH/ISO/HEVC", 16) == 0) {
            Strncpy(tr->mt_Mime, "video/H265", sizeof(tr->mt_Mime));
        } else {
            Strncpy(tr->mt_Mime, "video/x-matroska", sizeof(tr->mt_Mime));
        }
    } else if (tr->mt_Handler == MAKE_ID('s','o','u','n')) {
        if (MT_StrNCmp(tr->mt_CodecId, "A_OPUS", 6) == 0) {
            Strncpy(tr->mt_Mime, "audio/opus", sizeof(tr->mt_Mime));
        } else if (MT_StrNCmp(tr->mt_CodecId, "A_VORBIS", 8) == 0) {
            Strncpy(tr->mt_Mime, "audio/vorbis", sizeof(tr->mt_Mime));
        } else {
            Strncpy(tr->mt_Mime, "audio/x-matroska", sizeof(tr->mt_Mime));
        }
    } else {
        Strncpy(tr->mt_Mime, "application/x-matroska", sizeof(tr->mt_Mime));
    }
}

static VOID
mkv_set_name(struct MkvTrack *tr, ULONG index)
{
    char *p;
    char digits[12];
    int nd;
    ULONG v;
    ULONG i;

    Strncpy(tr->mt_Name, "track.", sizeof(tr->mt_Name));
    p = tr->mt_Name + 6;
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
    if (tr->mt_CodecId[0] != '\0') {
        for (i = 0; tr->mt_CodecId[i] && (p - tr->mt_Name) < MKV_NAME_LEN - 1; i++) {
            char c;

            c = tr->mt_CodecId[i];
            if (c == '/' || c == ' ') {
                c = '_';
            }
            *p++ = c;
        }
    } else {
        *p++ = '?';
    }
    *p = '\0';
}

static VOID
mkv_parse_track_entry(const UBYTE *data, ULONG len, struct MkvInst *inst)
{
    ULONG off;
    struct MkvTrack *tr;

    if (inst->mi_TrackCount >= MKV_MAX_TRACKS) {
        return;
    }
    tr = &inst->mi_Tracks[inst->mi_TrackCount];
    MT_Clear(tr, sizeof(*tr));

    off = 0;
    while (off + 2 <= len) {
        ULONG idc;
        ULONG szc;
        ULONG id;
        ULONG size;
        const UBYTE *payload;

        id = mkv_read_id(data + off, len - off, &idc);
        if (id == 0 || idc == 0) {
            break;
        }
        off += idc;
        size = mkv_read_vint(data + off, len - off, &szc, NULL);
        if (szc == 0 || off + szc + size > len) {
            break;
        }
        off += szc;
        payload = data + off;

        if (id == EBML_ID_TRACKNUMBER) {
            tr->mt_TrackID = mkv_uval(payload, size);
        } else if (id == EBML_ID_TRACKTYPE) {
            {
                ULONG tt;

                tt = mkv_uval(payload, size);
                if (tt == MKV_TRACK_VIDEO) {
                    tr->mt_Handler = MAKE_ID('v','i','d','e');
                } else if (tt == MKV_TRACK_AUDIO) {
                    tr->mt_Handler = MAKE_ID('s','o','u','n');
                } else {
                    tr->mt_Handler = MAKE_ID('s','b','t','l');
                }
            }
        } else if (id == EBML_ID_CODECID) {
            {
                ULONG n;

                n = size;
                if (n >= MKV_CODEC_LEN) {
                    n = MKV_CODEC_LEN - 1;
                }
                CopyMem((APTR)payload, tr->mt_CodecId, n);
                tr->mt_CodecId[n] = '\0';
                /* Rough fourcc from first letters after V_/A_ */
                if (n >= 4) {
                    tr->mt_Codec = MAKE_ID(tr->mt_CodecId[0], tr->mt_CodecId[1],
                        tr->mt_CodecId[2], tr->mt_CodecId[3]);
                }
            }
        } else if (id == EBML_ID_VIDEO) {
            ULONG vo;

            vo = 0;
            while (vo + 2 <= size) {
                ULONG iidc, iszc, iid, isize;

                iid = mkv_read_id(payload + vo, size - vo, &iidc);
                if (iid == 0) {
                    break;
                }
                vo += iidc;
                isize = mkv_read_vint(payload + vo, size - vo, &iszc, NULL);
                if (iszc == 0 || vo + iszc + isize > size) {
                    break;
                }
                vo += iszc;
                if (iid == EBML_ID_PIXELWIDTH) {
                    tr->mt_Width = mkv_uval(payload + vo, isize);
                } else if (iid == EBML_ID_PIXELHEIGHT) {
                    tr->mt_Height = mkv_uval(payload + vo, isize);
                }
                vo += isize;
            }
        }
        off += size;
    }

    mkv_set_mime(tr);
    mkv_set_name(tr, inst->mi_TrackCount);
    inst->mi_TrackCount++;
}

static VOID
mkv_parse_tracks(const UBYTE *data, ULONG len, struct MkvInst *inst)
{
    ULONG off;

    off = 0;
    while (off + 2 <= len) {
        ULONG idc;
        ULONG szc;
        ULONG id;
        ULONG size;

        id = mkv_read_id(data + off, len - off, &idc);
        if (id == 0) {
            break;
        }
        off += idc;
        size = mkv_read_vint(data + off, len - off, &szc, NULL);
        if (szc == 0 || off + szc + size > len) {
            break;
        }
        off += szc;
        if (id == EBML_ID_TRACKENTRY) {
            mkv_parse_track_entry(data + off, size, inst);
        }
        off += size;
    }
    if (inst->mi_TrackCount > 0) {
        inst->mi_HaveTracks = TRUE;
    }
}

/*
 * Walk top-level EBML elements looking for Segment, then Tracks inside.
 * Unknown-size Segment (vint all-ones) is treated as rest of buffer.
 */
static LONG
mkv_parse_buffer(struct MkvInst *inst, const UBYTE *buf, ULONG len)
{
    ULONG off;

    inst->mi_HaveTracks = FALSE;
    if (buf == NULL || len < 4) {
        return FALSE;
    }
    if (mkv_uval(buf, 4) != EBML_ID_EBML &&
        !(buf[0] == 0x1A && buf[1] == 0x45 && buf[2] == 0xDF && buf[3] == 0xA3)) {
        return FALSE;
    }

    off = 0;
    while (off + 4 <= len) {
        ULONG idc;
        ULONG szc;
        ULONG id;
        ULONG size;
        ULONG known;

        id = mkv_read_id(buf + off, len - off, &idc);
        if (id == 0) {
            break;
        }
        off += idc;
        known = 0;
        size = mkv_read_vint(buf + off, len - off, &szc, &known);
        if (szc == 0) {
            break;
        }
        off += szc;
        /* Unknown size → remainder */
        if (size == 0xFFFFFFFFUL || off + size > len) {
            size = len - off;
        }
        if (id == EBML_ID_SEGMENT) {
            ULONG so;

            so = 0;
            while (so + 4 <= size) {
                ULONG sidc, sszc, sid, ssize;

                sid = mkv_read_id(buf + off + so, size - so, &sidc);
                if (sid == 0) {
                    break;
                }
                so += sidc;
                ssize = mkv_read_vint(buf + off + so, size - so, &sszc, NULL);
                if (sszc == 0) {
                    break;
                }
                so += sszc;
                if (so + ssize > size) {
                    ssize = size - so;
                }
                if (sid == EBML_ID_TRACKS) {
                    mkv_parse_tracks(buf + off + so, ssize, inst);
                    return inst->mi_HaveTracks ? TRUE : TRUE;
                }
                so += ssize;
            }
        }
        off += size;
    }
    return inst->mi_HaveTracks ? TRUE : FALSE;
}

static LONG
mkv_spool_from_source(struct MkvInst *inst, struct MTSource *src)
{
    UBYTE *spool;
    ULONG cap;
    ULONG used;
    ULONG avail;
    APTR win;

    cap = 65536;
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
        if (used + avail > MKV_SPOOL_MAX) {
            avail = MKV_SPOOL_MAX - used;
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
            if (ncap > MKV_SPOOL_MAX) {
                ncap = MKV_SPOOL_MAX;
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
        if (used >= MKV_SPOOL_MAX) {
            break;
        }
    }
    inst->mi_Spool = spool;
    inst->mi_SpoolLen = used;
    return (used >= 4) ? TRUE : FALSE;
}

static VOID
mkv_bind_handle(struct MkvInst *inst)
{
    inst->mi_Handle.mch_Version = MCHF_VERSION;
    inst->mi_Handle.mch_ContainerType = MTCONT_MKV;
    inst->mi_Handle.mch_Container = inst;
    inst->mi_Handle.mch_StreamInfo = inst->mi_Tracks;
    inst->mi_Handle.mch_Flags = MCHF_ELEMENTARY;
}

LONG
MkvEnsureParsed(Object *obj, struct MkvInst *inst)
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
        inst->mi_Tracks = (struct MkvTrack *)AllocVec(
            sizeof(struct MkvTrack) * MKV_MAX_TRACKS, MEMF_PUBLIC | MEMF_CLEAR);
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
    if (win != NULL && avail >= 4) {
        ok = mkv_parse_buffer(inst, (const UBYTE *)win, avail);
        if (ok && inst->mi_HaveTracks) {
            inst->mi_ParseFailed = FALSE;
            mkv_bind_handle(inst);
            return TRUE;
        }
        inst->mi_TrackCount = 0;
        inst->mi_HaveTracks = FALSE;
        MT_Clear(inst->mi_Tracks, sizeof(struct MkvTrack) * MKV_MAX_TRACKS);
    }

    if (!mkv_spool_from_source(inst, src)) {
        return FALSE;
    }
    ok = mkv_parse_buffer(inst, inst->mi_Spool, inst->mi_SpoolLen);
    if (!ok || !inst->mi_HaveTracks) {
        return FALSE;
    }
    inst->mi_ParseFailed = FALSE;
    mkv_bind_handle(inst);
    return TRUE;
}

VOID
MkvFreeInst(struct MkvInst *inst)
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
    MT_Clear(&inst->mi_Handle, sizeof(inst->mi_Handle));
}
