/*
 * mt_internal.h - mediatypes.library private definitions (V51).
 */

#ifndef MEDIATYPES_MT_INTERNAL_H
#define MEDIATYPES_MT_INTERNAL_H

#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/lists.h>
#include <exec/semaphores.h>
#include <exec/ports.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <utility/tagitem.h>
#include <utility/hooks.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <intuition/gadgetclass.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/mtbuffer.h>
#include <libraries/mtsource.h>
#include <libraries/mtimage.h>
#include <libraries/conversionclass.h>
#include <mediatypes/compiler.h>

#define MT_MASTER_LOCK      0
#define MT_MEDIATYPE_LIST   1
#define MT_OBJECT_LIST      2
#define MT_MIME_LIST        3
#define MT_WINDOW_LIST      4
#define MT_BUFFER_LOCK      5
#define MT_SOURCE_LOCK      6
#define MT_JOB_LOCK         7
#define MT_IMAGE_LOCK       8
#define MT_MAX_LOCKS        10

#define MT_SNIFF_DEFAULT    8192
#define MT_POOL_PUDDLE      65536UL
#define MT_POOL_THRESH      65536UL

#define DTSF_MATCHALL       (1L<<0)
#define DTSF_ISWILD         (1L<<1)

struct MimeAlias
{
    struct MinNode      ma_Node;
    STRPTR              ma_Mime;
    struct MediaType   *ma_MediaType;
};

struct Token
{
    struct SignalSemaphore t_Lock;
    struct List          t_IFFList;
    struct List          t_ASCIIList;
    struct List          t_BinaryList;
    struct List          t_AuxList;
    struct List          t_MimeList;
    WORD                 t_MaxLen;
};

/* Opaque source implementation */
struct MTSource
{
    struct SignalSemaphore mts_Lock;
    ULONG                  mts_Flags;
    ULONG                  mts_TotalSize;
    ULONG                  mts_Consumed;
    ULONG                  mts_Avail;       /* bytes queued / readable */
    struct MinList         mts_Buffers;     /* MTBuffer nodes */
    struct MTBuffer       *mts_CurBuf;
    ULONG                  mts_CurOff;
    APTR                   mts_MemBase;     /* MTSA_Memory view */
    ULONG                  mts_MemLen;
    ULONG                  mts_MemPos;
    BPTR                   mts_File;
    LONG                   mts_OwnFile;     /* TRUE if we must Close */
    struct Hook           *mts_Hook;
    struct MTSource       *mts_Parent;
    ULONG                  mts_SubOff;
    ULONG                  mts_SubLen;
    struct Task           *mts_SignalTask;
    ULONG                  mts_SignalMask;
    APTR                   mts_Coalesce;    /* temp contiguous window */
    ULONG                  mts_CoalesceSize;
    LONG                   mts_Error;
};

/* MTImage / MTJob / MTIF_* / MTJF_* live in <libraries/mtimage.h> */

struct MediaTypesLib
{
    struct Library            lib;
    UWORD                     mtl_UsageCnt;
    BPTR                      mtl_SegList;
    struct SignalSemaphore    mtl_Lock[MT_MAX_LOCKS];
    struct Token             *mtl_Token;
    Class                    *mtl_MTClass;
    Class                    *mtl_PictureClass;
    Class                    *mtl_LegacyWrapClass;
    Class                    *mtl_DocumentClass;
    Class                    *mtl_MusicClass;
    Class                    *mtl_SoundtrackClass;
    Class                    *mtl_ContainerClass;
    Class                    *mtl_FilterClass;
    struct Library           *mtl_DataTypesBase;
    struct Library           *mtl_FastForwardBase;
    ULONG                     mtl_FFRefCount;
    struct MTErrorInfo        mtl_LastError;
    STRPTR                    mtl_DescDir;
    STRPTR                    mtl_MTDescDir;
    APTR                      mtl_Pool;
    struct MinList            mtl_Jobs;
    struct MinList            mtl_Pending;      /* jobs waiting for a worker slot */
    ULONG                     mtl_WorkersActive; /* running MTDecode procs */
    ULONG                     mtl_MemBudget;
    ULONG                     mtl_MemUsed;
    struct MTLibraryInfo      mtl_LibInfo;
    /*
     * RGB555 → pen cache shared by every DrawMTImageA on the same palette
     * (guarded by mtl_Lock[MT_IMAGE_LOCK]). 0xFF in mtl_PenSeen marks a
     * valid entry; the cache is flushed when ColorMap or its RGB changes.
     */
    UBYTE                    *mtl_PenLUT;
    UBYTE                    *mtl_PenSeen;
    struct ColorMap          *mtl_PenCM;
    ULONG                     mtl_PenCount;
    ULONG                     mtl_PenSig;
    UBYTE                     mtl_PenR[256];
    UBYTE                     mtl_PenG[256];
    UBYTE                     mtl_PenB[256];
};

#define MT_PENLUT_SIZE      32768UL

VOID  MTImageFreePenCache(struct MediaTypesLib *mtl);

struct MyDataInit
{
    UWORD type;
    UWORD offset;
    ULONG value;
};

struct InitTable
{
    ULONG   it_Size;
    APTR   *it_FunctionTable;
    APTR    it_DataTable;
    APTR    it_InitRoutine;
};

struct MTSniffer
{
    STRPTR  snf_Buffer;
    ULONG   snf_Length;
    ULONG   snf_Capacity;
    BPTR    snf_Handle;
    ULONG   snf_OrigPos;
};

struct LegacyWrapData
{
    Object *lwd_DTObject;
    STRPTR  lwd_BaseName;
    ULONG   lwd_Flags;
};

struct MTObjectData
{
    struct Node              mto_Node;
    struct MediaType        *mto_MediaType;
    APTR                     mto_Handle;
    ULONG                    mto_SourceType;
    STRPTR                   mto_Name;
    struct MTSource         *mto_Source;
    struct MTImage          *mto_Image;
    struct MTSniffer        *mto_Sniffer;
    struct LegacyWrapData   *mto_Legacy;
    ULONG                    mto_Flags;
    APTR                     mto_Metadata;
    ULONG                    mto_MetadataFlags;
    ULONG                    mto_MetadataCount;
    struct Library          *mto_ClassLib;  /* .mediatype OpenLibrary hold */
};

#define MMOF_READY          (1L<<0)
#define MMOF_DIRTY          (1L<<1)
#define MMOF_EXTRACTING     (1L<<2)
#define MMOF_HAS_COVER      (1L<<3)
#define MMOF_METADATA_ONLY  (1L<<4)
#define MMOF_HAS_SPECIALINFO (1L<<5) /* Gadget->SpecialInfo is MTSpecialInfo */

/* Pool / buffer */
LONG  MTPoolInit(struct MediaTypesLib *mtl);
void  MTPoolFree(struct MediaTypesLib *mtl);
APTR  MTPoolAlloc(struct MediaTypesLib *mtl, ULONG size, ULONG flags);
void  MTPoolFreeVec(struct MediaTypesLib *mtl, APTR mem);

struct MTBuffer *MTCreateBufferA(struct MediaTypesLib *mtl, struct TagItem *attrs);
VOID  MTRetainBuffer(struct MediaTypesLib *mtl, struct MTBuffer *buf);
VOID  MTReleaseBuffer(struct MediaTypesLib *mtl, struct MTBuffer *buf);
LONG  MTGrantBuffer(struct MediaTypesLib *mtl, struct MTBuffer *buf, struct Task *dest);

/* Source */
struct MTSource *MTCreateSourceA(struct MediaTypesLib *mtl, struct TagItem *attrs);
VOID  MTDisposeSource(struct MediaTypesLib *mtl, struct MTSource *src);
LONG  MTPushBuffer(struct MediaTypesLib *mtl, struct MTSource *src,
    struct MTBuffer *buf, ULONG flags);
APTR  MTPeekSource(struct MediaTypesLib *mtl, struct MTSource *src, ULONG *avail);
VOID  MTConsumeSource(struct MediaTypesLib *mtl, struct MTSource *src, ULONG n);
LONG  MTWaitSource(struct MediaTypesLib *mtl, struct MTSource *src, ULONG need, ULONG flags);

/* Image / jobs */
struct MTLibraryInfo *MTObtainLibraryInfo(struct MediaTypesLib *mtl);
struct MTImage *MTObtainImageA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs);
VOID  MTReleaseImage(struct MediaTypesLib *mtl, struct MTImage *img);
struct MTImage *MTObtainThumbnailA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs);
LONG  MTDrawImageA(struct MediaTypesLib *mtl, struct RastPort *rp, struct MTImage *img,
    struct Rectangle *srcRect, struct Rectangle *dstRect, struct TagItem *attrs);
ULONG MTPurgeMemoryA(struct MediaTypesLib *mtl, struct TagItem *attrs);
VOID  MTSetMemoryBudgetA(struct MediaTypesLib *mtl, struct TagItem *attrs);
struct MTJob *MTSubmitJobA(struct MediaTypesLib *mtl, struct TagItem *attrs);
VOID  MTAbortJob(struct MediaTypesLib *mtl, struct MTJob *job);
struct MTEvent *MTGetEvent(struct MediaTypesLib *mtl, struct MsgPort *port);
VOID  MTReplyEvent(struct MediaTypesLib *mtl, struct MTEvent *ev);
struct MTImage *MTImageCreate(struct MediaTypesLib *mtl, ULONG w, ULONG h, ULONG fmt);
LONG  MTImageEnsureMaster(struct MediaTypesLib *mtl, struct MTImage *img);
LONG  MTImageSetGeometry(struct MediaTypesLib *mtl, struct MTImage *img,
    ULONG w, ULONG h, ULONG fmt);
LONG  MTImageWriteRows(struct MediaTypesLib *mtl, struct MTImage *img,
    ULONG y0, ULONG y1, APTR rows, ULONG bytesPerRow);
VOID  MTPostEvent(struct MediaTypesLib *mtl, struct MTJob *job, ULONG type,
    ULONG y0, ULONG y1, LONG error);
VOID  MTFreeJob(struct MediaTypesLib *mtl, struct MTJob *job);

/* Private mtj_Flags bits (library only). */
#define MTJF_IMAGEREF       (1L<<16)  /* job holds its own MTImage ref */
#define MTJF_QUEUED         (1L<<17)  /* on mtl_Pending */
#define MTJF_RUNNING        (1L<<18)  /* worker launched */

/* Coalesce progressive MTEV_ROWS (rows since last event). */
#define MT_ROWS_COALESCE    16UL

/* Runtime interfaces (mt_interface.c) */
struct MTInterface;
struct MTInterface *MTGetInterfaceA(struct MediaTypesLib *mtl, Object *o,
    ULONG iid, struct TagItem *attrs);
struct MTInterface *MTDefaultInterface(struct MediaTypesLib *mtl, Object *o,
    ULONG iid, ULONG version);
ULONG MTObjectInterfaces(struct MediaTypesLib *mtl, Object *o);
struct List *MTListMediaTypesA(struct MediaTypesLib *mtl, struct TagItem *attrs);
VOID  MTFreeMediaTypeList(struct MediaTypesLib *mtl, struct List *list);
ULONG MTMediaTypeHasInterface(struct MediaTypesLib *mtl, struct MediaType *mt,
    ULONG iid);
VOID  MTRetainMediaType(struct MediaTypesLib *mtl, struct MediaType *mt);

/* Registry / descriptors */
void MTRegisterBuiltins(struct MediaTypesLib *mtl);
void MTRegistryInit(struct MediaTypesLib *mtl);
void MTRegistryFree(struct MediaTypesLib *mtl);
LONG MTDescriptorLoadAll(struct MediaTypesLib *mtl);
void MTDescriptorFreeAll(struct MediaTypesLib *mtl);
struct MediaType *MTDescriptorSniff(struct MediaTypesLib *mtl,
    struct MTHookContext *ctx, STRPTR buffer, LONG len, LONG size, STRPTR filename);
struct MediaType *MTMimeFind(struct MediaTypesLib *mtl, STRPTR mime);
LONG MTMimeAddAlias(struct MediaTypesLib *mtl, struct MediaType *mt, STRPTR mime);
void MTCapabilityFreeMediaType(struct MediaType *mt);
LONG MTParseMtcaChunk(struct MediaType *mt, APTR data, LONG len);
LONG MTParseMtifChunk(struct MediaType *mt, APTR data, LONG len);
void MTIfaceFreeMediaType(struct MediaType *mt);
BOOL MediaTypeSupportsFormat(struct MediaType *mt, ULONG method, STRPTR mime);

/* Conversion catalogue (mt_conversion.c) — mtl-taking internals */
struct List *MTEnumerateFormatsA(struct MediaTypesLib *mtl, struct TagItem *attrs);
void MTFreeFormatList(struct List *list);
struct List *MTEnumerateConversionsA(struct MediaTypesLib *mtl, struct TagItem *attrs);
void MTFreeConversionList(struct List *list);
struct MTConversionPath *MTFindConversionPathA(struct MediaTypesLib *mtl,
    struct TagItem *attrs);
void MTFreeConversionPath(struct MTConversionPath *path);
BOOL MTQueryCanConvertA(struct MediaTypesLib *mtl, STRPTR srcMime, STRPTR destMime,
    ULONG groupID, struct TagItem *attrs);
Object *MTConvertPictureA(struct MediaTypesLib *mtl, Object *src, STRPTR destMime,
    struct TagItem *attrs);

/* Multi-frame picture autoplay (mt_anim.c) */
VOID MTRegisterAnimation(struct MediaTypesLib *mtl, Object *o);
VOID MTUnregisterAnimation(struct MediaTypesLib *mtl, Object *o);
ULONG MTPulseAnimations(struct MediaTypesLib *mtl, ULONG nowMs);
LONG MTGotoFrame(struct MediaTypesLib *mtl, Object *o, ULONG frame);

struct MTSniffer *MTSnifferCreate(struct MediaTypesLib *mtl, BPTR fh, ULONG cap);
void MTSnifferDestroy(struct MTSniffer *snf);
struct MediaType *MTSniffFromBuffer(struct MediaTypesLib *mtl, APTR buf, ULONG len,
    struct TagItem *tags);

void MTClassInit(struct MediaTypesLib *mtl);
BOOL MTClassExpunge(struct MediaTypesLib *mtl);
void MTPictureClassInit(struct MediaTypesLib *mtl);
Class *MTObtainEngine(struct MediaTypesLib *mtl);

struct MediaType *MTObtainMediaTypeA(struct MediaTypesLib *mtl, ULONG type, APTR handle,
    struct TagItem *attrs);
void MTReleaseMediaType(struct MediaTypesLib *mtl, struct MediaType *mtn);
struct MediaType *MTExamineMT(struct MediaTypesLib *mtl, BPTR lock, struct FileInfoBlock *fib);
Object *MTNewObjectA(struct MediaTypesLib *mtl, APTR name, struct TagItem *attrs);
void MTDisposeObject(struct MediaTypesLib *mtl, Object *o);
LONG MTAddObject(struct MediaTypesLib *mtl, struct Window *w, struct Requester *r, Object *o, LONG pos);
LONG MTRemoveObject(struct MediaTypesLib *mtl, struct Window *w, Object *o);
ULONG MTSetAttrsA(struct MediaTypesLib *mtl, Object *o, struct Window *w, struct Requester *r, struct TagItem *tags);
ULONG MTGetAttrsA(struct MediaTypesLib *mtl, Object *o, struct TagItem *tags);
ULONG MTDoMethodA(struct MediaTypesLib *mtl, Object *o, struct Window *w, struct Requester *r, Msg msg);
void MTRefreshObjectA(struct MediaTypesLib *mtl, Object *o, struct Window *w, struct Requester *r, struct TagItem *tags);
ULONG *MTGetMethods(Object *o);
struct MTMethods *MTGetTriggerMethods(Object *o);
ULONG MTPrintObjectA(struct MediaTypesLib *mtl, Object *o, struct Window *w, struct Requester *r, struct mtPrint *msg);
ULONG MTDrawObjectA(struct MediaTypesLib *mtl, struct RastPort *rp, Object *o,
    LONG x, LONG y, LONG w, LONG h, LONG th, LONG tv, struct TagItem *attrs);
APTR MTObtainDrawInfoA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs);
void MTReleaseDrawInfo(struct MediaTypesLib *mtl, Object *o, APTR handle);
struct MediaType *MTLockMediaType(struct MediaTypesLib *mtl, STRPTR basename);
void MTUnlockMediaType(struct MediaTypesLib *mtl, struct MediaType *mt);
ULONG *MTCopyMethods(ULONG *methods, ULONG *inc, ULONG *exc);
struct MTMethod *MTCopyTriggerMethods(struct MTMethod *m, struct MTMethod *inc, struct MTMethod *exc);
struct ToolNode *MTFindToolNodeA(struct MediaTypesLib *mtl, struct List *toollist, struct TagItem *attrs);
ULONG MTLaunchToolA(struct MediaTypesLib *mtl, struct Tool *tool, STRPTR project, struct TagItem *attrs);
ULONG *MTFindMethod(ULONG *m, ULONG id);
struct MTMethod *MTFindTriggerMethod(struct MTMethod *m, STRPTR command, ULONG id);
ULONG MTGetTriggerMethodDataFlags(struct MTMethod *m);
ULONG MTSaveObjectA(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, STRPTR file, ULONG mode, BOOL saveicon, struct TagItem *attrs);
void MTFreeMethods(APTR m);
ULONG MTDoDomainA(struct MediaTypesLib *mtl, Object *o, struct Window *w, struct Requester *r,
    struct RastPort *rp, ULONG which, struct IBox *domain, struct TagItem *attrs);
LONG MTStartDragSelect(struct MediaTypesLib *mtl, Object *o, struct Window *w, struct gpInput *gpi);
ULONG MTDoAsyncLayout(struct MediaTypesLib *mtl, Object *o, struct gpLayout *gpl);
LONG MTGetLastErrorInfo(struct MediaTypesLib *mtl, struct MTErrorInfo *info);
void MTSetLastError(struct MediaTypesLib *mtl, LONG code, LONG sub, STRPTR str);
STRPTR MTGetString(struct MediaTypesLib *mtl, ULONG id);

struct Library *MTOpenDataTypes(struct MediaTypesLib *mtl);
void MTCloseDataTypes(struct MediaTypesLib *mtl);
struct Library *MTOpenFastForward(struct MediaTypesLib *mtl);
void MTCloseFastForward(struct MediaTypesLib *mtl);

Object *MTLegacyWrapCreate(struct MediaTypesLib *mtl, struct MediaType *mtn,
    APTR name, struct TagItem *attrs, APTR handle, ULONG stype);
void MTLegacyWrapClassInit(struct MediaTypesLib *mtl);
void MTLegacyWrapClassClear(void);
void MTDocumentClassInit(struct MediaTypesLib *mtl);
void MTMusicClassInit(struct MediaTypesLib *mtl);
void MTSoundtrackClassInit(struct MediaTypesLib *mtl);
void MTContainerClassInit(struct MediaTypesLib *mtl);
void MTFilterClassInit(struct MediaTypesLib *mtl);

LONG MTGetContainerInfoA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs);
Object *MTNewSubstreamObjectA(struct MediaTypesLib *mtl, Object *container, ULONG index,
    struct TagItem *attrs);
Object *MTWrapDTObject(struct MediaTypesLib *mtl, Object *dtobj, struct TagItem *attrs);

LONG MTStreamPushData(struct MediaTypesLib *mtl, Object *o, APTR data, ULONG len, ULONG flags);
LONG MTStreamFlushData(struct MediaTypesLib *mtl, Object *o);
LONG MTStreamAbortLoad(struct MediaTypesLib *mtl, Object *o);

/* Metadata (salvaged) — types come from metadataclass.h via mediatypes.h */
struct MTMetadata *MTAllocMetadata(struct MediaTypesLib *mtl, struct TagItem *attrs);
void               MTDisposeMetadata(struct MediaTypesLib *mtl, struct MTMetadata *m);
struct MTMetadata *MTLVOGetMetadataA(struct MediaTypesLib *mtl, Object *o, ULONG id, struct TagItem *attrs);
LONG               MTLVOSetMetadataA(struct MediaTypesLib *mtl, Object *o, struct MTMetadata *entry, struct TagItem *attrs);
struct List       *MTLVOListMetadataA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs);
void               MTFreeMetadataList(struct MediaTypesLib *mtl, struct List *list);
struct MTMetadata *MTNextMetadata(struct MediaTypesLib *mtl, Object *o, struct MTMetadataIterator *iter);
void               MTEndMetadataIteration(struct MediaTypesLib *mtl, struct MTMetadataIterator *iter);
struct MTMetadata *MTLVOGetRawMetadataA(struct MediaTypesLib *mtl, Object *o, STRPTR key, struct TagItem *attrs);
LONG               MTLVOSetRawMetadataA(struct MediaTypesLib *mtl, Object *o, STRPTR key, struct MTMetadata *entry, struct TagItem *attrs);
LONG               MTLVOExtractMetadata(struct MediaTypesLib *mtl, Object *o, ULONG flags, APTR signalTask, ULONG signalBit);
LONG               MTLVOWriteMetadata(struct MediaTypesLib *mtl, Object *o, ULONG mode, STRPTR sidecar);
LONG               MTLVOReadMetadataSidecar(struct MediaTypesLib *mtl, Object *o, STRPTR path);
struct MTMetadata *MTLVOGetCoverArtA(struct MediaTypesLib *mtl, Object *o, ULONG index, struct TagItem *attrs);
void               MTMetadataDetach(struct MediaTypesLib *mtl, Object *o);
void               MTAttachedMetadataDispose(struct MediaTypesLib *mtl, APTR list);

/*
 * Library modules use the typed base. Public <proto/mediatypes.h> declares
 * struct Library *MediaTypesBase — do not include both from client code.
 */
extern struct MediaTypesLib *MediaTypesBase;
extern struct ExecBase *SysBase;
extern struct DosLibrary *DOSBase;
extern struct Library *UtilityBase;
#ifndef INTUITION_INTUITIONBASE_H
#include <intuition/intuitionbase.h>
#endif
#ifndef GRAPHICS_GFXBASE_H
#include <graphics/gfxbase.h>
#endif
extern struct IntuitionBase *IntuitionBase;
extern struct Library *IFFParseBase;
extern struct GfxBase *GfxBase;

#endif /* MEDIATYPES_MT_INTERNAL_H */
