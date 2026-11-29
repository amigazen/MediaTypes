/*
 * mpegts_parse.c - Light MPEG-TS PAT/PMT enumerator.
 *
 * Sync on 0x47 / 188-byte packets; parse program map for stream PIDs.
 * No PES demux / PCR clock — FastForward later.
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

#include "mpegts_class.h"

#ifndef MAKE_ID
#define MAKE_ID(a,b,c,d) \
    ((((ULONG)(a))<<24)|(((ULONG)(b))<<16)|(((ULONG)(c))<<8)|((ULONG)(d)))
#endif

static ULONG
ts_be16(const UBYTE *p)
{
    return ((ULONG)p[0] << 8) | p[1];
}

static VOID
ts_stream_info(UBYTE stype, struct TsTrack *tr)
{
    tr->mt_Codec = stype;
    if (stype == 0x01 || stype == 0x02) {
        tr->mt_Handler = MAKE_ID('v','i','d','e');
        Strncpy(tr->mt_Mime, "video/mpeg", sizeof(tr->mt_Mime));
    } else if (stype == 0x1B) {
        tr->mt_Handler = MAKE_ID('v','i','d','e');
        Strncpy(tr->mt_Mime, "video/H264", sizeof(tr->mt_Mime));
    } else if (stype == 0x24) {
        tr->mt_Handler = MAKE_ID('v','i','d','e');
        Strncpy(tr->mt_Mime, "video/H265", sizeof(tr->mt_Mime));
    } else if (stype == 0x03 || stype == 0x04) {
        tr->mt_Handler = MAKE_ID('s','o','u','n');
        Strncpy(tr->mt_Mime, "audio/mpeg", sizeof(tr->mt_Mime));
    } else if (stype == 0x0F) {
        tr->mt_Handler = MAKE_ID('s','o','u','n');
        Strncpy(tr->mt_Mime, "audio/aac", sizeof(tr->mt_Mime));
    } else if (stype == 0x11) {
        tr->mt_Handler = MAKE_ID('s','o','u','n');
        Strncpy(tr->mt_Mime, "audio/aac", sizeof(tr->mt_Mime)); /* LATM */
    } else if (stype == 0x81) {
        tr->mt_Handler = MAKE_ID('s','o','u','n');
        Strncpy(tr->mt_Mime, "audio/ac3", sizeof(tr->mt_Mime));
    } else {
        tr->mt_Handler = MAKE_ID('d','a','t','a');
        Strncpy(tr->mt_Mime, "application/octet-stream", sizeof(tr->mt_Mime));
    }
}

static VOID
ts_set_name(struct TsTrack *tr, ULONG index)
{
    char *p;
    char digits[12];
    int nd;
    ULONG v;

    Strncpy(tr->mt_Name, "pid.", sizeof(tr->mt_Name));
    p = tr->mt_Name + 4;
    v = tr->mt_TrackID;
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
    *p = '\0';
    (void)index;
}

static LONG
ts_add_stream(struct TsInst *inst, ULONG pid, UBYTE stype, ULONG program)
{
    struct TsTrack *tr;
    ULONG i;

    if (pid == 0x1FFF) {
        return FALSE;
    }
    for (i = 0; i < inst->mi_TrackCount; i++) {
        if (inst->mi_Tracks[i].mt_TrackID == pid) {
            return FALSE;
        }
    }
    if (inst->mi_TrackCount >= TS_MAX_TRACKS) {
        return FALSE;
    }
    tr = &inst->mi_Tracks[inst->mi_TrackCount];
    MT_Clear(tr, sizeof(*tr));
    tr->mt_TrackID = pid;
    tr->mt_Program = program;
    ts_stream_info(stype, tr);
    ts_set_name(tr, inst->mi_TrackCount);
    inst->mi_TrackCount++;
    return TRUE;
}

static const UBYTE *
ts_payload(const UBYTE *pkt, ULONG *out_len)
{
    ULONG afc;
    ULONG off;

    afc = (pkt[3] >> 4) & 0x3;
    off = 4;
    if (afc == 2 || afc == 0) {
        *out_len = 0;
        return NULL;
    }
    if (afc == 3) {
        ULONG afl;

        afl = pkt[4];
        off = 5 + afl;
        if (off >= TS_PKT) {
            *out_len = 0;
            return NULL;
        }
    }
    *out_len = TS_PKT - off;
    return pkt + off;
}

static VOID
ts_parse_pmt(struct TsInst *inst, const UBYTE *sec, ULONG seclen, ULONG program)
{
    ULONG pcr_pid;
    ULONG prog_info;
    ULONG off;
    ULONG end;

    if (seclen < 12) {
        return;
    }
    pcr_pid = ts_be16(sec + 8) & 0x1FFF;
    (void)pcr_pid;
    prog_info = ts_be16(sec + 10) & 0x0FFF;
    off = 12 + prog_info;
    end = 3 + (((ULONG)(sec[1] & 0x0F) << 8) | sec[2]);
    if (end > seclen) {
        end = seclen;
    }
    /* strip CRC32 */
    if (end >= 4) {
        end -= 4;
    }
    while (off + 5 <= end) {
        UBYTE stype;
        ULONG epid;
        ULONG es_info;

        stype = sec[off];
        epid = ts_be16(sec + off + 1) & 0x1FFF;
        es_info = ts_be16(sec + off + 3) & 0x0FFF;
        ts_add_stream(inst, epid, stype, program);
        off += 5 + es_info;
    }
    inst->mi_HavePmt = TRUE;
}

static VOID
ts_parse_pat(struct TsInst *inst, const UBYTE *sec, ULONG seclen,
    ULONG *pmt_pids, ULONG *pmt_progs, ULONG *npmt)
{
    ULONG off;
    ULONG end;

    if (seclen < 8) {
        return;
    }
    off = 8;
    end = 3 + (((ULONG)(sec[1] & 0x0F) << 8) | sec[2]);
    if (end > seclen) {
        end = seclen;
    }
    if (end >= 4) {
        end -= 4;
    }
    while (off + 4 <= end && *npmt < 16) {
        ULONG prog;
        ULONG pid;

        prog = ts_be16(sec + off);
        pid = ts_be16(sec + off + 2) & 0x1FFF;
        off += 4;
        if (prog != 0) {
            pmt_pids[*npmt] = pid;
            pmt_progs[*npmt] = prog;
            (*npmt)++;
        }
    }
}

static LONG
ts_parse_buffer(struct TsInst *inst, const UBYTE *buf, ULONG len)
{
    ULONG off;
    ULONG pmt_pids[16];
    ULONG pmt_progs[16];
    ULONG npmt;
    ULONG i;

    inst->mi_HavePmt = FALSE;
    npmt = 0;
    MT_Clear(pmt_pids, sizeof(pmt_pids));
    MT_Clear(pmt_progs, sizeof(pmt_progs));

    /* Align to sync */
    off = 0;
    while (off + TS_PKT <= len && buf[off] != 0x47) {
        off++;
    }
    if (off + TS_PKT > len) {
        return FALSE;
    }

    /* First pass: PAT on PID 0 */
    {
        ULONG o;

        for (o = off; o + TS_PKT <= len; o += TS_PKT) {
            ULONG pid;
            ULONG plen;
            const UBYTE *pay;
            const UBYTE *sec;

            if (buf[o] != 0x47) {
                break;
            }
            pid = ((ULONG)(buf[o + 1] & 0x1F) << 8) | buf[o + 2];
            if (pid != 0) {
                continue;
            }
            if ((buf[o + 1] & 0x40) == 0) {
                continue; /* need payload unit start */
            }
            pay = ts_payload(buf + o, &plen);
            if (pay == NULL || plen < 2) {
                continue;
            }
            /* pointer_field */
            {
                ULONG ptr;

                ptr = pay[0];
                if (1 + ptr >= plen) {
                    continue;
                }
                sec = pay + 1 + ptr;
                plen = plen - 1 - ptr;
            }
            if (plen > 0 && sec[0] == 0x00) {
                ts_parse_pat(inst, sec, plen, pmt_pids, pmt_progs, &npmt);
            }
        }
    }

    if (npmt == 0) {
        return FALSE;
    }

    /* Second pass: PMT PIDs */
    {
        ULONG o;

        for (o = off; o + TS_PKT <= len; o += TS_PKT) {
            ULONG pid;
            ULONG plen;
            const UBYTE *pay;
            const UBYTE *sec;

            if (buf[o] != 0x47) {
                break;
            }
            pid = ((ULONG)(buf[o + 1] & 0x1F) << 8) | buf[o + 2];
            for (i = 0; i < npmt; i++) {
                if (pid == pmt_pids[i]) {
                    break;
                }
            }
            if (i >= npmt) {
                continue;
            }
            if ((buf[o + 1] & 0x40) == 0) {
                continue;
            }
            pay = ts_payload(buf + o, &plen);
            if (pay == NULL || plen < 2) {
                continue;
            }
            {
                ULONG ptr;

                ptr = pay[0];
                if (1 + ptr >= plen) {
                    continue;
                }
                sec = pay + 1 + ptr;
                plen = plen - 1 - ptr;
            }
            if (plen > 0 && sec[0] == 0x02) {
                ts_parse_pmt(inst, sec, plen, pmt_progs[i]);
            }
        }
    }

    return (inst->mi_TrackCount > 0) ? TRUE : FALSE;
}

static LONG
ts_spool_from_source(struct TsInst *inst, struct MTSource *src)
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
        if (used + avail > TS_SPOOL_MAX) {
            avail = TS_SPOOL_MAX - used;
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
            if (ncap > TS_SPOOL_MAX) {
                ncap = TS_SPOOL_MAX;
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
        if (used >= TS_SPOOL_MAX) {
            break;
        }
    }
    inst->mi_Spool = spool;
    inst->mi_SpoolLen = used;
    return (used >= TS_PKT) ? TRUE : FALSE;
}

static VOID
ts_bind_handle(struct TsInst *inst)
{
    inst->mi_Handle.mch_Version = MCHF_VERSION;
    inst->mi_Handle.mch_ContainerType = MTCONT_MPEG_TS;
    inst->mi_Handle.mch_Container = inst;
    inst->mi_Handle.mch_StreamInfo = inst->mi_Tracks;
    inst->mi_Handle.mch_Flags = MCHF_ELEMENTARY;
}

LONG
MpegtsEnsureParsed(Object *obj, struct TsInst *inst)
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
        inst->mi_Tracks = (struct TsTrack *)AllocVec(
            sizeof(struct TsTrack) * TS_MAX_TRACKS, MEMF_PUBLIC | MEMF_CLEAR);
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
    if (win != NULL && avail >= TS_PKT) {
        ok = ts_parse_buffer(inst, (const UBYTE *)win, avail);
        if (ok && inst->mi_HavePmt) {
            inst->mi_ParseFailed = FALSE;
            ts_bind_handle(inst);
            return TRUE;
        }
        inst->mi_TrackCount = 0;
        inst->mi_HavePmt = FALSE;
        MT_Clear(inst->mi_Tracks, sizeof(struct TsTrack) * TS_MAX_TRACKS);
    }

    if (!ts_spool_from_source(inst, src)) {
        return FALSE;
    }
    ok = ts_parse_buffer(inst, inst->mi_Spool, inst->mi_SpoolLen);
    if (!ok) {
        return FALSE;
    }
    inst->mi_ParseFailed = FALSE;
    ts_bind_handle(inst);
    return TRUE;
}

VOID
MpegtsFreeInst(struct TsInst *inst)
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
