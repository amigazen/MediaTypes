/*
 * mt_lib.c - mediatypes.library public LVO entry points (V51).
 */

#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/ports.h>
#include <graphics/gfx.h>
#include <proto/exec.h>

#include <libraries/mediatypes.h>
#include <libraries/metadataclass.h>
#include <libraries/conversionclass.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

LONG __ASM__ __SAVE_DS__
MTRLDispatch(__REG__(a0, APTR rmsg), __REG__(a1, STRPTR *result),
    __REG__(a6, struct MediaTypesLib *base))
{
    (void)rmsg;
    (void)result;
    (void)base;
    return 0;
}

ULONG __ASM__ __SAVE_DS__
MTReserved(__REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    return 0;
}

struct MTLibraryInfo * __ASM__ __SAVE_DS__
ObtainMTLibraryInfo(__REG__(a6, struct MediaTypesLib *base))
{
    return MTObtainLibraryInfo(base);
}

struct MTBuffer * __ASM__ __SAVE_DS__
CreateMTBufferA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTCreateBufferA(base, attrs);
}

VOID __ASM__ __SAVE_DS__
RetainMTBuffer(__REG__(a0, struct MTBuffer *buf),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTRetainBuffer(base, buf);
}

VOID __ASM__ __SAVE_DS__
ReleaseMTBuffer(__REG__(a0, struct MTBuffer *buf),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTReleaseBuffer(base, buf);
}

LONG __ASM__ __SAVE_DS__
GrantMTBuffer(__REG__(a0, struct MTBuffer *buf), __REG__(a1, struct Task *dest),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTGrantBuffer(base, buf, dest);
}

struct MTSource * __ASM__ __SAVE_DS__
CreateMTSourceA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTCreateSourceA(base, attrs);
}

VOID __ASM__ __SAVE_DS__
DisposeMTSource(__REG__(a0, struct MTSource *src),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTDisposeSource(base, src);
}

LONG __ASM__ __SAVE_DS__
PushMTBuffer(__REG__(a0, struct MTSource *src), __REG__(a1, struct MTBuffer *buf),
    __REG__(d0, ULONG flags), __REG__(a6, struct MediaTypesLib *base))
{
    return MTPushBuffer(base, src, buf, flags);
}

APTR __ASM__ __SAVE_DS__
PeekMTSource(__REG__(a0, struct MTSource *src), __REG__(a1, ULONG *avail),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTPeekSource(base, src, avail);
}

VOID __ASM__ __SAVE_DS__
ConsumeMTSource(__REG__(a0, struct MTSource *src), __REG__(d0, ULONG n),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTConsumeSource(base, src, n);
}

LONG __ASM__ __SAVE_DS__
WaitMTSource(__REG__(a0, struct MTSource *src), __REG__(d0, ULONG need),
    __REG__(d1, ULONG flags), __REG__(a6, struct MediaTypesLib *base))
{
    return MTWaitSource(base, src, need, flags);
}

struct MTJob * __ASM__ __SAVE_DS__
SubmitMTJobA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTSubmitJobA(base, attrs);
}

VOID __ASM__ __SAVE_DS__
AbortMTJob(__REG__(a0, struct MTJob *job),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTAbortJob(base, job);
}

struct MTEvent * __ASM__ __SAVE_DS__
GetMTEvent(__REG__(a0, struct MsgPort *port),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTGetEvent(base, port);
}

VOID __ASM__ __SAVE_DS__
ReplyMTEvent(__REG__(a0, struct MTEvent *ev),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTReplyEvent(base, ev);
}

LONG __ASM__ __SAVE_DS__
DrawMTImageA(__REG__(a0, struct RastPort *rp), __REG__(a1, struct MTImage *img),
    __REG__(a2, struct Rectangle *srcRect), __REG__(a3, struct Rectangle *dstRect),
    __REG__(a4, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTDrawImageA(base, rp, img, srcRect, dstRect, attrs);
}

struct MTImage * __ASM__ __SAVE_DS__
ObtainMTImageA(__REG__(a0, Object *o), __REG__(a1, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTObtainImageA(base, o, attrs);
}

VOID __ASM__ __SAVE_DS__
ReleaseMTImage(__REG__(a0, struct MTImage *img),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTReleaseImage(base, img);
}

struct MTImage * __ASM__ __SAVE_DS__
ObtainMTThumbnailA(__REG__(a0, Object *o), __REG__(a1, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTObtainThumbnailA(base, o, attrs);
}

ULONG __ASM__ __SAVE_DS__
PurgeMTMemoryA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTPurgeMemoryA(base, attrs);
}

VOID __ASM__ __SAVE_DS__
SetMTMemoryBudgetA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTSetMemoryBudgetA(base, attrs);
}

/* --- Datatypes-order block --- */

struct MediaType * __ASM__ __SAVE_DS__
ObtainMediaTypeA(__REG__(d0, ULONG type), __REG__(a0, APTR handle),
    __REG__(a1, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTObtainMediaTypeA(base, type, handle, attrs);
}

VOID __ASM__ __SAVE_DS__
ReleaseMediaType(__REG__(a0, struct MediaType *mt),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTReleaseMediaType(base, mt);
}

Object * __ASM__ __SAVE_DS__
NewMTObjectA(__REG__(d0, APTR name), __REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTNewObjectA(base, name, attrs);
}

VOID __ASM__ __SAVE_DS__
DisposeMTObject(__REG__(a0, Object *o),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTDisposeObject(base, o);
}

ULONG __ASM__ __SAVE_DS__
SetMTAttrsA(__REG__(a0, Object *o), __REG__(a1, struct Window *w),
    __REG__(a2, struct Requester *r), __REG__(a3, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTSetAttrsA(base, o, w, r, attrs);
}

ULONG __ASM__ __SAVE_DS__
GetMTAttrsA(__REG__(a0, Object *o), __REG__(a2, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTGetAttrsA(base, o, attrs);
}

LONG __ASM__ __SAVE_DS__
AddMTObject(__REG__(a0, struct Window *w), __REG__(a1, struct Requester *r),
    __REG__(a2, Object *o), __REG__(d0, LONG pos),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTAddObject(base, w, r, o, pos);
}

VOID __ASM__ __SAVE_DS__
RefreshMTObjectA(__REG__(a0, Object *o), __REG__(a1, struct Window *w),
    __REG__(a2, struct Requester *r), __REG__(a3, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTRefreshObjectA(base, o, w, r, attrs);
}

ULONG __ASM__ __SAVE_DS__
DoMTAsyncLayout(__REG__(a0, Object *o), __REG__(a1, struct gpLayout *gpl),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTDoAsyncLayout(base, o, gpl);
}

ULONG __ASM__ __SAVE_DS__
DoMTMethodA(__REG__(a0, Object *o), __REG__(a1, struct Window *w),
    __REG__(a2, struct Requester *r), __REG__(a3, Msg msg),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTDoMethodA(base, o, w, r, msg);
}

LONG __ASM__ __SAVE_DS__
RemoveMTObject(__REG__(a0, struct Window *w), __REG__(a1, Object *o),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTRemoveObject(base, w, o);
}

ULONG * __ASM__ __SAVE_DS__
GetMTMethods(__REG__(a0, Object *o), __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    return MTGetMethods(o);
}

struct MTMethods * __ASM__ __SAVE_DS__
GetMTTriggerMethods(__REG__(a0, Object *o), __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    return MTGetTriggerMethods(o);
}

ULONG __ASM__ __SAVE_DS__
PrintMTObjectA(__REG__(a0, Object *o), __REG__(a1, struct Window *w),
    __REG__(a2, struct Requester *r), __REG__(a3, struct mtPrint *msg),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTPrintObjectA(base, o, w, r, msg);
}

APTR __ASM__ __SAVE_DS__
ObtainMTDrawInfoA(__REG__(a0, Object *o), __REG__(a1, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTObtainDrawInfoA(base, o, attrs);
}

ULONG __ASM__ __SAVE_DS__
DrawMTObjectA(__REG__(a0, struct RastPort *rp), __REG__(a1, Object *o),
    __REG__(d0, LONG x), __REG__(d1, LONG y), __REG__(d2, LONG w),
    __REG__(d3, LONG h), __REG__(d4, LONG th), __REG__(d5, LONG tv),
    __REG__(a2, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTDrawObjectA(base, rp, o, x, y, w, h, th, tv, attrs);
}

VOID __ASM__ __SAVE_DS__
ReleaseMTDrawInfo(__REG__(a0, Object *o), __REG__(a1, APTR handle),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTReleaseDrawInfo(base, o, handle);
}

STRPTR __ASM__ __SAVE_DS__
GetMTString(__REG__(d0, ULONG id), __REG__(a6, struct MediaTypesLib *base))
{
    return MTGetString(base, id);
}

struct MediaType * __ASM__ __SAVE_DS__
LockMediaType(__REG__(a0, STRPTR basename), __REG__(a6, struct MediaTypesLib *base))
{
    return MTLockMediaType(base, basename);
}

VOID __ASM__ __SAVE_DS__
UnlockMediaType(__REG__(a0, struct MediaType *mt),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTUnlockMediaType(base, mt);
}

struct ToolNode * __ASM__ __SAVE_DS__
FindMTToolNodeA(__REG__(a0, struct List *toollist), __REG__(a1, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTFindToolNodeA(base, toollist, attrs);
}

ULONG __ASM__ __SAVE_DS__
LaunchMTToolA(__REG__(a0, struct Tool *tool), __REG__(a1, STRPTR project),
    __REG__(a2, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTLaunchToolA(base, tool, project, attrs);
}

struct MediaType * __ASM__ __SAVE_DS__
ExamineMT(__REG__(a0, BPTR lock), __REG__(a1, struct FileInfoBlock *fib),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTExamineMT(base, lock, fib);
}

ULONG __ASM__ __SAVE_DS__
DoMTDomainA(__REG__(a0, Object *o), __REG__(a1, struct Window *w),
    __REG__(a2, struct Requester *r), __REG__(a3, struct RastPort *rp),
    __REG__(d0, ULONG which), __REG__(a4, struct IBox *domain),
    __REG__(a5, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTDoDomainA(base, o, w, r, rp, which, domain, attrs);
}

ULONG * __ASM__ __SAVE_DS__
FindMTMethod(__REG__(a0, ULONG *m), __REG__(a1, ULONG id),
    __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    return MTFindMethod(m, id);
}

struct MTMethod * __ASM__ __SAVE_DS__
FindMTTriggerMethod(__REG__(a0, struct MTMethod *m), __REG__(a1, STRPTR command),
    __REG__(d0, ULONG id), __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    return MTFindTriggerMethod(m, command, id);
}

ULONG * __ASM__ __SAVE_DS__
CopyMTMethods(__REG__(a0, ULONG *methods), __REG__(a1, ULONG *inc),
    __REG__(a2, ULONG *exc), __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    return MTCopyMethods(methods, inc, exc);
}

struct MTMethod * __ASM__ __SAVE_DS__
CopyMTTriggerMethods(__REG__(a0, struct MTMethod *m),
    __REG__(a1, struct MTMethod *inc), __REG__(a2, struct MTMethod *exc),
    __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    return MTCopyTriggerMethods(m, inc, exc);
}

VOID __ASM__ __SAVE_DS__
FreeMTMethods(__REG__(a0, APTR m), __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    MTFreeMethods(m);
}

ULONG __ASM__ __SAVE_DS__
GetMTTriggerMethodDataFlags(__REG__(a0, struct MTMethod *m),
    __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    return MTGetTriggerMethodDataFlags(m);
}

ULONG __ASM__ __SAVE_DS__
SaveMTObjectA(__REG__(a0, Object *o), __REG__(a1, struct Window *w),
    __REG__(a2, struct Requester *r), __REG__(a3, STRPTR file),
    __REG__(d0, ULONG mode), __REG__(d1, BOOL saveicon),
    __REG__(a4, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTSaveObjectA(base, o, w, r, file, mode, saveicon, attrs);
}

LONG __ASM__ __SAVE_DS__
StartMTDragSelect(__REG__(a0, Object *o), __REG__(a1, struct Window *w),
    __REG__(a2, struct gpInput *gpi), __REG__(a6, struct MediaTypesLib *base))
{
    return MTStartDragSelect(base, o, w, gpi);
}

LONG __ASM__ __SAVE_DS__
PushMTData(__REG__(a0, Object *o), __REG__(a1, APTR data), __REG__(d0, ULONG len),
    __REG__(d1, ULONG flags), __REG__(a6, struct MediaTypesLib *base))
{
    return MTStreamPushData(base, o, data, len, flags);
}

LONG __ASM__ __SAVE_DS__
FlushMTData(__REG__(a0, Object *o), __REG__(a6, struct MediaTypesLib *base))
{
    return MTStreamFlushData(base, o);
}

LONG __ASM__ __SAVE_DS__
AbortMTLoad(__REG__(a0, Object *o), __REG__(a6, struct MediaTypesLib *base))
{
    return MTStreamAbortLoad(base, o);
}

LONG __ASM__ __SAVE_DS__
GetMTContainerInfoA(__REG__(a0, Object *o), __REG__(a1, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTGetContainerInfoA(base, o, attrs);
}

Object * __ASM__ __SAVE_DS__
NewMTSubstreamObjectA(__REG__(a0, Object *container), __REG__(d0, ULONG index),
    __REG__(a1, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTNewSubstreamObjectA(base, container, index, attrs);
}

struct MediaType * __ASM__ __SAVE_DS__
FindMediaTypeByMIMEA(__REG__(a0, STRPTR mime), __REG__(a1, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    (void)attrs;
    return MTMimeFind(base, mime);
}

LONG __ASM__ __SAVE_DS__
AddMTMimeAlias(__REG__(a0, struct MediaType *mt), __REG__(a1, STRPTR mime),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTMimeAddAlias(base, mt, mime);
}

struct MediaType * __ASM__ __SAVE_DS__
SniffMediaTypeA(__REG__(a0, APTR buf), __REG__(d0, ULONG len),
    __REG__(a1, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTSniffFromBuffer(base, buf, len, attrs);
}

LONG __ASM__ __SAVE_DS__
GetMTLastError(__REG__(a0, struct MTErrorInfo *info),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTGetLastErrorInfo(base, info);
}

Object * __ASM__ __SAVE_DS__
WrapDTObjectA(__REG__(a0, Object *dtobj), __REG__(a1, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTWrapDTObject(base, dtobj, attrs);
}

struct MTMetadata * __ASM__ __SAVE_DS__
AllocMTMetadataA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTAllocMetadata(base, attrs);
}

VOID __ASM__ __SAVE_DS__
DisposeMTMetadata(__REG__(a0, struct MTMetadata *entry),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTDisposeMetadata(base, entry);
}

struct MTMetadata * __ASM__ __SAVE_DS__
GetMTMetadataA(__REG__(a0, Object *o), __REG__(d0, ULONG id),
    __REG__(a1, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTLVOGetMetadataA(base, o, id, attrs);
}

LONG __ASM__ __SAVE_DS__
SetMTMetadataA(__REG__(a0, Object *o), __REG__(a1, struct MTMetadata *entry),
    __REG__(a2, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTLVOSetMetadataA(base, o, entry, attrs);
}

struct List * __ASM__ __SAVE_DS__
ListMTMetadataA(__REG__(a0, Object *o), __REG__(a1, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTLVOListMetadataA(base, o, attrs);
}

VOID __ASM__ __SAVE_DS__
FreeMTMetadataList(__REG__(a0, struct List *list),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTFreeMetadataList(base, list);
}

struct MTMetadata * __ASM__ __SAVE_DS__
NextMTMetadata(__REG__(a0, Object *o), __REG__(a1, struct MTMetadataIterator *iter),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTNextMetadata(base, o, iter);
}

VOID __ASM__ __SAVE_DS__
EndMTMetadataIteration(__REG__(a0, struct MTMetadataIterator *iter),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTEndMetadataIteration(base, iter);
}

struct MTMetadata * __ASM__ __SAVE_DS__
GetMTRawMetadataA(__REG__(a0, Object *o), __REG__(a1, STRPTR key),
    __REG__(a2, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTLVOGetRawMetadataA(base, o, key, attrs);
}

LONG __ASM__ __SAVE_DS__
SetMTRawMetadataA(__REG__(a0, Object *o), __REG__(a1, STRPTR key),
    __REG__(a2, struct MTMetadata *entry), __REG__(a3, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTLVOSetRawMetadataA(base, o, key, entry, attrs);
}

struct MTMetadata * __ASM__ __SAVE_DS__
GetMTCoverArtA(__REG__(a0, Object *o), __REG__(d0, ULONG index),
    __REG__(a1, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTLVOGetCoverArtA(base, o, index, attrs);
}

LONG __ASM__ __SAVE_DS__
ExtractMTMetadata(__REG__(a0, Object *o), __REG__(d0, ULONG flags),
    __REG__(a1, struct Task *task), __REG__(d1, ULONG bit),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTLVOExtractMetadata(base, o, flags, task, bit);
}

LONG __ASM__ __SAVE_DS__
WriteMTMetadata(__REG__(a0, Object *o), __REG__(d0, ULONG mode),
    __REG__(a1, STRPTR sidecar), __REG__(a6, struct MediaTypesLib *base))
{
    return MTLVOWriteMetadata(base, o, mode, sidecar);
}

LONG __ASM__ __SAVE_DS__
ReadMTMetadataSidecar(__REG__(a0, Object *o), __REG__(a1, STRPTR path),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTLVOReadMetadataSidecar(base, o, path);
}

LONG __ASM__ __SAVE_DS__
SetMTImageGeometryA(__REG__(a0, struct MTImage *img),
    __REG__(d0, ULONG w), __REG__(d1, ULONG h), __REG__(d2, ULONG fmt),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTImageSetGeometry(base, img, w, h, fmt);
}

LONG __ASM__ __SAVE_DS__
WriteMTImageRowsA(__REG__(a0, struct MTImage *img),
    __REG__(d0, ULONG y0), __REG__(d1, ULONG y1),
    __REG__(a1, APTR rows), __REG__(d2, ULONG bytesPerRow),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTImageWriteRows(base, img, y0, y1, rows, bytesPerRow);
}

/* Reflection / interfaces (mt_interface.c) */

struct List * __ASM__ __SAVE_DS__
ListMediaTypesA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTListMediaTypesA(base, attrs);
}

VOID __ASM__ __SAVE_DS__
FreeMediaTypeList(__REG__(a0, struct List *list),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTFreeMediaTypeList(base, list);
}

struct MTInterface * __ASM__ __SAVE_DS__
GetMTInterfaceA(__REG__(a0, Object *o), __REG__(d0, ULONG iid),
    __REG__(a1, struct TagItem *attrs), __REG__(a6, struct MediaTypesLib *base))
{
    return MTGetInterfaceA(base, o, iid, attrs);
}

ULONG __ASM__ __SAVE_DS__
MediaTypeHasInterface(__REG__(a0, struct MediaType *mt), __REG__(d0, ULONG iid),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTMediaTypeHasInterface(base, mt, iid);
}

VOID __ASM__ __SAVE_DS__
FreeMTJob(__REG__(a0, struct MTJob *job),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTFreeJob(base, job);
}

/* Conversion catalogue / picture convert (mt_conversion.c) */

struct List * __ASM__ __SAVE_DS__
EnumerateMTFormatsA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTEnumerateFormatsA(base, attrs);
}

VOID __ASM__ __SAVE_DS__
FreeMTFormatList(__REG__(a0, struct List *list),
    __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    MTFreeFormatList(list);
}

struct List * __ASM__ __SAVE_DS__
EnumerateMTConversionsA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTEnumerateConversionsA(base, attrs);
}

VOID __ASM__ __SAVE_DS__
FreeMTConversionList(__REG__(a0, struct List *list),
    __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    MTFreeConversionList(list);
}

struct MTConversionPath * __ASM__ __SAVE_DS__
FindMTConversionPathA(__REG__(a0, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTFindConversionPathA(base, attrs);
}

VOID __ASM__ __SAVE_DS__
FreeMTConversionPath(__REG__(a0, struct MTConversionPath *path),
    __REG__(a6, struct MediaTypesLib *base))
{
    (void)base;
    MTFreeConversionPath(path);
}

BOOL __ASM__ __SAVE_DS__
MTCanConvertA(__REG__(a0, STRPTR srcMime), __REG__(a1, STRPTR destMime),
    __REG__(d0, ULONG groupID), __REG__(a2, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTQueryCanConvertA(base, srcMime, destMime, groupID, attrs);
}

Object * __ASM__ __SAVE_DS__
ConvertMTPictureA(__REG__(a0, Object *src), __REG__(a1, STRPTR destMime),
    __REG__(a2, struct TagItem *attrs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTConvertPictureA(base, src, destMime, attrs);
}

VOID __ASM__ __SAVE_DS__
RegisterMTAnimation(__REG__(a0, Object *o),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTRegisterAnimation(base, o);
}

VOID __ASM__ __SAVE_DS__
UnregisterMTAnimation(__REG__(a0, Object *o),
    __REG__(a6, struct MediaTypesLib *base))
{
    MTUnregisterAnimation(base, o);
}

ULONG __ASM__ __SAVE_DS__
PulseMTAnimations(__REG__(d0, ULONG nowMs),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTPulseAnimations(base, nowMs);
}

LONG __ASM__ __SAVE_DS__
GotoMTFrame(__REG__(a0, Object *o), __REG__(d0, ULONG frame),
    __REG__(a6, struct MediaTypesLib *base))
{
    return MTGotoFrame(base, o, frame);
}
