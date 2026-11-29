/*
 * mediatypesclass.h - BOOPSI mediatypesclass attributes and methods.
 *
 * MTA_* tag numbers match DTA_* where semantics are identical so the
 * legacy datatypes shim can forward tags without translation.
 */

#ifndef LIBRARIES_MEDIATYPESCLASS_H
#define LIBRARIES_MEDIATYPESCLASS_H

#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif
#ifndef LIBRARIES_MEDIATYPES_H
#include <libraries/mediatypes.h>
#endif
#ifndef INTUITION_INTUITION_H
#include <intuition/intuition.h>
#endif
#ifndef DEVICES_PRINTER_H
#include <devices/printer.h>
#endif
#ifndef DEVICES_PRTBASE_H
#include <devices/prtbase.h>
#endif

#define MEDIATYPESCLASS   "mediatypesclass"

#define MTA_Dummy         (TAG_USER+0x1000)

#define MTA_TextAttr      (MTA_Dummy+10)
#define MTA_TopVert       (MTA_Dummy+11)
#define MTA_VisibleVert   (MTA_Dummy+12)
#define MTA_TotalVert     (MTA_Dummy+13)
#define MTA_VertUnit      (MTA_Dummy+14)
#define MTA_TopHoriz      (MTA_Dummy+15)
#define MTA_VisibleHoriz  (MTA_Dummy+16)
#define MTA_TotalHoriz    (MTA_Dummy+17)
#define MTA_HorizUnit     (MTA_Dummy+18)
#define MTA_NodeName      (MTA_Dummy+19)
#define MTA_Title         (MTA_Dummy+20)
#define MTA_TriggerMethods (MTA_Dummy+21)
#define MTA_Data          (MTA_Dummy+22)
#define MTA_TextFont      (MTA_Dummy+23)
#define MTA_Methods       (MTA_Dummy+24)
#define MTA_PrinterStatus (MTA_Dummy+25)
#define MTA_PrinterProc   (MTA_Dummy+26)
#define MTA_LayoutProc    (MTA_Dummy+27)
#define MTA_Busy          (MTA_Dummy+28)
#define MTA_Sync          (MTA_Dummy+29)
#define MTA_BaseName      (MTA_Dummy+30)
#define MTA_GroupID       (MTA_Dummy+31)
#define MTA_ErrorLevel    (MTA_Dummy+32)
#define MTA_ErrorNumber   (MTA_Dummy+33)
#define MTA_ErrorString   (MTA_Dummy+34)
#define MTA_Conductor     (MTA_Dummy+35)
#define MTA_ControlPanel  (MTA_Dummy+36)
#define MTA_Immediate     (MTA_Dummy+37)
#define MTA_Repeat        (MTA_Dummy+38)
#define MTA_SourceAddress (MTA_Dummy+39)
#define MTA_SourceSize    (MTA_Dummy+40)
#define MTA_Class         (MTA_Dummy+62)

#define MTA_Name          (MTA_Dummy+100)
#define MTA_SourceType    (MTA_Dummy+101)
#define MTA_Handle        (MTA_Dummy+102)
#define MTA_MediaType     (MTA_Dummy+103)
#define MTA_Domain        (MTA_Dummy+104)
#define MTA_ObjName       (MTA_Dummy+109)
#define MTA_ObjAuthor     (MTA_Dummy+110)
#define MTA_ObjAnnotation (MTA_Dummy+111)
#define MTA_ObjCopyright  (MTA_Dummy+112)
#define MTA_ObjVersion    (MTA_Dummy+113)
#define MTA_ObjectID      (MTA_Dummy+114)
#define MTA_UserData      (MTA_Dummy+115)
#define MTA_FrameInfo     (MTA_Dummy+116)
#define MTA_SelectDomain  (MTA_Dummy+121)

/* mediatypes v50 extensions */
#define MTA_MIMEType            (MTA_Dummy+200)
#define MTA_Progressive         (MTA_Dummy+201)
#define MTA_CurrentLevel        (MTA_Dummy+202)
#define MTA_Eof                 (MTA_Dummy+203)
#define MTA_TotalSize           (MTA_Dummy+204)
#define MTA_Progress            (MTA_Dummy+205)
#define MTA_PartialReady        (MTA_Dummy+206)
#define MTA_StreamReadHook      (MTA_Dummy+207)
#define MTA_BasePath            (MTA_Dummy+208)
#define MTA_BaseURL             (MTA_Dummy+209)
#define MTA_ResourceResolverHook (MTA_Dummy+210)
#define MTA_ContainerHandle     (MTA_Dummy+211)
/* GET: derived residency for this object (not caller-encoded bytes). */
#define MTA_Memory              (MTA_Dummy+212)
#define MTA_Pinned              (MTA_Dummy+213)
#define MTA_Volatile            (MTA_Dummy+214)
#define MTA_Displayed           (MTA_Dummy+215)
#define MTA_LegacyBaseName      (MTA_Dummy+216)
#define MTA_LegacyDTObject      (MTA_Dummy+217)
#define MTA_SniffBuffer         (MTA_Dummy+218)
#define MTA_SniffLength         (MTA_Dummy+219)
/* GET: ULONG substream/track count for container.mediatype subclasses. */
#define MTA_ContainerCount      (MTA_Dummy+220)

/* ULONG MTI_* (capabilityclass.h); answered by mediatypesclass for all objects */
#define MTA_SupportedInterfaces (MTA_Dummy+254)
#define MTA_Capabilities        (MTA_Dummy+255)
/* BOOL: MediaType has MTNF_SCALABLE (vector / resolution-independent). */
#define MTA_Scalable            (MTA_Dummy+256)
/* GET: Chip/unified vs Fast/normal split of MTA_Memory. */
#define MTA_MemoryChip          (MTA_Dummy+257)
#define MTA_MemoryFast          (MTA_Dummy+258)

/*****************************************************************************/

/* Match DTST_* values 1-5 for shim compatibility */
#define MTST_RAM        1
#define MTST_FILE       2
#define MTST_CLIPBOARD  3
#define MTST_HOTLINK    4
#define MTST_MEMORY     5
#define MTST_STREAM     6
#define MTST_SUBSTREAM  7
#define MTST_HOOK       8
#define MTST_SNIFF      9
#define MTST_MTBUFFER   10

#define MTPDF_EOF       (1L<<0)

/* Image / residency attrs (architecture MTA_Dummy+400 range) */
#define MTA_MTSource            (MTA_Dummy+400)
#define MTA_MTImage             (MTA_Dummy+401)
#define MTA_EncodedOwnership    (MTA_Dummy+402)
#define MTA_MetadataOnly        (MTA_Dummy+403)
#define MTA_ReadyRows           (MTA_Dummy+411)
/* MTPLAY_OFF / ONCE / LOOP — host sets once; PulseMTAnimations advances. */
#define MTA_PlayMode            (MTA_Dummy+412)

/*****************************************************************************/

struct MTSpecialInfo
{
    struct SignalSemaphore si_Lock;
    ULONG                si_Flags;
    LONG                 si_TopVert;
    LONG                 si_VisVert;
    LONG                 si_TotVert;
    LONG                 si_OTopVert;
    LONG                 si_VertUnit;
    LONG                 si_TopHoriz;
    LONG                 si_VisHoriz;
    LONG                 si_TotHoriz;
    LONG                 si_OTopHoriz;
    LONG                 si_HorizUnit;
};

#define MTSIF_LAYOUT       (1L<<0)
#define MTSIF_NEWSIZE      (1L<<1)
#define MTSIF_DRAGGING     (1L<<2)
#define MTSIF_DRAGSELECT   (1L<<3)
#define MTSIF_HIGHLIGHT    (1L<<4)
#define MTSIF_PRINTING     (1L<<5)
#define MTSIF_LAYOUTPROC   (1L<<6)

/*****************************************************************************/

struct MTMethod
{
    STRPTR  mtm_Label;
    STRPTR  mtm_Command;
    ULONG   mtm_Method;
};

/*****************************************************************************/

#define MTM_Dummy              (0x600)

#define MTM_FRAMEBOX           (0x601)
#define MTM_PROCLAYOUT         (0x602)
#define MTM_ASYNCLAYOUT        (0x603)
#define MTM_REMOVEDTOBJECT     (0x604)
#define MTM_SELECT             (0x605)
#define MTM_CLEARSELECTED      (0x606)
#define MTM_COPY               (0x607)
#define MTM_PRINT              (0x608)
#define MTM_ABORTPRINT         (0x609)
#define MTM_NEWMEMBER          (0x610)
#define MTM_DISPOSEMEMBER      (0x611)
#define MTM_GOTO               (0x630)
#define MTM_TRIGGER            (0x631)
#define MTM_OBTAINDRAWINFO     (0x640)
#define MTM_DRAW               (0x641)
#define MTM_RELEASEDRAWINFO    (0x642)
#define MTM_WRITE              (0x650)

/*
 * Extension methods MUST start at 0x800 — DTM_Dummy+0x40 collides with
 * MTM_OBTAINDRAWINFO / DRAW / WRITE (V50 defect).
 */
#define MTM_ExtDummy           (0x800)

#define MTM_PUSHDATA           (MTM_ExtDummy+0x00)
#define MTM_FLUSHDATA          (MTM_ExtDummy+0x01)
#define MTM_ABORTLOAD          (MTM_ExtDummy+0x02)
#define MTM_GETCONTAINERINFO   (MTM_ExtDummy+0x10)
#define MTM_FILTERPUSH         (MTM_ExtDummy+0x11)
#define MTM_FILTERWRITE        (MTM_ExtDummy+0x12)
#define MTM_FILTERTYPE         (MTM_ExtDummy+0x13)
#define MTM_OBTAINDECODER      (MTM_ExtDummy+0x20)
#define MTM_RELEASEDECODER     (MTM_ExtDummy+0x21)
#define MTM_COMMAND            (MTM_ExtDummy+0x30)
/* struct mtGetInterface in <libraries/mtinterface.h> */
#define MTM_GETINTERFACE       (MTM_ExtDummy+0x40)
/* Materialise picture frame N into MTImage master (GIF/MNG/PDF-as-image). */
#define MTM_GOTO_FRAME         (MTM_ExtDummy+0x50)

/*****************************************************************************/

#ifndef DATATYPES_DATATYPESCLASS_H
struct FrameInfo;
#endif
struct mtGeneral;
struct mtSelect;
struct mtFrameBox;
struct mtGoto;
struct mtTrigger;
struct mtPrint;
struct mtDraw;
struct mtWrite;
struct mtDomain;
struct mtPushData;
struct mtGetContainerInfo;

struct mtGeneral
{
    ULONG            MethodID;
    struct GadgetInfo *mtg_GInfo;
};

struct mtSelect
{
    ULONG            MethodID;
    struct GadgetInfo *mts_GInfo;
    struct Rectangle  mts_Select;
};

struct mtFrameBox
{
    ULONG            MethodID;
    struct GadgetInfo *mtf_GInfo;
    struct FrameInfo *mtf_ContentsInfo;
    struct FrameInfo *mtf_FrameInfo;
    ULONG            mtf_SizeFrameInfo;
    ULONG            mtf_FrameFlags;
};

struct mtGoto
{
    ULONG            MethodID;
    struct GadgetInfo *mtg_GInfo;
    STRPTR           mtg_NodeName;
    struct TagItem  *mtg_AttrList;
};

/* MTM_GOTO_FRAME — picture multi-frame / PDF-as-image pages */
struct mtGotoFrame
{
    ULONG            MethodID;
    ULONG            mtgf_Frame;     /* 0 .. FrameCount-1 */
};

struct mtTrigger
{
    ULONG            MethodID;
    struct GadgetInfo *mtt_GInfo;
    ULONG            mtt_Function;
    APTR             mtt_Data;
};

#ifndef DATATYPES_DATATYPESCLASS_H
union printerIO;
#endif

struct mtPrint
{
    ULONG            MethodID;
    struct GadgetInfo *mtp_GInfo;
    union printerIO *mtp_PIO;
    struct TagItem  *mtp_AttrList;
};

struct mtDraw
{
    ULONG            MethodID;
    struct RastPort *mtd_RPort;
    LONG             mtd_Left;
    LONG             mtd_Top;
    LONG             mtd_Width;
    LONG             mtd_Height;
    LONG             mtd_TopHoriz;
    LONG             mtd_TopVert;
    struct TagItem  *mtd_AttrList;
};

struct mtWrite
{
    ULONG            MethodID;
    struct GadgetInfo *mtw_GInfo;
    BPTR             mtw_FileHandle;
    ULONG            mtw_Mode;
    struct TagItem  *mtw_AttrList;
};

#define MTWM_IFF   0
#define MTWM_RAW   1

struct mtDomain
{
    ULONG            MethodID;
    struct GadgetInfo *mtd_GInfo;
    struct IBox     *mtd_Domain;
};

struct mtPushData
{
    ULONG   MethodID;
    APTR    mtpd_Data;
    ULONG   mtpd_Length;
    ULONG   mtpd_Flags;
};

struct mtGetContainerInfo
{
    ULONG            MethodID;
    struct TagItem  *mgci_Attrs;
    ULONG            mgci_Index;
};

#define STM_PAUSE          1
#define STM_PLAY           2
#define STM_STOP           14
#define STM_RESUME         15

#endif /* LIBRARIES_MEDIATYPESCLASS_H */
