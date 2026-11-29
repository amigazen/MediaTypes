/*
 * mediatypes.h - mediatypes.library public types and constants (V51).
 *
 * Mirrors <datatypes/datatypes.h> with MediaType naming. Source-type
 * values 1-5 match datatypes.library DTST_* for transparent shim use.
 */

#ifndef LIBRARIES_MEDIATYPES_H
#define LIBRARIES_MEDIATYPES_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef EXEC_LISTS_H
#include <exec/lists.h>
#endif
#ifndef EXEC_NODES_H
#include <exec/nodes.h>
#endif
#ifndef EXEC_LIBRARIES_H
#include <exec/libraries.h>
#endif
#ifndef LIBRARIES_IFFPARSE_H
#include <libraries/iffparse.h>
#endif
#ifndef DOS_DOS_H
#include <dos/dos.h>
#endif

#define MEDIATYPESNAME       "mediatypes.library"
#define MEDIATYPES_VERSION   51

/* DTDesc FORM DTYP plus optional extension chunks classic readers skip. */
#ifndef ID_DTYP
#define ID_DTYP              MAKE_ID('D','T','Y','P')
#endif
#ifndef ID_DTHD
#define ID_DTHD              MAKE_ID('D','T','H','D')
#endif
#define ID_MIME              MAKE_ID('M','I','M','E')
#define ID_MTCA              MAKE_ID('M','T','C','A')
#define ID_MTCL              MAKE_ID('M','T','C','L')
#define ID_MTPR              MAKE_ID('M','T','P','R')
#define ID_TOOL              MAKE_ID('D','T','T','L')
#define ID_TAGS              MAKE_ID('D','T','T','G')

/*****************************************************************************/

struct MediaTypeHeader
{
    STRPTR   mth_Name;
    STRPTR   mth_BaseName;
    STRPTR   mth_Pattern;
    WORD    *mth_Mask;
    ULONG    mth_GroupID;
    ULONG    mth_ID;
    WORD     mth_MaskLen;
    WORD     mth_Pad;
    UWORD    mth_Flags;
    UWORD    mth_Priority;
};

#define MTHSIZE   sizeof(struct MediaTypeHeader)

#define MTF_TYPE_MASK   0x000F
#define MTF_BINARY      0x0000
#define MTF_ASCII       0x0001
#define MTF_IFF         0x0002
#define MTF_MISC        0x0003
#define MTF_CASE        0x0010
#define MTF_SYSTEM1     0x1000

/*
 * Prefer classic datatypes GID_* when that header is already visible;
 * otherwise define the same values. Always add GID_FILTER (mediatypes-only).
 */
#ifndef DATATYPES_DATATYPES_H
#ifndef GID_SYSTEM
#define GID_SYSTEM      MAKE_ID('s','y','s','t')
#endif
#ifndef GID_TEXT
#define GID_TEXT        MAKE_ID('t','e','x','t')
#endif
#ifndef GID_DOCUMENT
#define GID_DOCUMENT    MAKE_ID('d','o','c','u')
#endif
#ifndef GID_SOUND
#define GID_SOUND       MAKE_ID('s','o','u','n')
#endif
#ifndef GID_INSTRUMENT
#define GID_INSTRUMENT  MAKE_ID('i','n','s','t')
#endif
#ifndef GID_MUSIC
#define GID_MUSIC       MAKE_ID('m','u','s','i')
#endif
#ifndef GID_PICTURE
#define GID_PICTURE     MAKE_ID('p','i','c','t')
#endif
#ifndef GID_ANIMATION
#define GID_ANIMATION   MAKE_ID('a','n','i','m')
#endif
#ifndef GID_MOVIE
#define GID_MOVIE       MAKE_ID('m','o','v','i')
#endif
#endif /* !DATATYPES_DATATYPES_H */
#ifndef GID_FILTER
#define GID_FILTER      MAKE_ID('f','i','l','t')
#endif

/*****************************************************************************/

struct MTHookContext
{
    struct Library       *mthc_SysBase;
    struct Library       *mthc_DOSBase;
    struct Library       *mthc_IFFParseBase;
    struct Library       *mthc_UtilityBase;
    BPTR                  mthc_Lock;
    struct FileInfoBlock *mthc_FIB;
    BPTR                  mthc_FileHandle;
    struct IFFHandle     *mthc_IFF;
    STRPTR                mthc_Buffer;
    ULONG                 mthc_BufferLength;
};

/*****************************************************************************/

struct MediaType
{
    struct Node           mtn_Node1;
    struct Node           mtn_Node2;
    struct MediaTypeHeader *mtn_Header;
    struct List           mtn_ToolList;
    STRPTR                mtn_FunctionName;
    struct TagItem       *mtn_AttrList;
    ULONG                 mtn_Length;
    ULONG                 mtn_UseCnt;
    ULONG                 mtn_SysFlags;
    STRPTR                mtn_Token;
    ULONG (*mtn_Function)(struct MTHookContext *);
    struct List           mtn_MimeList;
    ULONG                 mtn_Interfaces;      /* MTI_* from MTCA chunk      */
    struct List           mtn_CapabilityList;  /* struct MTCapability        */
    struct List           mtn_IfaceList;       /* struct MTIfaceEntry (MTIF) */
    ULONG                 mtn_Flags;           /* MTNF_*                     */
};

/* MediaType node flags (mtn_Flags) */
#define MTNF_PLUGIN_CHECKED (1L<<0) /* plugin Lock()/LibList result cached  */
#define MTNF_PLUGIN_PRESENT (1L<<1) /* native LIBS:MediaTypes/<base>.mediatype */
#define MTNF_IFACE_EXPLICIT (1L<<2) /* mtn_IfaceList came from an MTIF chunk */
/* Prefer layout-size re-decode (SVG etc.); viewers may still FastScale. */
#define MTNF_SCALABLE       (1L<<3)

#define MTNSIZE   sizeof(struct MediaType)

/*****************************************************************************/

#ifndef DATATYPES_DATATYPES_H
struct ToolNode;
struct Tool;
#endif
struct MTMethod;

#ifndef MTMETHODS
#define MTMETHODS
struct MTMethods
{
    struct MTMethod *mtm_Methods;
};
#endif

/*****************************************************************************/

struct MTErrorInfo
{
    LONG    mei_Code;
    LONG    mei_SubCode;
    STRPTR  mei_String;
};

/*****************************************************************************/

#define MTERROR_OK                       0
#define MTERROR_UNKNOWN_MEDIATYPE       2100
#define MTERROR_COULDNT_SAVE            2101
#define MTERROR_COULDNT_OPEN            2102
#define MTERROR_COULDNT_SEND_MESSAGE     2103
#define MTERROR_COULDNT_OPEN_CLIPBOARD    2104
#define MTERROR_RESERVED                  2105
#define MTERROR_UNKNOWN_COMPRESSION       2106
#define MTERROR_NOT_ENOUGH_DATA           2107
#define MTERROR_INVALID_DATA              2108
#define MTERROR_NOT_AVAILABLE             2109
#define MTERROR_PARAM_INVALID             2110
#define MTERROR_NO_MEMORY                 2111
#define MTERROR_BAD_HANDLE                2112
#define MTERROR_NOT_FOUND                 2113
#define MTERROR_DESCRIPTOR                2114
#define MTERROR_UNSUPPORTED               2115
#define MTERROR_NOTREADY                  2116
#define MTERROR_ABORTED                   2117
#define MTERROR_OWNERSHIP                 2118

/*****************************************************************************/

#ifndef LIBRARIES_MTBUFFER_H
#include <libraries/mtbuffer.h>
#endif
#ifndef LIBRARIES_MTSOURCE_H
#include <libraries/mtsource.h>
#endif
#ifndef LIBRARIES_MTIMAGE_H
#include <libraries/mtimage.h>
#endif
#ifndef LIBRARIES_MTDECODER_H
#include <libraries/mtdecoder.h>
#endif

struct MediaTypesLib;

#endif /* LIBRARIES_MEDIATYPES_H */
