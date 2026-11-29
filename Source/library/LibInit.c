/*
 * LibInit.c - mediatypes.library ROMTag, DataTab, version strings, L_OpenLibs.
 */

#define __USE_SYSBASE

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <exec/initializers.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>

#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>

#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

#include "mt_cgx.h"

#define MT_LIB_VERSION   51
/* 51.1: ListMediaTypesA .. FreeMTJob (LVO -510 .. -534) */
/* 51.2: MTIF chunk, MTIID_ENGINE/SEGMENTS, plugin-presence cache, jpeg builtin */
/* 51.3: conversion catalogue LVOs + ConvertMTPictureA (-540 .. -582) */
/* 51.4: Expunge — heap MIME for builtins; refuse FreeClass with subclasses */
/* 51.5: MTA/MTIA_MemoryChip/Fast; Chip masks; MTMBA_Budget */
/* 51.6: optional CyberGraphX WritePixelArray/ScalePixelArray deep blit */
/* 51.7: lazy CGX open (never from InitLib — broken CGX must not block AWeb) */
/* 51.8: Register/Unregister/Pulse/GotoMTFrame multi-frame picture autoplay */
#define MT_LIB_REVISION  8

#define EXLIBNAME "mediatypes"
#define EXLIBVER  " 51.8 (25.11.2026)"

const char MT_LibName[] = EXLIBNAME ".library";
const char MT_LibID[]   = EXLIBNAME EXLIBVER;
const char MT_VerString[] = "\0$VER: " EXLIBNAME EXLIBVER;

extern struct ExecBase *SysBase;
extern struct DosLibrary *DOSBase;
extern struct Library *UtilityBase;
extern struct IntuitionBase *IntuitionBase;
extern struct Library *IFFParseBase;
extern struct GfxBase *GfxBase;

extern struct InitTable InitTab;
extern APTR EndResident;

ULONG __SAVE_DS__ L_OpenLibs(VOID);
void L_CloseLibs(VOID);

ULONG __SAVE_DS__
L_OpenLibs(VOID)
{
    DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 37);
    if (DOSBase == NULL) {
        return 1;
    }
    UtilityBase = OpenLibrary("utility.library", 37);
    if (UtilityBase == NULL) {
        CloseLibrary((struct Library *)DOSBase);
        DOSBase = NULL;
        return 1;
    }
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37);
    if (IntuitionBase == NULL) {
        CloseLibrary(UtilityBase);
        UtilityBase = NULL;
        CloseLibrary((struct Library *)DOSBase);
        DOSBase = NULL;
        return 1;
    }
    IFFParseBase = OpenLibrary("iffparse.library", 37);
    if (IFFParseBase == NULL) {
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = NULL;
        CloseLibrary(UtilityBase);
        UtilityBase = NULL;
        CloseLibrary((struct Library *)DOSBase);
        DOSBase = NULL;
        return 1;
    }
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37);
    if (GfxBase == NULL) {
        CloseLibrary(IFFParseBase);
        IFFParseBase = NULL;
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = NULL;
        CloseLibrary(UtilityBase);
        UtilityBase = NULL;
        CloseLibrary((struct Library *)DOSBase);
        DOSBase = NULL;
        return 1;
    }
    /*
     * Do not OpenLibrary(cybergraphics) here. AWebGo opens mediatypes at
     * Installmtimgsource(); a broken CGX Init would abort the whole app.
     * MTCgxOpen() runs lazily on the first deep DrawMTImageA instead.
     */
    return 0;
}

void __SAVE_DS__
L_CloseLibs(VOID)
{
    MTCgxClose();
    if (GfxBase != NULL) {
        CloseLibrary((struct Library *)GfxBase);
        GfxBase = NULL;
    }
    if (IFFParseBase != NULL) {
        CloseLibrary(IFFParseBase);
        IFFParseBase = NULL;
    }
    if (IntuitionBase != NULL) {
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = NULL;
    }
    if (UtilityBase != NULL) {
        CloseLibrary(UtilityBase);
        UtilityBase = NULL;
    }
    if (DOSBase != NULL) {
        CloseLibrary((struct Library *)DOSBase);
        DOSBase = NULL;
    }
}

struct Resident ROMTag = {
    RTC_MATCHWORD,
    &ROMTag,
    &EndResident,
    RTF_AUTOINIT,
    MT_LIB_VERSION,
    NT_LIBRARY,
    0,
    (APTR)MT_LibName,
    (APTR)MT_LibID,
    (APTR)&InitTab
};

APTR EndResident;

/* InitStruct table — array of typed initialisers, terminated by 0. */
struct MyDataInit DataTab[] = {
    { 0xE000, 8,  NT_LIBRARY },
    { 0x0080, 10, (ULONG)MT_LibName },
    { 0xE000, 14, LIBF_SUMUSED | LIBF_CHANGED },
    { 0xD000, 20, MT_LIB_VERSION },
    { 0xD000, 22, MT_LIB_REVISION },
    { 0x0080, 24, (ULONG)MT_LibID },
    { 0, 0, 0 }
};

#ifdef __SASC
void __regargs __chkabort(void) { }
void __regargs _CXBRK(void)     { }
#endif
