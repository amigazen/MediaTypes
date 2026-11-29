/*
 * StartUp.c - mediatypes.library LVO trap and Exec library vectors (V51).
 */

#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <exec/initializers.h>
#include <proto/exec.h>
#include <proto/dos.h>

#include <intuition/cghooks.h>
#include <intuition/intuitionbase.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <proto/alib.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/metadataclass.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

extern ULONG L_OpenLibs(void);
extern void L_CloseLibs(void);
extern struct Resident ROMTag;
extern const char MT_LibName[];
extern const char MT_LibID[];

struct MediaTypesLib *MediaTypesBase = NULL;
struct ExecBase *SysBase = NULL;
struct DosLibrary *DOSBase = NULL;
struct Library *UtilityBase = NULL;
/* Match proto/intuition.h / proto/graphics.h / proto/iffparse.h types. */
struct IntuitionBase *IntuitionBase = NULL;
struct Library *IFFParseBase = NULL;
struct GfxBase *GfxBase = NULL;

#define MT_LIB_VERSION  51
#define MT_LIB_REVISION 8

LONG __ASM__ LibStart(void);
struct MediaTypesLib * __ASM__ __SAVE_DS__ InitLib(
    __REG__(a6, struct ExecBase *sysbase),
    __REG__(a0, BPTR seglist),
    __REG__(d0, struct MediaTypesLib *base));
struct MediaTypesLib * __ASM__ __SAVE_DS__ OpenLib(
    __REG__(a6, struct MediaTypesLib *base));
BPTR __ASM__ __SAVE_DS__ CloseLib(
    __REG__(a6, struct MediaTypesLib *base));
BPTR __ASM__ __SAVE_DS__ ExpungeLib(
    __REG__(a6, struct MediaTypesLib *base));
ULONG __ASM__ ExtFuncLib(void);

APTR FuncTab[];
extern struct MyDataInit DataTab[];

struct InitTable InitTab = {
    (ULONG)sizeof(struct MediaTypesLib),
    (APTR *)FuncTab,
    (APTR)DataTab,
    (APTR)InitLib
};

/* LVO entry points live in mt_lib.c */
extern LONG __ASM__ __SAVE_DS__ MTRLDispatch();
extern ULONG __ASM__ __SAVE_DS__ MTReserved();
extern struct MTLibraryInfo * __ASM__ __SAVE_DS__ ObtainMTLibraryInfo();
extern struct MTBuffer * __ASM__ __SAVE_DS__ CreateMTBufferA();
extern VOID __ASM__ __SAVE_DS__ RetainMTBuffer();
extern VOID __ASM__ __SAVE_DS__ ReleaseMTBuffer();
extern LONG __ASM__ __SAVE_DS__ GrantMTBuffer();
extern struct MTSource * __ASM__ __SAVE_DS__ CreateMTSourceA();
extern VOID __ASM__ __SAVE_DS__ DisposeMTSource();
extern LONG __ASM__ __SAVE_DS__ PushMTBuffer();
extern APTR __ASM__ __SAVE_DS__ PeekMTSource();
extern VOID __ASM__ __SAVE_DS__ ConsumeMTSource();
extern LONG __ASM__ __SAVE_DS__ WaitMTSource();
extern struct MTJob * __ASM__ __SAVE_DS__ SubmitMTJobA();
extern VOID __ASM__ __SAVE_DS__ AbortMTJob();
extern struct MTEvent * __ASM__ __SAVE_DS__ GetMTEvent();
extern VOID __ASM__ __SAVE_DS__ ReplyMTEvent();
extern LONG __ASM__ __SAVE_DS__ DrawMTImageA();
extern struct MTImage * __ASM__ __SAVE_DS__ ObtainMTImageA();
extern VOID __ASM__ __SAVE_DS__ ReleaseMTImage();
extern struct MTImage * __ASM__ __SAVE_DS__ ObtainMTThumbnailA();
extern ULONG __ASM__ __SAVE_DS__ PurgeMTMemoryA();
extern VOID __ASM__ __SAVE_DS__ SetMTMemoryBudgetA();
extern struct MediaType * __ASM__ __SAVE_DS__ ObtainMediaTypeA();
extern VOID __ASM__ __SAVE_DS__ ReleaseMediaType();
extern Object * __ASM__ __SAVE_DS__ NewMTObjectA();
extern VOID __ASM__ __SAVE_DS__ DisposeMTObject();
extern ULONG __ASM__ __SAVE_DS__ SetMTAttrsA();
extern ULONG __ASM__ __SAVE_DS__ GetMTAttrsA();
extern LONG __ASM__ __SAVE_DS__ AddMTObject();
extern VOID __ASM__ __SAVE_DS__ RefreshMTObjectA();
extern ULONG __ASM__ __SAVE_DS__ DoMTAsyncLayout();
extern ULONG __ASM__ __SAVE_DS__ DoMTMethodA();
extern LONG __ASM__ __SAVE_DS__ RemoveMTObject();
extern ULONG * __ASM__ __SAVE_DS__ GetMTMethods();
extern struct MTMethods * __ASM__ __SAVE_DS__ GetMTTriggerMethods();
extern ULONG __ASM__ __SAVE_DS__ PrintMTObjectA();
extern APTR __ASM__ __SAVE_DS__ ObtainMTDrawInfoA();
extern ULONG __ASM__ __SAVE_DS__ DrawMTObjectA();
extern VOID __ASM__ __SAVE_DS__ ReleaseMTDrawInfo();
extern STRPTR __ASM__ __SAVE_DS__ GetMTString();
extern struct MediaType * __ASM__ __SAVE_DS__ LockMediaType();
extern VOID __ASM__ __SAVE_DS__ UnlockMediaType();
extern struct ToolNode * __ASM__ __SAVE_DS__ FindMTToolNodeA();
extern ULONG __ASM__ __SAVE_DS__ LaunchMTToolA();
extern struct MediaType * __ASM__ __SAVE_DS__ ExamineMT();
extern ULONG __ASM__ __SAVE_DS__ DoMTDomainA();
extern ULONG * __ASM__ __SAVE_DS__ FindMTMethod();
extern struct MTMethod * __ASM__ __SAVE_DS__ FindMTTriggerMethod();
extern ULONG * __ASM__ __SAVE_DS__ CopyMTMethods();
extern struct MTMethod * __ASM__ __SAVE_DS__ CopyMTTriggerMethods();
extern VOID __ASM__ __SAVE_DS__ FreeMTMethods();
extern ULONG __ASM__ __SAVE_DS__ GetMTTriggerMethodDataFlags();
extern ULONG __ASM__ __SAVE_DS__ SaveMTObjectA();
extern LONG __ASM__ __SAVE_DS__ StartMTDragSelect();
extern LONG __ASM__ __SAVE_DS__ PushMTData();
extern LONG __ASM__ __SAVE_DS__ FlushMTData();
extern LONG __ASM__ __SAVE_DS__ AbortMTLoad();
extern LONG __ASM__ __SAVE_DS__ GetMTContainerInfoA();
extern Object * __ASM__ __SAVE_DS__ NewMTSubstreamObjectA();
extern struct MediaType * __ASM__ __SAVE_DS__ FindMediaTypeByMIMEA();
extern LONG __ASM__ __SAVE_DS__ AddMTMimeAlias();
extern struct MediaType * __ASM__ __SAVE_DS__ SniffMediaTypeA();
extern LONG __ASM__ __SAVE_DS__ GetMTLastError();
extern Object * __ASM__ __SAVE_DS__ WrapDTObjectA();
extern struct MTMetadata * __ASM__ __SAVE_DS__ AllocMTMetadataA();
extern VOID __ASM__ __SAVE_DS__ DisposeMTMetadata();
extern struct MTMetadata * __ASM__ __SAVE_DS__ GetMTMetadataA();
extern LONG __ASM__ __SAVE_DS__ SetMTMetadataA();
extern struct List * __ASM__ __SAVE_DS__ ListMTMetadataA();
extern VOID __ASM__ __SAVE_DS__ FreeMTMetadataList();
extern struct MTMetadata * __ASM__ __SAVE_DS__ NextMTMetadata();
extern VOID __ASM__ __SAVE_DS__ EndMTMetadataIteration();
extern struct MTMetadata * __ASM__ __SAVE_DS__ GetMTRawMetadataA();
extern LONG __ASM__ __SAVE_DS__ SetMTRawMetadataA();
extern struct MTMetadata * __ASM__ __SAVE_DS__ GetMTCoverArtA();
extern LONG __ASM__ __SAVE_DS__ ExtractMTMetadata();
extern LONG __ASM__ __SAVE_DS__ WriteMTMetadata();
extern LONG __ASM__ __SAVE_DS__ ReadMTMetadataSidecar();
extern LONG __ASM__ __SAVE_DS__ SetMTImageGeometryA();
extern LONG __ASM__ __SAVE_DS__ WriteMTImageRowsA();
extern struct List * __ASM__ __SAVE_DS__ ListMediaTypesA();
extern VOID __ASM__ __SAVE_DS__ FreeMediaTypeList();
extern struct MTInterface * __ASM__ __SAVE_DS__ GetMTInterfaceA();
extern ULONG __ASM__ __SAVE_DS__ MediaTypeHasInterface();
extern VOID __ASM__ __SAVE_DS__ FreeMTJob();
extern struct List * __ASM__ __SAVE_DS__ EnumerateMTFormatsA();
extern VOID __ASM__ __SAVE_DS__ FreeMTFormatList();
extern struct List * __ASM__ __SAVE_DS__ EnumerateMTConversionsA();
extern VOID __ASM__ __SAVE_DS__ FreeMTConversionList();
extern struct MTConversionPath * __ASM__ __SAVE_DS__ FindMTConversionPathA();
extern VOID __ASM__ __SAVE_DS__ FreeMTConversionPath();
extern BOOL __ASM__ __SAVE_DS__ MTCanConvertA();
extern Object * __ASM__ __SAVE_DS__ ConvertMTPictureA();
extern VOID __ASM__ __SAVE_DS__ RegisterMTAnimation();
extern VOID __ASM__ __SAVE_DS__ UnregisterMTAnimation();
extern ULONG __ASM__ __SAVE_DS__ PulseMTAnimations();
extern LONG __ASM__ __SAVE_DS__ GotoMTFrame();

APTR FuncTab[] = {
    (APTR)OpenLib,
    (APTR)CloseLib,
    (APTR)ExpungeLib,
    (APTR)ExtFuncLib,
    /* Common / performance block (architecture §2.2) */
    (APTR)MTRLDispatch,
    (APTR)ObtainMTLibraryInfo,
    (APTR)CreateMTBufferA,
    (APTR)RetainMTBuffer,
    (APTR)ReleaseMTBuffer,
    (APTR)GrantMTBuffer,
    (APTR)CreateMTSourceA,
    (APTR)DisposeMTSource,
    (APTR)PushMTBuffer,
    (APTR)PeekMTSource,
    (APTR)ConsumeMTSource,
    (APTR)WaitMTSource,
    (APTR)SubmitMTJobA,
    (APTR)AbortMTJob,
    (APTR)GetMTEvent,
    (APTR)ReplyMTEvent,
    (APTR)DrawMTImageA,
    (APTR)ObtainMTImageA,
    (APTR)ReleaseMTImage,
    (APTR)ObtainMTThumbnailA,
    (APTR)PurgeMTMemoryA,
    (APTR)SetMTMemoryBudgetA,
    /* Datatypes-order public block */
    (APTR)ObtainMediaTypeA,
    (APTR)ReleaseMediaType,
    (APTR)NewMTObjectA,
    (APTR)DisposeMTObject,
    (APTR)SetMTAttrsA,
    (APTR)GetMTAttrsA,
    (APTR)AddMTObject,
    (APTR)RefreshMTObjectA,
    (APTR)DoMTAsyncLayout,
    (APTR)DoMTMethodA,
    (APTR)RemoveMTObject,
    (APTR)GetMTMethods,
    (APTR)GetMTTriggerMethods,
    (APTR)PrintMTObjectA,
    (APTR)ObtainMTDrawInfoA,
    (APTR)DrawMTObjectA,
    (APTR)ReleaseMTDrawInfo,
    (APTR)GetMTString,
    (APTR)LockMediaType,
    (APTR)UnlockMediaType,
    (APTR)FindMTToolNodeA,
    (APTR)LaunchMTToolA,
    (APTR)ExamineMT,
    (APTR)DoMTDomainA,
    (APTR)FindMTMethod,
    (APTR)FindMTTriggerMethod,
    (APTR)CopyMTMethods,
    (APTR)CopyMTTriggerMethods,
    (APTR)FreeMTMethods,
    (APTR)GetMTTriggerMethodDataFlags,
    (APTR)SaveMTObjectA,
    (APTR)StartMTDragSelect,
    /* Extensions */
    (APTR)PushMTData,
    (APTR)FlushMTData,
    (APTR)AbortMTLoad,
    (APTR)GetMTContainerInfoA,
    (APTR)NewMTSubstreamObjectA,
    (APTR)FindMediaTypeByMIMEA,
    (APTR)AddMTMimeAlias,
    (APTR)SniffMediaTypeA,
    (APTR)GetMTLastError,
    (APTR)WrapDTObjectA,
    (APTR)AllocMTMetadataA,
    (APTR)DisposeMTMetadata,
    (APTR)GetMTMetadataA,
    (APTR)SetMTMetadataA,
    (APTR)ListMTMetadataA,
    (APTR)FreeMTMetadataList,
    (APTR)NextMTMetadata,
    (APTR)EndMTMetadataIteration,
    (APTR)GetMTRawMetadataA,
    (APTR)SetMTRawMetadataA,
    (APTR)GetMTCoverArtA,
    (APTR)ExtractMTMetadata,
    (APTR)WriteMTMetadata,
    (APTR)ReadMTMetadataSidecar,
    (APTR)SetMTImageGeometryA,
    (APTR)WriteMTImageRowsA,
    /* Reflection / interfaces (-510 .. -534) */
    (APTR)ListMediaTypesA,
    (APTR)FreeMediaTypeList,
    (APTR)GetMTInterfaceA,
    (APTR)MediaTypeHasInterface,
    (APTR)FreeMTJob,
    /* Conversion catalogue + picture convert (-540 .. -582) */
    (APTR)EnumerateMTFormatsA,
    (APTR)FreeMTFormatList,
    (APTR)EnumerateMTConversionsA,
    (APTR)FreeMTConversionList,
    (APTR)FindMTConversionPathA,
    (APTR)FreeMTConversionPath,
    (APTR)MTCanConvertA,
    (APTR)ConvertMTPictureA,
    /* Multi-frame picture autoplay (-588 .. -606) */
    (APTR)RegisterMTAnimation,
    (APTR)UnregisterMTAnimation,
    (APTR)PulseMTAnimations,
    (APTR)GotoMTFrame,
    (APTR)((LONG)-1)
};

LONG
__ASM__ LibStart(void)
{
    return -1;
}

struct MediaTypesLib *
__ASM__ __SAVE_DS__ InitLib(
    __REG__(a6, struct ExecBase *sysbase),
    __REG__(a0, BPTR seglist),
    __REG__(d0, struct MediaTypesLib *base))
{
    LONG i;

    MediaTypesBase = base;
    base->lib.lib_Node.ln_Type = NT_LIBRARY;
    base->lib.lib_Node.ln_Name = (char *)MT_LibName;
    base->lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    base->lib.lib_Version = MT_LIB_VERSION;
    base->lib.lib_Revision = MT_LIB_REVISION;
    base->lib.lib_IdString = (STRPTR)MT_LibID;
    SysBase = sysbase;
    base->mtl_SegList = seglist;

    if (L_OpenLibs() != 0) {
        return (struct MediaTypesLib *)NULL;
    }

    for (i = 0; i < MT_MAX_LOCKS; i++) {
        InitSemaphore(&base->mtl_Lock[i]);
    }
    NewList((struct List *)&base->mtl_Jobs);
    NewList((struct List *)&base->mtl_Pending);
    base->mtl_WorkersActive = 0;

    base->mtl_LibInfo.mli_Version = 1;
    base->mtl_LibInfo.mli_LibVersion = MT_LIB_VERSION;
    base->mtl_LibInfo.mli_LibRevision = MT_LIB_REVISION;
    base->mtl_LibInfo.mli_AbiFlags =
        MTABI_BUFFERS | MTABI_GRANTS | MTABI_PROGRESSIVE | MTABI_JOBS;
    base->mtl_LibInfo.mli_WorkerDefault = 2;

    if (!MTPoolInit(base)) {
        L_CloseLibs();
        return (struct MediaTypesLib *)NULL;
    }

    MTRegistryInit(base);
    MTDescriptorLoadAll(base);
    MTRegisterBuiltins(base);
    MTClassInit(base);
    MTPictureClassInit(base);
    MTLegacyWrapClassInit(base);
    MTDocumentClassInit(base);
    MTMusicClassInit(base);
    MTSoundtrackClassInit(base);
    MTContainerClassInit(base);
    MTFilterClassInit(base);
    return base;
}

struct MediaTypesLib *
__ASM__ __SAVE_DS__ OpenLib(__REG__(a6, struct MediaTypesLib *base))
{
    base->lib.lib_OpenCnt++;
    base->lib.lib_Flags &= ~LIBF_DELEXP;
    return base;
}

BPTR
__ASM__ __SAVE_DS__ CloseLib(__REG__(a6, struct MediaTypesLib *base))
{
    base->lib.lib_OpenCnt--;
    if (base->lib.lib_OpenCnt == 0) {
        if (base->lib.lib_Flags & LIBF_DELEXP) {
            return ExpungeLib(base);
        }
    }
    return 0;
}

BPTR
__ASM__ __SAVE_DS__ ExpungeLib(__REG__(a6, struct MediaTypesLib *base))
{
    BPTR seg;

    if (base->lib.lib_OpenCnt != 0) {
        base->lib.lib_Flags |= LIBF_DELEXP;
        return 0;
    }
    /*
     * Refuse if .mediatype plugins still subclass mediatypesclass
     * (FlushLibs may expunge us before them).  Stay resident.
     */
    if (!MTClassExpunge(base)) {
        base->lib.lib_Flags |= LIBF_DELEXP;
        return 0;
    }
    /* Once only — MTDescriptorFreeAll used to Free+Init+Free again. */
    MTRegistryFree(base);
    MTCloseDataTypes(base);
    MTCloseFastForward(base);
    MTImageFreePenCache(base);
    MTPoolFree(base);
    L_CloseLibs();
    seg = base->mtl_SegList;
    Remove(&base->lib.lib_Node);
    FreeMem((APTR)((BYTE *)base - base->lib.lib_NegSize),
        base->lib.lib_NegSize + base->lib.lib_PosSize);
    MediaTypesBase = NULL;
    return seg;
}

ULONG
__ASM__ ExtFuncLib(void)
{
    return 0;
}
