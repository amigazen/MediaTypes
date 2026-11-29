/*
 * ogg_parse.c - OggS BOS page enumerator (logical bitstreams).
 *
 * Scans for OggS pages with header-type BOS; identifies Vorbis/Opus/
 * Theora/Flac from the first packet.  No granule demux — FastForward later.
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

#include "ogg_class.h"

#ifndef MAKE_ID
#define MAKE_ID(a,b,c,d) \
    ((((ULONG)(a))<<24)|(((ULONG)(b))<<16)|(((ULONG)(c))<<8)|((ULONG)(d)))
#endif

static ULONG
ogg_le32(const UBYTE *p)
{
    return (ULONG)p[0] | ((ULONG)p[1] << 8) |
           ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

static VOID
ogg_identify(struct OggTrack *tr, const UBYTE *pkt, ULONG pktlen)
{
    tr->mt_Handler = MAKE_ID('s','o','u','n');
    tr->mt_Codec = 0;
    Strncpy(tr->mt_Mime, "application/ogg", sizeof(tr->mt_Mime));

    if (pktlen >= 7 && pkt[0] == 0x01 && MT_MemCmp(pkt + 1, "vorbis", 6) == 0) {
        tr->mt_Codec = MAKE_ID('v','o','r','b');
        Strncpy(tr->mt_Mime, "audio/vorbis", sizeof(tr->mt_Mime));
    } else if (pktlen >= 8 && MT_MemCmp(pkt, "OpusHead", 8) == 0) {
        tr->mt_Codec = MAKE_ID('O','p','u','s');
        Strncpy(tr->mt_Mime, "audio/opus", sizeof(tr->mt_Mime));
    } else if (pktlen >= 7 && pkt[0] == 0x80 && MT_MemCmp(pkt + 1, "theora", 6) == 0) {
        tr->mt_Handler = MAKE_ID('v','i','d','e');
        tr->mt_Codec = MAKE_ID('t','h','e','o');
        Strncpy(tr->mt_Mime, "video/theora", sizeof(tr->mt_Mime));
        if (pktlen >= 22) {
            tr->mt_Width = ((ULONG)pkt[14] << 16) | ((ULONG)pkt[15] << 8) | pkt[16];
            tr->mt_Height = ((ULONG)pkt[17] << 16) | ((ULONG)pkt[18] << 8) | pkt[19];
        }
    } else if (pktlen >= 5 && MT_MemCmp(pkt, "fLaC", 4) == 0) {
        tr->mt_Codec = MAKE_ID('f','L','a','C');
        Strncpy(tr->mt_Mime, "audio/flac", sizeof(tr->mt_Mime));
    } else if (pktlen >= 8 && MT_MemCmp(pkt, "Speex   ", 8) == 0) {
        tr->mt_Codec = MAKE_ID('s','p','e','x');
        Strncpy(tr->mt_Mime, "audio/speex", sizeof(tr->mt_Mime));
    }
}

static VOID
ogg_set_name(struct OggTrack *tr, ULONG index)
{
    char *p;
    char digits[12];
    int nd;
    ULONG v;
    char h[5];

    h[0] = (char)((tr->mt_Handler >> 24) & 0xFF);
    h[1] = (char)((tr->mt_Handler >> 16) & 0xFF);
    h[2] = (char)((tr->mt_Handler >> 8) & 0xFF);
    h[3] = (char)(tr->mt_Handler & 0xFF);
    h[4] = '\0';

    Strncpy(tr->mt_Name, "ogg.", sizeof(tr->mt_Name));
    p = tr->mt_Name + 4;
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
    *p = '\0';
}

static LONG
ogg_already(struct OggInst *inst, ULONG serial)
{
    ULONG i;

    for (i = 0; i < inst->mi_TrackCount; i++) {
        if (inst->mi_Tracks[i].mt_TrackID == serial) {
            return TRUE;
        }
    }
    return FALSE;
}

static LONG
ogg_parse_buffer(struct OggInst *inst, const UBYTE *buf, ULONG len)
{
    ULONG off;

    inst->mi_HaveBos = FALSE;
    off = 0;
    while (off + 27 <= len) {
        ULONG nseg;
        ULONG seglen;
        ULONG i;
        ULONG hdrlen;
        ULONG serial;
        UBYTE htype;
        const UBYTE *segtable;
        ULONG pktlen;
        ULONG poff;

        /* find OggS */
        if (buf[off] != 'O' || buf[off + 1] != 'g' ||
            buf[off + 2] != 'g' || buf[off + 3] != 'S') {
            off++;
            continue;
        }
        if (buf[off + 4] != 0) { /* version */
            off++;
            continue;
        }
        htype = buf[off + 5];
        serial = ogg_le32(buf + off + 14);
        nseg = buf[off + 26];
        hdrlen = 27 + nseg;
        if (off + hdrlen > len) {
            break;
        }
        segtable = buf + off + 27;
        seglen = 0;
        for (i = 0; i < nseg; i++) {
            seglen += segtable[i];
        }
        if (off + hdrlen + seglen > len) {
            break;
        }

        if ((htype & 0x02) != 0 && !ogg_already(inst, serial) &&
            inst->mi_TrackCount < OGG_MAX_TRACKS) {
            struct OggTrack *tr;
            const UBYTE *pkt;

            /* First packet length = sum of segments until < 255 */
            pktlen = 0;
            for (i = 0; i < nseg; i++) {
                pktlen += segtable[i];
                if (segtable[i] < 255) {
                    break;
                }
            }
            pkt = buf + off + hdrlen;
            tr = &inst->mi_Tracks[inst->mi_TrackCount];
            MT_Clear(tr, sizeof(*tr));
            tr->mt_TrackID = serial;
            ogg_identify(tr, pkt, pktlen);
            ogg_set_name(tr, inst->mi_TrackCount);
            inst->mi_TrackCount++;
            inst->mi_HaveBos = TRUE;
        }

        off += hdrlen + seglen;
        (void)poff;
    }
    return (inst->mi_TrackCount > 0) ? TRUE : FALSE;
}

static LONG
ogg_spool_from_source(struct OggInst *inst, struct MTSource *src)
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
        if (used + avail > OGG_SPOOL_MAX) {
            avail = OGG_SPOOL_MAX - used;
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
            if (ncap > OGG_SPOOL_MAX) {
                ncap = OGG_SPOOL_MAX;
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
        if (used >= OGG_SPOOL_MAX) {
            break;
        }
    }
    inst->mi_Spool = spool;
    inst->mi_SpoolLen = used;
    return (used >= 27) ? TRUE : FALSE;
}

static VOID
ogg_bind_handle(struct OggInst *inst)
{
    inst->mi_Handle.mch_Version = MCHF_VERSION;
    inst->mi_Handle.mch_ContainerType = MTCONT_OGG;
    inst->mi_Handle.mch_Container = inst;
    inst->mi_Handle.mch_StreamInfo = inst->mi_Tracks;
    inst->mi_Handle.mch_Flags = MCHF_ELEMENTARY;
}

LONG
OggEnsureParsed(Object *obj, struct OggInst *inst)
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
        inst->mi_Tracks = (struct OggTrack *)AllocVec(
            sizeof(struct OggTrack) * OGG_MAX_TRACKS, MEMF_PUBLIC | MEMF_CLEAR);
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
    if (win != NULL && avail >= 27) {
        ok = ogg_parse_buffer(inst, (const UBYTE *)win, avail);
        if (ok && inst->mi_HaveBos) {
            inst->mi_ParseFailed = FALSE;
            ogg_bind_handle(inst);
            return TRUE;
        }
        inst->mi_TrackCount = 0;
        inst->mi_HaveBos = FALSE;
        MT_Clear(inst->mi_Tracks, sizeof(struct OggTrack) * OGG_MAX_TRACKS);
    }

    if (!ogg_spool_from_source(inst, src)) {
        return FALSE;
    }
    ok = ogg_parse_buffer(inst, inst->mi_Spool, inst->mi_SpoolLen);
    if (!ok) {
        return FALSE;
    }
    inst->mi_ParseFailed = FALSE;
    ogg_bind_handle(inst);
    return TRUE;
}

VOID
OggFreeInst(struct OggInst *inst)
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
