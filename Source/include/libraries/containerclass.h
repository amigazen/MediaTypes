/*
 * containerclass.h - container.mediatype abstract base.
 *
 * Families: archive (ZIP/…), multiplex (MP4/MKV/OGG/TS), playlist (M3U).
 * See Doc/mediatypes-containers.md.  mch_Flags selects how
 * NewMTSubstreamObjectA materialises children.
 */

#ifndef LIBRARIES_CONTAINERCLASS_H
#define LIBRARIES_CONTAINERCLASS_H

#ifndef LIBRARIES_MEDIATYPESCLASS_H
#include <libraries/mediatypesclass.h>
#endif

#define CONTAINERMEDIATYPECLASS  "container.mediatype"

#define MCHF_VERSION  1

/* mch_Flags — member kind for NewMTSubstreamObjectA */
#define MCHF_BYTE_WINDOW  (1L<<0)  /* ParentSource + SubOffset/SubLength */
#define MCHF_FILTER_FEED  (1L<<1)  /* needs filter.mediatype before child */
#define MCHF_ELEMENTARY   (1L<<2)  /* demux owned by FastForward (mux A/V) */
#define MCHF_EXTERNAL     (1L<<3)  /* URL/path via Resource attrs */

#define MTCONT_ZIP        1
#define MTCONT_MPEG_TS    2
#define MTCONT_MP4        3
#define MTCONT_OGG        4
#define MTCONT_AR         5
#define MTCONT_MKV        6
#define MTCONT_LHA        7
#define MTCONT_TAR        8
#define MTCONT_M3U        9
#define MTCONT_MULTIPART  10
#define MTCONT_DISK       11

struct MediaContainerHandle
{
    ULONG  mch_Version;
    ULONG  mch_ContainerType;
    APTR   mch_Container;
    APTR   mch_StreamInfo;
    ULONG  mch_Flags;
};

#define MCTA_StreamIndex  (TAG_USER+1)
#define MCTA_Path         (TAG_USER+2)   /* STRPTR * — member/track label   */
#define MCTA_Mime         (TAG_USER+3)   /* STRPTR * — MIME hint for child  */
/* Multiplex track fields (ISO BMFF / Matroska-style containers). */
#define MCTA_HandlerType  (TAG_USER+4)   /* ULONG * — fourcc 'vide'/'soun'  */
#define MCTA_Codec        (TAG_USER+5)   /* ULONG * — sample-entry fourcc   */
#define MCTA_Width        (TAG_USER+6)   /* ULONG * — pixels; 0 if N/A      */
#define MCTA_Height       (TAG_USER+7)   /* ULONG * — pixels; 0 if N/A      */
#define MCTA_Timescale    (TAG_USER+8)   /* ULONG * — media timescale       */
#define MCTA_Duration     (TAG_USER+9)   /* ULONG * — in timescale ticks    */
#define MCTA_TrackID      (TAG_USER+10)  /* ULONG * — container track id    */
#define MCTA_Size         (TAG_USER+11)  /* ULONG * — bytes if known; else 0*/
/* Archive member fields */
#define MCTA_LocalOffset     (TAG_USER+12) /* ULONG * — byte offset in parent */
#define MCTA_CompMethod      (TAG_USER+13) /* ULONG * — 0=store, else method */
#define MCTA_CompressedSize  (TAG_USER+14) /* ULONG * — on-disk size         */

#endif /* LIBRARIES_CONTAINERCLASS_H */
