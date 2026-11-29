/*
 * metadataproviderclass.h - remote / database metadata lookup (V50).
 *
 * Local metadata (IFF chunks, ID3, EXIF, MP4 atoms) is handled by the
 * metadataclass API. CDDB, FreeDB, MusicBrainz, and similar services
 * require a second path: derive a content fingerprint from the media,
 * query a remote or cached database, and merge the returned tags into the
 * object's canonical MMD_* model.
 *
 * mediatypes.library defines the fingerprint + provider + lookup contract;
 * individual protocol implementations live in separate modules:
 *
 *   mediatypes:provider/cddb.mediatype
 *   mediatypes:provider/musicbrainz.mediatype
 *   mediatypes:provider/freedb.mediatype
 *
 * Typical audio-CD workflow:
 *
 *   1. container.mediatype exposes TOC / track layout.
 *   2. ExtractMTFingerprintA() or MTM_GETFINGERPRINT returns MMFP_CDTOC.
 *   3. LookupMTMetadataA() sends the fingerprint to a registered provider.
 *   4. Provider returns MMD_Title, MMD_Artist, MMD_Album, MMD_Genre, ...
 *   5. Caller merges via SetMTMetadataA() or ApplyMTLookupResultA().
 *
 * The same contract supports ISBN lookup for documents, IMDB/TMDb IDs for
 * video, and MusicBrainz recording IDs when already partially known. The
 * library caches responses in an IFF MMLK (Mediatypes Metadata LooKup cache)
 * sidecar or an application catalogue database.
 */

#ifndef LIBRARIES_METADATAPROVIDERCLASS_H
#define LIBRARIES_METADATAPROVIDERCLASS_H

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
#ifndef LIBRARIES_METADATACLASS_H
#include <libraries/metadataclass.h>
#endif

/*****************************************************************************/
/* IFF cache chunk for lookup results                                        */
/*****************************************************************************/

#define ID_MMLK   MAKE_ID('M','M','L','K')   /* Mediatypes Metadata LooKup     */

/*****************************************************************************/
/* Fingerprint types                                                         */
/*****************************************************************************/

#define MMFP_UNKNOWN        0
#define MMFP_CDTOC          1   /* 32-bit FreeDB/CDDB disc ID + track count  */
#define MMFP_CDTEXT         2   /* raw CD-TEXT blob if present               */
#define MMFP_ISRC           3   /* single-track ISRC                         */
#define MMFP_MUSICBRAINZ    4   /* MusicBrainz recording/release ID string   */
#define MMFP_ACOUSTID       5   /* AcoustID fingerprint (future)             */
#define MMFP_SHA256         6   /* file content hash                         */
#define MMFP_ISBN           7   /* document ISBN-10/13                       */
#define MMFP_IMDB           8   /* IMDB title id                             */
#define MMFP_TMDb           9   /* TMDb movie/show id                        */
#define MMFP_UPC            10  /* barcode / UPC/EAN for retail discs        */
#define MMFP_CUSTOM         11  /* provider-specific; mm_NativeKey required  */

struct MTFingerprint
{
    ULONG           mf_Type;        /* MMFP_*                                  */
    ULONG           mf_Length;      /* bytes at mf_Data                        */
    APTR            mf_Data;
    STRPTR          mf_NativeKey;   /* optional provider-specific label        */
    ULONG           mf_Flags;       /* MMFF_*                                  */
};

#define MMFF_OWNS_DATA      (1L<<0)

/*****************************************************************************/
/* Provider identity                                                         */
/*****************************************************************************/

#define MMPI_Cddb           MAKE_ID('C','D','D','B')
#define MMPI_FreeDb         MAKE_ID('F','R','D','B')
#define MMPI_MusicBrainz    MAKE_ID('M','B','R','Z')
#define MMPI_Amazon         MAKE_ID('A','M','Z','N')
#define MMPI_Gnudb          MAKE_ID('G','N','D','B')
#define MMPI_Custom         MAKE_ID('C','U','S','T')

struct MTMetadataProvider
{
    struct MinNode  mmp_Node;
    ULONG           mmp_ID;         /* MMPI_* or custom 4CC                    */
    STRPTR          mmp_Name;       /* "FreeDB", "MusicBrainz", ...            */
    ULONG           mmp_Flags;      /* MMPF_*                                  */
    ULONG           mmp_FingerprintTypes; /* bitmask of supported MMFP_*       */
};

#define MMPF_NETWORK        (1L<<0)   /* requires TCP stack                    */
#define MMPF_CACHED         (1L<<1)   /* may return stale cached data          */
#define MMPF_OFFLINE_OK     (1L<<2)   /* works from local cache only           */

/*****************************************************************************/
/* Lookup request / result                                                   */
/*****************************************************************************/

struct MTMetadataLookup
{
    struct MTFingerprint  mml_Fingerprint;
    ULONG                 mml_ProviderID;  /* MMPI_* or 0 = auto-select      */
    ULONG                 mml_Flags;       /* MMLF_*                           */
    struct List          *mml_Results;     /* List of MTMetadata on success    */
    LONG                  mml_Status;       /* MTERROR_*                        */
    STRPTR                mml_ErrorString;
};

#define MMLF_MERGE          (1L<<0)   /* merge into object after lookup      */
#define MMLF_OVERWRITE      (1L<<1)   /* replace existing canonical tags     */
#define MMLF_USE_CACHE      (1L<<2)   /* consult MMLK cache first            */
#define MMLF_WRITE_CACHE    (1L<<3)   /* persist response to MMLK sidecar    */
#define MMLF_COVER_ART      (1L<<4)   /* fetch embedded/disc art if offered  */
#define MMLF_ASYNC          (1L<<5)   /* non-blocking; signal on completion  */

/*****************************************************************************/
/* Lookup tags (MMLA_*)                                                      */
/*****************************************************************************/

#define MMLA_Dummy          (TAG_USER + 0x8100)

#define MMLA_Fingerprint    (MMLA_Dummy+1)   /* struct MTFingerprint *       */
#define MMLA_Object         (MMLA_Dummy+2)   /* infer fingerprint from obj   */
#define MMLA_ProviderID     (MMLA_Dummy+3)   /* MMPI_* or 0                    */
#define MMLA_Flags          (MMLA_Dummy+4)   /* MMLF_*                         */
#define MMLA_SignalTask     (MMLA_Dummy+5)   /* APTR Task * for async          */
#define MMLA_SignalBit      (MMLA_Dummy+6)   /* ULONG                          */
#define MMLA_CachePath      (MMLA_Dummy+7)   /* STRPTR MMLK sidecar path       */

/*****************************************************************************/
/* BOOPSI method (subclass / provider)                                        */
/*****************************************************************************/

#define MTM_GETFINGERPRINT  (MTM_Dummy+0x90)

struct mtGetFingerprint
{
    ULONG               MethodID;
    ULONG               mgfp_Type;       /* requested MMFP_* or 0 = best    */
    struct MTFingerprint *mgfp_Result;
};

/*****************************************************************************/
/* Planned library LVOs (V50+)                                               */
/*                                                                           */
/* struct MTFingerprint *ExtractMTFingerprintA(Object *, struct TagItem *);  */
/* struct List *LookupMTMetadataA(struct TagItem *attrs);                    */
/* LONG ApplyMTLookupResultA(Object *, struct List *results, ULONG flags);   */
/* LONG RegisterMTMetadataProviderA(struct TagItem *attrs);                  */
/* LONG UnregisterMTMetadataProviderA(ULONG providerID);                     */
/* struct List *ListMTMetadataProviders(void);                               */
/* LONG ReadMTMetadataCache(Object *, STRPTR path);                          */
/* LONG WriteMTMetadataCache(Object *, STRPTR path);                           */
/*                                                                           */
/* LookupMTMetadataA() selects a provider by fingerprint type and MMPI_* hint, */
/* performs the query (sync or async per MMLF_ASYNC), and returns a list of  */
/* MTMetadata entries in canonical MMD_* form ready for SetMTMetadataA().      */
/*****************************************************************************/

#endif /* LIBRARIES_METADATAPROVIDERCLASS_H */
