/*
 * capabilityclass.h - capability introspection (V50).
 *
 * Classic datatypes.library exposes GetDTMethods(), which returns a flat
 * ULONG array of supported BOOPSI method IDs. That answers "does this class
 * implement DTM_WRITE?" but not "in what format?" or "with what constraints?".
 *
 * mediatypes.library adds layered introspection:
 *
 *   1. MTI_* interface bitmap  - coarse domains (metadata, timeline, …)
 *   2. Per-method MTCapability   - method ID, flags, human name
 *   3. MTWriteCapability         - format-aware DTM_WRITE / MTM_WRITE detail
 *
 * Layer (3) is the fix for the classic fall-through problem where DTM_WRITE
 * with DTWM_RAW silently produces IFF from a picture root class.
 *
 * DESCRIPTOR CHUNK (MTCA)
 * -----------------------
 * The existing IFF DTYP envelope is extended with an optional MTCA chunk,
 * sibling to MIME and DTTL. Classic datatypes.library readers skip unknown
 * chunks, so one .descriptor file serves both systems:
 *
 *   FORM DTYP
 *     DTHD   required header
 *     MIME   optional mediatypes MIME aliases
 *     MTCA   optional static capability declaration (this header)
 *     MTIF   optional runtime interface table (see mtinterface.h)
 *     DTTL   optional classic tool list
 *     DTTG   optional creation tags
 *
 * MTCA chunk layout (version 1, big-endian ULONGs, IFF word padding on
 * trailing strings):
 *
 *   ULONG  mtca_Version      = 1
 *   ULONG  mtca_Interfaces  MTI_* bitmask
 *   ULONG  mtca_MethodCount
 *
 *   repeat mtca_MethodCount:
 *       ULONG  mtcm_MethodID    DTM_* / MTM_* (same numeric values)
 *       ULONG  mtcm_Flags       MTCF_*
 *       ULONG  mtcm_FormatCount meaningful for MTM_WRITE / DTM_WRITE
 *       repeat mtcm_FormatCount:
 *           ULONG  mtcf_Flags    MWCF_*
 *           ULONG  mtcf_GroupID  GID_* or 0
 *           STR    mtcf_MIME    NUL-terminated MIME type string
 *
 * A native-format writer declares MTM_WRITE with one format entry carrying
 * MWCF_NATIVE. The MIME string may be empty (infer from MIME chunk / class)
 * or repeat the primary MIME alias. Additional mtcf_MIME values list other
 * export targets the class can encode to.
 *
 * Example JPEG descriptor excerpt:
 *
 *   MTCA: Interfaces=MTI_IDENTITY|MTI_SOURCE|MTI_METADATA|MTI_PRESENTATION
 *         Method MTM_DRAW
 *         Method MTM_WRITE formats:
 *           MWCF_NATIVE "image/jpeg"
 *
 * Tools can populate Save-As format lists from MTCA alone, without
 * instantiating every mediatype class. At object creation time the class
 * may refine or override descriptor claims via MTA_Capabilities.
 */

#ifndef LIBRARIES_CAPABILITYCLASS_H
#define LIBRARIES_CAPABILITYCLASS_H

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
#ifndef LIBRARIES_MEDIATYPES_H
#include <libraries/mediatypes.h>
#endif

/*****************************************************************************/
/* IFF chunk ID                                                              */
/*****************************************************************************/

#define ID_MTCA   MAKE_ID('M','T','C','A')   /* Mediatypes CApabilities       */

#define MTCA_VERSION_1      1

/*****************************************************************************/
/* Coarse interface bitmap (MTI_*)                                           */
/*****************************************************************************/

#define MTI_IDENTITY        (1L<<0)
#define MTI_SOURCE          (1L<<1)
#define MTI_METADATA        (1L<<2)
#define MTI_PRESENTATION    (1L<<3)
#define MTI_DOCUMENT        (1L<<4)
#define MTI_TIMELINE        (1L<<5)
#define MTI_CONTAINER       (1L<<6)
#define MTI_FILTER          (1L<<7)
#define MTI_PERSISTENCE     (1L<<8)
#define MTI_RESOURCE        (1L<<9)

/*****************************************************************************/
/* Per-method capability flags (MTCF_*)                                      */
/*****************************************************************************/

#define MTCF_ASYNC              (1L<<0)
#define MTCF_READONLY           (1L<<1)   /* method reads only, no mutation */
#define MTCF_LOSSY              (1L<<2)
#define MTCF_PARTIAL              (1L<<3)   /* works on progressive input   */
#define MTCF_NATIVE_FORMAT      (1L<<4)   /* single native write format   */
#define MTCF_DESCRIPTOR         (1L<<5)   /* came from MTCA chunk          */
#define MTCF_RUNTIME            (1L<<6)   /* came from class OM_GET        */

/*****************************************************************************/
/* Write-format flags (MWCF_*)                                               */
/*****************************************************************************/

#define MWCF_NATIVE             (1L<<0)   /* class on-disk / native format  */
#define MWCF_LOSSY              (1L<<1)
#define MWCF_PROGRESSIVE        (1L<<2)
#define MWCF_PRESERVES_METADATA (1L<<3)
#define MWCF_REQUIRES_FULL_LOAD (1L<<4)
#define MWCF_PRODUCES_SCANLINES (1L<<5)
#define MWCF_CONSUMES_SCANLINES (1L<<6)
#define MWCF_PRODUCES_FRAMES    (1L<<7)
#define MWCF_CONSUMES_FRAMES    (1L<<8)
#define MWCF_PRODUCES_PCM       (1L<<9)
#define MWCF_CONSUMES_PCM       (1L<<10)

/*****************************************************************************/
/* In-memory capability records                                              */
/*****************************************************************************/

struct MTWriteCapability
{
    struct MinNode  mwc_Node;
    ULONG           mwc_Flags;          /* MWCF_*                             */
    ULONG           mwc_GroupID;        /* GID_* or 0                         */
    STRPTR          mwc_MIME;           /* owned string; may be "" for native */
};

struct MTCapability
{
    struct MinNode      mc_Node;
    ULONG               mc_MethodID;    /* MTM_* / DTM_*                      */
    ULONG               mc_Flags;       /* MTCF_*                             */
    STRPTR              mc_Name;        /* optional human label               */
    struct List         mc_WriteFormats; /* List of MTWriteCapability         */
};

/*****************************************************************************/
/* Object / MediaType attributes                                             */
/*****************************************************************************/

/*****************************************************************************/
/* Planned library LVOs (V50+)                                               */
/*                                                                           */
/* struct List *ListMediaTypeCapabilities(struct MediaType *mt);               */
/* struct List *ListMTCapabilities(Object *o);                                 */
/* struct MTCapability *FindMTCapability(Object *o, ULONG method, STRPTR mime);*/
/* BOOL MTSupports(Object *o, ULONG method);                                   */
/* BOOL MTSupportsFormat(Object *o, ULONG method, STRPTR mime);                 */
/* BOOL MediaTypeSupportsFormat(struct MediaType *mt, ULONG method, STRPTR mime);*/
/* void FreeMTCapabilityList(struct List *list);                              */
/*                                                                           */
/* ListMediaTypeCapabilities() reads the MTCA chunk loaded with the            */
/* descriptor. ListMTCapabilities() merges descriptor data with runtime        */
/* class claims (runtime wins on conflict). MediaTypeSupportsFormat() lets     */
/* Save-As requesters query write targets before NewMTObjectA().               */
/*                                                                           */
/* Implemented in V51.1 (see <libraries/mtinterface.h>):                     */
/*   ListMediaTypesA()       - enumerate types by MTIID_* / MTI_* / group /   */
/*                             MTCA method / MIME                             */
/*   MediaTypeHasInterface() - type-level MTIID_* query                       */
/*   GetMTInterfaceA()       - per-object versioned method tables            */
/* The fine-grained MTCapability list LVOs above remain planned; MTLT_Method */
/* and MTLT_MIME already cover the common MTCA queries.                      */
/*****************************************************************************/

#endif /* LIBRARIES_CAPABILITYCLASS_H */
