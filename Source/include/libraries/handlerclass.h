/*
 * handlerclass.h - Open With / application handler registry (V50).
 *
 * Classic datatypes.library attaches a small fixed tool list (DTTL chunk,
 * TW_INFO..TW_MAIL) to each DataType descriptor and exposes FindToolNodeA()
 * / LaunchToolA(). That model is sufficient for a single default viewer per
 * role but cannot express:
 *
 *   * Multiple third-party apps claiming the same MIME type or extension.
 *   * User-chosen defaults ("always open PNGs with PaintZen").
 *   * Handler ranking, versioning, or capability-qualified matching
 *     ("can edit", "can convert to PNG", "can play").
 *   * Runtime registration by installers without rewriting descriptors.
 *   * A unified "Open With..." enumeration for Workbench, MultiView-style
 *     shells, and CLI tools.
 *
 * mediatypes.library therefore maintains a handler registry that merges
 * three sources in priority order:
 *
 *   1. User preference store     (ENV:Mediatypes/Handlers/ or MMDB record)
 *   2. Application registrations (DEVS:Mediatypes/Handlers/*.handler IFF)
 *   3. Descriptor DTTL tools       (legacy compatibility, lowest priority)
 *
 * Each handler entry describes an executable (or ARexx/Workbench launch
 * recipe), the media it accepts, the roles it fulfils, and optional
 * capability requirements. FindMTHandlerA() / EnumerateMTHandlersA() search
 * this merged list; LaunchMTHandlerA() is the expanded LaunchMTToolA().
 *
 * Descriptor files may embed an optional MTHD chunk (Mediatypes HanDler) that
 * carries the same IFF layout as standalone .handler registration files.
 * Classic datatypes readers skip MTHD silently, just like MIME.
 */

#ifndef LIBRARIES_HANDLERCLASS_H
#define LIBRARIES_HANDLERCLASS_H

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
/* IFF registration / sidecar chunk                                          */
/*****************************************************************************/

#define ID_MTHD   MAKE_ID('M','T','H','D')   /* Mediatypes HanDler block     */
#define ID_MHND   MAKE_ID('M','H','N','D')   /* Mediatypes HaNDler entry     */

/*****************************************************************************/
/* Handler roles (superset of classic TW_* values)                           */
/*                                                                           */
/* TW_INFO (1) .. TW_MAIL (5) remain valid and map to MTHROLE_* where        */
/* applicable. New roles use values >= 32 so they do not collide.            */
/*****************************************************************************/

#define MTHROLE_Info        1    /* same as TW_INFO                          */
#define MTHROLE_Browse      2    /* same as TW_BROWSE                        */
#define MTHROLE_Edit        3    /* same as TW_EDIT                          */
#define MTHROLE_Print       4    /* same as TW_PRINT                         */
#define MTHROLE_Mail        5    /* same as TW_MAIL                          */

#define MTHROLE_View        32   /* display / preview (may differ from Info) */
#define MTHROLE_Play        33   /* timeline playback                        */
#define MTHROLE_Convert     34   /* export / save-as / transcode             */
#define MTHROLE_Metadata    35   /* tag editor, sidecar writer               */
#define MTHROLE_Extract     36   /* unpack, demux, export embedded           */
#define MTHROLE_OpenWith    37   /* generic "Open With..." candidate         */
#define MTHROLE_Default     38   /* explicit default handler for a match     */
#define MTHROLE_Thumbnail   39   /* generate icon/thumbnail                  */
#define MTHROLE_Any         0    /* wildcard when searching                  */

/*****************************************************************************/
/* Launch mode (compatible with classic TF_* in low nibble)                  */
/*****************************************************************************/

#define MTHF_LAUNCH_MASK    0x000F
#define MTHF_SHELL          0x0001
#define MTHF_WORKBENCH      0x0002
#define MTHF_RX             0x0003

#define MTHF_SYSTEM         (1L<<4)   /* OS-installed, do not offer delete   */
#define MTHF_USER           (1L<<5)   /* came from user preference store    */
#define MTHF_DESCRIPTOR     (1L<<6)   /* came from DTTL/MTHD in descriptor  */
#define MTHF_DYNAMIC        (1L<<7)   /* runtime RegisterMTHandlerA()       */
#define MTHF_HIDDEN         (1L<<8)   /* match but hide from Open With UI   */
#define MTHF_PREFERRED      (1L<<9)   /* user default for this match key    */
#define MTHF_REQUIRES_NET   (1L<<10)  /* handler needs network stack        */

/*****************************************************************************/
/* Handler record                                                            */
/*****************************************************************************/

struct MTHandler
{
    UWORD           mth_Role;          /* MTHROLE_*                          */
    UWORD           mth_Flags;         /* MTHF_*                             */
    STRPTR          mth_Program;       /* executable or NULL for WB drag     */
    STRPTR          mth_ArgTemplate;     /* optional "%f" "%u" style template  */
    STRPTR          mth_Name;            /* human label for Open With UI       */
    STRPTR          mth_MIME;            /* optional explicit MIME match       */
    STRPTR          mth_Pattern;         /* optional filename pattern          */
    ULONG           mth_GroupID;         /* optional GID_* filter, 0 = any   */
    STRPTR          mth_BaseName;        /* optional mediatype basename        */
    ULONG           mth_Priority;        /* higher wins when ranking list    */
    ULONG           mth_RequiredCaps;    /* MTI_* bitmask handler needs        */
};

struct MTHandlerNode
{
    struct MinNode    mhn_Node;
    struct MTHandler  mhn_Handler;
    ULONG             mhn_Source;      /* MTHF_* origin bits                 */
    STRPTR            mhn_PreferenceKey; /* MIME/pattern key for user default  */
};

/*****************************************************************************/
/* Search / enumeration tags (MTHA_*)                                        */
/*****************************************************************************/

#define MTHA_Dummy           (TAG_USER + 0x8000)

#define MTHA_Role            (MTHA_Dummy+1)   /* MTHROLE_* or MTHROLE_Any      */
#define MTHA_MIME            (MTHA_Dummy+2)   /* STRPTR                        */
#define MTHA_Pattern         (MTHA_Dummy+3)   /* STRPTR filename or pattern    */
#define MTHA_GroupID         (MTHA_Dummy+4)   /* ULONG GID_*                   */
#define MTHA_BaseName        (MTHA_Dummy+5)   /* STRPTR mediatype basename     */
#define MTHA_Object          (MTHA_Dummy+6)   /* Object * - infer from object  */
#define MTHA_MediaType       (MTHA_Dummy+7)   /* struct MediaType *            */
#define MTHA_RequiredCaps    (MTHA_Dummy+8)   /* MTI_* handler must support    */
#define MTHA_IncludeHidden   (MTHA_Dummy+9)   /* BOOL                          */
#define MTHA_IncludeLegacy   (MTHA_Dummy+10)  /* BOOL include DTTL tools       */
#define MTHA_SortByPriority  (MTHA_Dummy+11)  /* BOOL default TRUE           */

/*****************************************************************************/
/* Registration tags (MTHR_*)                                                */
/*****************************************************************************/

#define MTHR_Dummy           (MTHA_Dummy+32)

#define MTHR_Role            (MTHR_Dummy+1)
#define MTHR_Flags           (MTHR_Dummy+2)
#define MTHR_Program         (MTHR_Dummy+3)
#define MTHR_ArgTemplate     (MTHR_Dummy+4)
#define MTHR_Name            (MTHR_Dummy+5)
#define MTHR_MIME            (MTHR_Dummy+6)
#define MTHR_Pattern         (MTHR_Dummy+7)
#define MTHR_GroupID         (MTHR_Dummy+8)
#define MTHR_BaseName        (MTHR_Dummy+9)
#define MTHR_Priority        (MTHR_Dummy+10)
#define MTHR_RequiredCaps    (MTHR_Dummy+11)
#define MTHR_PreferenceKey   (MTHR_Dummy+12)

/*****************************************************************************/
/* Launch tags (MTHL_*) - passed to LaunchMTHandlerA()                       */
/*****************************************************************************/

#define MTHL_Dummy           (MTHA_Dummy+64)

#define MTHL_Project         (MTHL_Dummy+1)   /* STRPTR file/project path      */
#define MTHL_Object          (MTHL_Dummy+2)   /* Object * being handed off     */
#define MTHL_WorkDir         (MTHL_Dummy+3)   /* STRPTR                      */
#define MTHL_Argv            (MTHL_Dummy+4)   /* STRPTR * NULL-terminated argv */
#define MTHL_Synchronous     (MTHL_Dummy+5)   /* BOOL wait for child           */
#define MTHL_Priority        (MTHL_Dummy+6)   /* BYTE child priority           */

/*****************************************************************************/
/* Planned library LVOs (V50+)                                               */
/*                                                                           */
/* struct List *EnumerateMTHandlersA(struct TagItem *attrs);                   */
/* struct MTHandlerNode *FindMTHandlerA(struct TagItem *attrs);                */
/* ULONG LaunchMTHandlerA(struct MTHandlerNode *, struct TagItem *attrs);      */
/* LONG RegisterMTHandlerA(struct TagItem *attrs);                             */
/* LONG UnregisterMTHandlerA(struct TagItem *attrs);                           */
/* LONG SetMTDefaultHandlerA(struct TagItem *attrs);                           */
/* struct MTHandlerNode *GetMTDefaultHandlerA(struct TagItem *attrs);          */
/* LONG LoadMTHandlerFile(STRPTR path);        install .handler IFF           */
/* LONG SaveMTHandlerPrefsA(struct TagItem *attrs);                            */
/*                                                                           */
/* FindMTToolNodeA() / LaunchMTToolA() remain for DT-compatible tool lists;     */
/* they delegate into the handler registry when MTHA_IncludeLegacy is set.   */
/*****************************************************************************/

#endif /* LIBRARIES_HANDLERCLASS_H */
