/*
 * conversionclass.h - format catalogue and conversion-path discovery (V50).
 *
 * A graphics (or audio, document, …) conversion tool needs three views of
 * the mediatypes registry without hard-coding format knowledge:
 *
 *   1. Load formats   - everything the system can open / sniff for a domain
 *   2. Save formats   - everything a subclass can write (native + export)
 *   3. Conversions    - which source MIME -> destination MIME pairs work
 *
 * Data for (1) and (2) comes from the descriptor registry (DTHD + MIME +
 * MTCA chunks). Item (3) is derived:
 *
 *   * Same-class round-trip when one MediaType reads and writes the same MIME.
 *   * Cross-format paths via the domain root broker (picture.mediatype,
 *     music.mediatype, …) when a reader and a writer exist in the same
 *     GID_* group and the broker can negotiate a pipeline (scanline, PCM,
 *     frame, or paragraph stream).
 *   * Extended paths when a filter.mediatype subclass bridges pixel/sample
 *     formats the broker cannot match directly.
 *
 * Typical graphics converter workflow:
 *
 *   loadList  = EnumerateMTFormatsA(MTEFA_GroupID, GID_PICTURE,
 *                                     MTEFA_Flags, MTFF_READABLE, TAG_END);
 *   saveList  = EnumerateMTFormatsA(MTEFA_GroupID, GID_PICTURE,
 *                                     MTEFA_Flags, MTFF_WRITABLE, TAG_END);
 *   convList  = EnumerateMTConversionsA(MTCA_GroupID, GID_PICTURE, TAG_END);
 *
 *   // UI: two listboxes from loadList / saveList; enable Convert when
 *   // FindMTConversionPathA(srcMime, dstMime, GID_PICTURE, TAG_END) != NULL
 *
 * EnumerateMTFormatsA() never instantiates a class. EnumerateMTConversionsA()
 * never loads file bytes — it only consults registry + MTCA declarations and
 * applies broker rules documented in mediatypes-design-notes.md §5.
 */

#ifndef LIBRARIES_CONVERSIONCLASS_H
#define LIBRARIES_CONVERSIONCLASS_H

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
#ifndef LIBRARIES_CAPABILITYCLASS_H
#include <libraries/capabilityclass.h>
#endif

/*****************************************************************************/
/* Format catalogue entry                                                    */
/*****************************************************************************/

struct MTFormatEntry
{
    struct MinNode  mfe_Node;
    STRPTR          mfe_MIME;           /* primary MIME or "" if pattern-only */
    STRPTR          mfe_BaseName;       /* mediatype class basename           */
    STRPTR          mfe_Name;           /* human name from DTHD               */
    ULONG           mfe_GroupID;        /* GID_PICTURE, GID_MUSIC, …          */
    ULONG           mfe_Flags;          /* MTFF_*                             */
    struct MediaType *mfe_MediaType;    /* registry record; not retained      */
};

#define MTFF_READABLE           (1L<<0)   /* registered opener / sniffer      */
#define MTFF_WRITABLE           (1L<<1)   /* MTCA declares MTM_WRITE          */
#define MTFF_NATIVE_READ        (1L<<2)   /* MWCF_NATIVE on read side         */
#define MTFF_NATIVE_WRITE       (1L<<3)   /* MWCF_NATIVE on write side        */
#define MTFF_LOSSY              (1L<<4)
#define MTFF_PARTIAL            (1L<<5)   /* progressive / streaming OK       */
#define MTFF_REQUIRES_FULL_LOAD (1L<<6)

/*****************************************************************************/
/* Conversion path entry                                                     */
/*****************************************************************************/

struct MTConversionPath
{
    struct MinNode  mcp_Node;
    STRPTR          mcp_SourceMIME;
    STRPTR          mcp_DestMIME;
    ULONG           mcp_GroupID;
    ULONG           mcp_Flags;          /* MTCP_*                             */
    STRPTR          mcp_SourceBase;     /* reader class basename              */
    STRPTR          mcp_DestBase;       /* writer class basename              */
    STRPTR          mcp_FilterBase;     /* optional filter.mediatype name     */
};

#define MTCP_DIRECT             (1L<<0)   /* single class read+write          */
#define MTCP_BROKERED           (1L<<1)   /* domain root broker pipeline      */
#define MTCP_VIA_FILTER         (1L<<2)   /* filter splice required           */
#define MTCP_LOSSY              (1L<<3)
#define MTCP_STREAMING          (1L<<4)   /* broker can stream intermediate   */
#define MTCP_REQUIRES_FULL_LOAD (1L<<5)

/*****************************************************************************/
/* EnumerateMTFormatsA tags (MTEFA_*)                                        */
/*****************************************************************************/

#define MTEFA_Dummy             (TAG_USER + 0x8200)

#define MTEFA_GroupID           (MTEFA_Dummy+1)   /* ULONG GID_*              */
#define MTEFA_Flags             (MTEFA_Dummy+2)   /* MTFF_* filter mask       */
#define MTEFA_RequireFlags      (MTEFA_Dummy+3)   /* all bits must be set     */
#define MTEFA_MIME              (MTEFA_Dummy+4)   /* restrict to one MIME     */
#define MTEFA_BaseName          (MTEFA_Dummy+5)   /* restrict to one class    */

/*****************************************************************************/
/* EnumerateMTConversionsA / FindMTConversionPathA tags (MTCA_*)             */
/* (MTCA_ = Mediatypes Conversion Attributes — not the MTCA capability chunk)*/
/*****************************************************************************/

#define MTCA_Dummy              (TAG_USER + 0x8280)

#define MTCA_GroupID            (MTCA_Dummy+1)
#define MTCA_SourceMIME         (MTCA_Dummy+2)
#define MTCA_DestMIME           (MTCA_Dummy+3)
#define MTCA_RequireStreaming   (MTCA_Dummy+4)   /* BOOL: exclude full-load  */
#define MTCA_AllowLossy         (MTCA_Dummy+5)   /* BOOL default TRUE        */

/*****************************************************************************/
/* Domain broker entry points (parallel per GID_*)                           */
/*****************************************************************************/

#define MTEPF_READ              (1L<<0)
#define MTEPF_WRITE             (1L<<1)
#define MTEPF_ALL               (MTEPF_READ|MTEPF_WRITE)

/*****************************************************************************/
/* Library LVOs (V51.3+: -540 .. -582)                                        */
/*                                                                           */
/* struct List *EnumerateMTFormatsA(struct TagItem *attrs);                    */
/* void FreeMTFormatList(struct List *list);                                   */
/* struct List *EnumerateMTConversionsA(struct TagItem *attrs);                */
/* void FreeMTConversionList(struct List *list);                               */
/* struct MTConversionPath *FindMTConversionPathA(struct TagItem *attrs);      */
/* void FreeMTConversionPath(struct MTConversionPath *path);                   */
/* BOOL MTCanConvertA(STRPTR srcMime, STRPTR destMime, ULONG groupID,          */
/*                    struct TagItem *attrs);                                  */
/* Object *ConvertMTPictureA(Object *src, STRPTR destMime,                     */
/*                           struct TagItem *attrs);                           */
/*                                                                           */
/* ConvertMTPictureA() builds a destination writer object that shares the      */
/* source MTImage (same GID_PICTURE medium). Call SaveMTObject() then          */
/* DisposeMTObject() on the result. Encode tags (JPEG quality, PNG level) may  */
/* be passed through SaveMTObject's attr list.                                 */
/*                                                                           */
/* EnumeratePictureFormats() is equivalent to EnumerateMTFormatsA() with       */
/* MTEFA_GroupID=GID_PICTURE.                                                  */
/*****************************************************************************/

#endif /* LIBRARIES_CONVERSIONCLASS_H */
