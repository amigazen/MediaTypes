/*
 * metadataclass.h - universal media metadata API for mediatypes.library (V50).
 *
 * mediatypes objects expose a unified, typed metadata model that abstracts
 * over IFF NAME/AUTH/ANNO/(c) /FVER chunks, JPEG/TIFF EXIF tags, MP3 ID3v1
 * /ID3v2 frames, MP4 iTunes-style atoms, Vorbis comments, PNG tEXt / iTXt
 * chunks, PDF document info, and ad-hoc native key/value lists. A consumer
 * (music library, photo organiser, video collection tool) deals only with
 * canonical 4CC identifiers and typed values; the underlying subclass
 * translates to and from the native on-disk representation.
 *
 *  ----------------------------------------------------------------------
 *  Canonical model
 *  ----------------------------------------------------------------------
 *
 *  Every metadata entry is a struct MTMetadata: a 4CC identifier, a value
 *  type tag, a length, the raw value bytes, and an optional native-key
 *  string preserving the original tag name (e.g. "TPE1", "Exif.Photo.
 *  FNumber", "com.apple.iTunes:cprt"). Subclasses may expose the same
 *  field through more than one ID when the source format carries it twice;
 *  consumers iterate or look up by ID.
 *
 *  ----------------------------------------------------------------------
 *  Three access modes
 *  ----------------------------------------------------------------------
 *
 *  1. Canonical lookup  - GetMTMetadataA(o, MMD_Artist, &out, ...): the
 *     subclass returns the artist name regardless of source format.
 *  2. Enumeration       - NextMTMetadata(): walk every tag the object
 *     carries, including ones outside the canonical schema (preserved
 *     via mm_NativeKey).
 *  3. Raw native lookup - GetMTRawMetadataA(o, "TPE1", ...): exact tag
 *     read for tools that need source-format fidelity.
 *
 *  ----------------------------------------------------------------------
 *  Persistence
 *  ----------------------------------------------------------------------
 *
 *  WriteMTMetadata() asks the subclass to flush changes back to the
 *  source. Where the source format cannot hold a given tag, the library
 *  serialises the metadata list to a portable IFF MMTD ("Mediatypes
 *  MetaData Block") sidecar that any other mediatypes-aware tool can
 *  read back later. The same MMTD chunk can be embedded in DTYP-style
 *  .descriptor files or in catalogue databases.
 */

#ifndef LIBRARIES_METADATACLASS_H
#define LIBRARIES_METADATACLASS_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef EXEC_NODES_H
#include <exec/nodes.h>
#endif
#ifndef EXEC_LISTS_H
#include <exec/lists.h>
#endif
#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif
#ifndef LIBRARIES_MEDIATYPESCLASS_H
#include <libraries/mediatypesclass.h>
#endif

/*****************************************************************************/
/* IFF sidecar chunk: optional persistence container for metadata blocks.    */
/*****************************************************************************/

#define ID_MMTD   MAKE_ID('M','M','T','D')   /* Mediatypes MetaData block   */
#define ID_MENT   MAKE_ID('M','E','N','T')   /* Mediatypes ENTry            */
#define ID_MNAT   MAKE_ID('M','N','A','T')   /* Mediatypes NATive-key bag    */

/*****************************************************************************/
/* Canonical 4CC tag identifiers.                                            */
/*                                                                           */
/* Identifiers are stable across releases. Subclasses may emit additional    */
/* tags using IDs registered in their own namespace (basename + a 4CC);     */
/* unknown IDs are preserved on iteration but ignored by consumers that      */
/* only understand the canonical schema.                                     */
/*****************************************************************************/

/* --- General descriptive (mirror IFF NAME/AUTH/ANNO/(c)/FVER) ------------ */
#define MMD_Title          MAKE_ID('T','I','T','L')
#define MMD_Author         MAKE_ID('A','U','T','H')
#define MMD_Annotation     MAKE_ID('A','N','N','O')
#define MMD_Copyright      MAKE_ID('(','c',')',' ')
#define MMD_Version        MAKE_ID('F','V','E','R')
#define MMD_Comment        MAKE_ID('C','M','N','T')
#define MMD_Description    MAKE_ID('D','E','S','C')
#define MMD_Language       MAKE_ID('L','A','N','G')
#define MMD_Source         MAKE_ID('S','R','C',' ')

/* --- Music --------------------------------------------------------------- */
#define MMD_Artist         MAKE_ID('A','R','T','S')
#define MMD_AlbumArtist    MAKE_ID('A','A','R','T')
#define MMD_Album          MAKE_ID('A','L','B','M')
#define MMD_Composer       MAKE_ID('C','O','M','P')
#define MMD_Conductor      MAKE_ID('C','N','D','C')
#define MMD_Performer      MAKE_ID('P','E','R','F')
#define MMD_Track          MAKE_ID('T','R','C','K')
#define MMD_TrackTotal     MAKE_ID('T','R','K','T')
#define MMD_Disc           MAKE_ID('D','I','S','C')
#define MMD_DiscTotal      MAKE_ID('D','S','C','T')
#define MMD_Genre          MAKE_ID('G','N','R','E')
#define MMD_Year           MAKE_ID('Y','E','A','R')
#define MMD_BPM            MAKE_ID('B','P','M',' ')
#define MMD_Lyrics         MAKE_ID('L','Y','R','C')
#define MMD_Publisher      MAKE_ID('P','U','B','L')
#define MMD_ISRC           MAKE_ID('I','S','R','C')
#define MMD_Compilation    MAKE_ID('C','M','P','L')
#define MMD_Mood           MAKE_ID('M','O','O','D')
#define MMD_Key            MAKE_ID('K','E','Y',' ')

/* --- Photo / image (EXIF-style) ----------------------------------------- */
#define MMD_Camera         MAKE_ID('C','A','M','R')
#define MMD_CameraModel    MAKE_ID('C','M','D','L')
#define MMD_Lens           MAKE_ID('L','E','N','S')
#define MMD_FNumber        MAKE_ID('F','N','U','M')
#define MMD_ExposureTime   MAKE_ID('E','X','P','T')
#define MMD_ISO            MAKE_ID('I','S','O',' ')
#define MMD_FocalLength    MAKE_ID('F','L','E','N')
#define MMD_Flash          MAKE_ID('F','L','S','H')
#define MMD_Orientation    MAKE_ID('O','R','N','T')
#define MMD_WhiteBalance   MAKE_ID('W','B','A','L')
#define MMD_ColorSpace     MAKE_ID('C','S','P','C')
#define MMD_GPSLatitude    MAKE_ID('G','L','A','T')
#define MMD_GPSLongitude   MAKE_ID('G','L','O','N')
#define MMD_GPSAltitude    MAKE_ID('G','A','L','T')
#define MMD_GPSHeading     MAKE_ID('G','H','D','G')
#define MMD_Location       MAKE_ID('L','O','C','N')

/* --- Video / movie ------------------------------------------------------- */
#define MMD_Director       MAKE_ID('D','I','R','C')
#define MMD_Cast           MAKE_ID('C','A','S','T')
#define MMD_Studio         MAKE_ID('S','T','U','D')
#define MMD_TVShow         MAKE_ID('S','H','O','W')
#define MMD_Season         MAKE_ID('S','S','N',' ')
#define MMD_Episode        MAKE_ID('E','P','S',' ')
#define MMD_EpisodeName    MAKE_ID('E','P','N','M')
#define MMD_Network        MAKE_ID('N','T','W','K')
#define MMD_AgeRating      MAKE_ID('R','A','T','D')
#define MMD_Duration       MAKE_ID('D','U','R','T')
#define MMD_FrameRate      MAKE_ID('F','R','A','M')
#define MMD_VideoWidth     MAKE_ID('V','W','D','T')
#define MMD_VideoHeight    MAKE_ID('V','H','G','T')
#define MMD_VideoCodec     MAKE_ID('V','C','D','C')
#define MMD_AudioCodec     MAKE_ID('A','C','D','C')
#define MMD_VideoBitrate   MAKE_ID('V','B','I','T')
#define MMD_AudioBitrate   MAKE_ID('A','B','I','T')
#define MMD_AudioChannels  MAKE_ID('A','C','H','N')
#define MMD_SampleRate     MAKE_ID('S','R','A','T')

/* --- Document ------------------------------------------------------------ */
#define MMD_Subject        MAKE_ID('S','U','B','J')
#define MMD_Keywords       MAKE_ID('K','E','Y','W')
#define MMD_PageCount      MAKE_ID('P','A','G','E')
#define MMD_Producer       MAKE_ID('P','R','D','C')
#define MMD_Creator        MAKE_ID('C','R','T','R')
#define MMD_WordCount      MAKE_ID('W','O','R','D')
#define MMD_CharCount      MAKE_ID('C','H','R','S')

/* --- Common dates / temporal -------------------------------------------- */
#define MMD_CreationDate     MAKE_ID('D','C','R','T')
#define MMD_ModificationDate MAKE_ID('D','M','O','D')
#define MMD_OriginalDate     MAKE_ID('D','O','R','G')
#define MMD_DigitizedDate    MAKE_ID('D','D','I','G')
#define MMD_RecordedDate     MAKE_ID('D','R','E','C')
#define MMD_ReleaseDate      MAKE_ID('D','R','E','L')

/* --- Library / user state ----------------------------------------------- */
#define MMD_Rating         MAKE_ID('R','A','T','E')   /* 0..100 ULONG       */
#define MMD_PlayCount      MAKE_ID('P','C','N','T')
#define MMD_SkipCount      MAKE_ID('S','C','N','T')
#define MMD_LastPlayed     MAKE_ID('L','P','L','Y')
#define MMD_AddedDate      MAKE_ID('A','D','D','D')
#define MMD_Bookmark       MAKE_ID('B','M','R','K')
#define MMD_UserComment    MAKE_ID('U','C','M','T')
#define MMD_Tags           MAKE_ID('T','A','G','S')   /* free-form labels   */
#define MMD_Collection     MAKE_ID('C','O','L','L')

/* --- Embedded resources -------------------------------------------------- */
#define MMD_CoverArt       MAKE_ID('C','O','V','R')
#define MMD_BackCover      MAKE_ID('B','C','O','V')
#define MMD_Booklet        MAKE_ID('B','K','L','T')
#define MMD_Thumbnail      MAKE_ID('T','H','M','B')
#define MMD_Icon           MAKE_ID('I','C','O','N')
#define MMD_Preview        MAKE_ID('P','R','V','W')
#define MMD_Waveform       MAKE_ID('W','A','V','E')
#define MMD_Lyrics3        MAKE_ID('L','Y','R','3')

/* --- External identifiers / database keys ------------------------------- */
#define MMD_UUID                 MAKE_ID('U','U','I','D')
#define MMD_MusicBrainzTrack     MAKE_ID('M','B','T','R')
#define MMD_MusicBrainzAlbum     MAKE_ID('M','B','A','L')
#define MMD_MusicBrainzArtist    MAKE_ID('M','B','A','R')
#define MMD_iTunesID             MAKE_ID('I','T','I','D')
#define MMD_AmazonID             MAKE_ID('A','M','I','D')
#define MMD_IMDbID               MAKE_ID('I','M','D','B')

/*****************************************************************************/
/* Value types                                                                */
/*****************************************************************************/

#define MMVT_UNKNOWN   0
#define MMVT_STRING    1   /* NUL-terminated, system / UTF-8 charset           */
#define MMVT_LONG      2   /* ULONG                                            */
#define MMVT_SLONG     3   /* signed LONG                                      */
#define MMVT_RATIONAL  4   /* struct { LONG num; LONG den; }                   */
#define MMVT_FIXED     5   /* 16.16 signed fixed point (LONG)                  */
#define MMVT_DATE      6   /* ULONG, seconds since 1978-01-01 (Amiga epoch)    */
#define MMVT_FLAGS     7   /* ULONG bitfield                                   */
#define MMVT_GPSCOORD  8   /* struct { LONG lat_um; LONG lon_um; LONG alt_cm; }*/
#define MMVT_BINARY    9   /* opaque blob (mm_NativeKey carries MIME type)      */
#define MMVT_LIST     10   /* sub-list of struct MTMetadata (multi-valued)     */

struct MTRational
{
    LONG mr_Num;
    LONG mr_Den;
};

struct MTGPSCoord
{
    LONG mg_LatMicroDeg;   /* signed micro-degrees                            */
    LONG mg_LonMicroDeg;
    LONG mg_AltCm;
};

/*****************************************************************************/
/* Entry structure                                                            */
/*****************************************************************************/

struct MTMetadata
{
    struct MinNode  mm_Node;       /* private link into the parent list       */
    ULONG           mm_ID;          /* MMD_* 4CC                              */
    ULONG           mm_Type;        /* MMVT_*                                  */
    ULONG           mm_Length;      /* bytes referenced by mm_Data             */
    APTR            mm_Data;        /* type-dependent payload                  */
    STRPTR          mm_NativeKey;   /* optional native tag name (e.g. "TPE1")  */
    STRPTR          mm_MIME;        /* set when mm_Type == MMVT_BINARY         */
    ULONG           mm_Flags;       /* MMF_*                                   */
    LONG            mm_GroupTag;    /* optional language / variant tag         */
};

#define MMF_OWNS_DATA      (1L<<0)   /* free mm_Data when entry disposed       */
#define MMF_OWNS_KEY       (1L<<1)
#define MMF_OWNS_MIME      (1L<<2)
#define MMF_READONLY       (1L<<3)   /* source cannot be modified              */
#define MMF_FROM_SIDECAR   (1L<<4)   /* came from MMTD sidecar, not source     */
#define MMF_EXTRACTED      (1L<<5)   /* produced asynchronously after extract  */

/*****************************************************************************/
/* Construction tag space (consumed by AllocMTMetadataA)                      */
/*****************************************************************************/

#define MMA_ID         (MTA_Dummy+260)
#define MMA_Type       (MTA_Dummy+261)
#define MMA_Length     (MTA_Dummy+262)
#define MMA_Data       (MTA_Dummy+263)
#define MMA_NativeKey  (MTA_Dummy+264)
#define MMA_MIME       (MTA_Dummy+265)
#define MMA_Flags      (MTA_Dummy+266)
#define MMA_GroupTag   (MTA_Dummy+267)
#define MMA_OwnsData   (MTA_Dummy+268)
#define MMA_StringVal  (MTA_Dummy+269)
#define MMA_LongVal    (MTA_Dummy+270)
#define MMA_DateVal    (MTA_Dummy+271)

/*****************************************************************************/
/* Iteration                                                                  */
/*****************************************************************************/

struct MTMetadataIterator
{
    APTR    mmi_State;       /* private, populated by NextMTMetadata          */
    ULONG   mmi_FilterID;    /* 0 = all, else only this MMD_*                  */
    ULONG   mmi_Flags;       /* MMIF_*                                         */
};

#define MMIF_INCLUDE_RAW    (1L<<0)  /* include entries with no canonical ID  */
#define MMIF_CANONICAL_ONLY (1L<<1)  /* skip subclass-private 4CCs            */

/*****************************************************************************/
/* Method messages                                                            */
/*****************************************************************************/

#define MTM_GETMETADATA     (MTM_Dummy+0x80)
#define MTM_SETMETADATA     (MTM_Dummy+0x81)
#define MTM_LISTMETADATA    (MTM_Dummy+0x82)
#define MTM_EXTRACTMETADATA (MTM_Dummy+0x83)
#define MTM_GETRAWMETADATA  (MTM_Dummy+0x84)
#define MTM_SETRAWMETADATA  (MTM_Dummy+0x85)
#define MTM_WRITEMETADATA   (MTM_Dummy+0x86)
#define MTM_GETCOVERART     (MTM_Dummy+0x87)

struct mtGetMetadata
{
    ULONG           MethodID;
    ULONG           mgmd_ID;
    struct MTMetadata *mgmd_Result;     /* filled by subclass; lifetime owned by lib */
};

struct mtSetMetadata
{
    ULONG           MethodID;
    struct MTMetadata *msmd_Entry;       /* caller-owned; subclass copies what it keeps */
};

struct mtListMetadata
{
    ULONG           MethodID;
    struct List    *mlmd_List;           /* List of struct MTMetadata          */
    ULONG           mlmd_Flags;          /* MMIF_*                              */
};

struct mtExtractMetadata
{
    ULONG           MethodID;
    ULONG           memd_Flags;          /* MTMXF_*                             */
    APTR            memd_SignalTask;     /* signalled on completion if non-NULL */
    UBYTE           memd_SignalBit;
};

#define MTMXF_FULL          (1L<<0)   /* scan full file (slow) for complete tags*/
#define MTMXF_COVER_ART     (1L<<1)
#define MTMXF_WAVEFORM      (1L<<2)
#define MTMXF_THUMBNAIL     (1L<<3)
#define MTMXF_SIDECAR       (1L<<4)   /* also consult MMTD sidecar if present   */

struct mtGetRawMetadata
{
    ULONG           MethodID;
    STRPTR          mgrm_Key;            /* native tag name                    */
    struct MTMetadata *mgrm_Result;
};

struct mtSetRawMetadata
{
    ULONG           MethodID;
    STRPTR          msrm_Key;
    struct MTMetadata *msrm_Entry;
};

struct mtWriteMetadata
{
    ULONG           MethodID;
    ULONG           mwmd_Mode;           /* MTMWM_*                             */
    STRPTR          mwmd_Sidecar;        /* optional explicit sidecar path     */
};

#define MTMWM_INPLACE   1   /* write back into the source where supported    */
#define MTMWM_SIDECAR   2   /* always write an MMTD sidecar next to the source*/
#define MTMWM_AUTO      3   /* in-place if supported, otherwise sidecar       */

struct mtGetCoverArt
{
    ULONG           MethodID;
    ULONG           mgca_Index;          /* 0 = primary cover                  */
    struct MTMetadata *mgca_Result;
};

/*****************************************************************************/
/* Object-level attributes                                                    */
/*****************************************************************************/

#define MTA_MetadataReady   (MTA_Dummy+250)  /* BOOL: async extraction done   */
#define MTA_MetadataDirty   (MTA_Dummy+251)  /* BOOL: pending write           */
#define MTA_MetadataList    (MTA_Dummy+252)  /* struct List * (read-only)     */
#define MTA_MetadataCount   (MTA_Dummy+253)  /* ULONG: entries known          */

/* Remote / database metadata lookup (CDDB, MusicBrainz, …) is defined in
 * metadataproviderclass.h as a sibling protocol to local tag extraction. */

#endif /* LIBRARIES_METADATACLASS_H */
