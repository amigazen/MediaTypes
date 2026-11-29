/*
 * startup.c - jpeg.mediatype Exec library (ObtainEngine / ObtainMTClassInfo).
 */

#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/resident.h>
#include <intuition/intuitionbase.h>
#include <proto/exec.h>
#include <proto/intuition.h>

#include <mediatypes/compiler.h>
#include "jpeg_class.h"

struct ExecBase *SysBase;
struct Library *JpegBase;
static BPTR libseglist;
struct IntuitionBase *IntuitionBase;
struct Library *UtilityBase;
struct Library *DOSBase;

extern struct Library *MediaTypesBase;

#define JPEG_VERSION   51
#define JPEG_REVISION  0
#define JPEG_LIBNAME   "jpeg.mediatype"
#define JPEG_LIBID     "jpeg.mediatype 51.0 (13.11.2026)"

struct Library * __ASM__ __SAVE_DS__ Initlib(
    __REG__(a6, struct ExecBase *sysbase),
    __REG__(a0, BPTR seglist),
    __REG__(d0, struct Library *libbase));
struct Library * __ASM__ __SAVE_DS__ Openlib(
    __REG__(a6, struct Library *libbase));
BPTR __ASM__ __SAVE_DS__ Closelib(
    __REG__(a6, struct Library *libbase));
BPTR __ASM__ __SAVE_DS__ Expungelib(
    __REG__(a6, struct Library *libbase));
ULONG __ASM__ Extfunclib(void);
Class * __ASM__ __SAVE_DS__ ObtainEngine(void);
struct MTClassInfo * __ASM__ __SAVE_DS__ ObtainMTClassInfo(void);

LONG __ASM__ __SAVE_DS__ Libstart(void)
{
    return -1;
}

static APTR functable[] = {
    Openlib,
    Closelib,
    Expungelib,
    Extfunclib,
    ObtainEngine,
    ObtainMTClassInfo,
    (APTR)-1
};

static ULONG inittab[] = {
    sizeof(struct Library),
    (ULONG)functable,
    0,
    (ULONG)Initlib
};

static char __aligned libname[] = JPEG_LIBNAME;
static char __aligned libid[] = JPEG_LIBID;

struct Resident __aligned romtag = {
    RTC_MATCHWORD,
    &romtag,
    &romtag + 1,
    RTF_AUTOINIT,
    JPEG_VERSION,
    NT_LIBRARY,
    0,
    libname,
    libid,
    inittab
};

struct Library * __ASM__ __SAVE_DS__
Initlib(__REG__(a6, struct ExecBase *sysbase),
    __REG__(a0, BPTR seglist),
    __REG__(d0, struct Library *libbase))
{
    SysBase = sysbase;
    JpegBase = libbase;
    libseglist = seglist;
    libbase->lib_Node.ln_Type = NT_LIBRARY;
    libbase->lib_Node.ln_Name = libname;
    libbase->lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    libbase->lib_Version = JPEG_VERSION;
    libbase->lib_Revision = JPEG_REVISION;
    libbase->lib_IdString = (APTR)libid;

    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37);
    UtilityBase = OpenLibrary("utility.library", 37);
    DOSBase = OpenLibrary("dos.library", 37);
    MediaTypesBase = OpenLibrary("mediatypes.library", 51);
    if (IntuitionBase == NULL || UtilityBase == NULL || MediaTypesBase == NULL) {
        if (MediaTypesBase) CloseLibrary(MediaTypesBase);
        if (UtilityBase) CloseLibrary(UtilityBase);
        if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
        if (DOSBase) CloseLibrary(DOSBase);
        return NULL;
    }
    if (JpegMakeClass() == NULL) {
        CloseLibrary(MediaTypesBase);
        CloseLibrary(UtilityBase);
        CloseLibrary((struct Library *)IntuitionBase);
        CloseLibrary(DOSBase);
        return NULL;
    }
    return libbase;
}

struct Library * __ASM__ __SAVE_DS__
Openlib(__REG__(a6, struct Library *libbase))
{
    libbase->lib_OpenCnt++;
    libbase->lib_Flags &= ~LIBF_DELEXP;
    return libbase;
}

BPTR __ASM__ __SAVE_DS__
Closelib(__REG__(a6, struct Library *libbase))
{
    libbase->lib_OpenCnt--;
    if (libbase->lib_OpenCnt == 0 && (libbase->lib_Flags & LIBF_DELEXP)) {
        return Expungelib(libbase);
    }
    return 0;
}

BPTR __ASM__ __SAVE_DS__
Expungelib(__REG__(a6, struct Library *libbase))
{
    BPTR seg;

    if (libbase->lib_OpenCnt != 0) {
        libbase->lib_Flags |= LIBF_DELEXP;
        return 0;
    }
    JpegFreeClass();
    if (MediaTypesBase) {
        CloseLibrary(MediaTypesBase);
        MediaTypesBase = NULL;
    }
    if (UtilityBase) CloseLibrary(UtilityBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    if (DOSBase) CloseLibrary(DOSBase);
    Remove(&libbase->lib_Node);
    seg = libseglist;
    FreeMem((char *)libbase - libbase->lib_NegSize,
        libbase->lib_NegSize + libbase->lib_PosSize);
    return seg;
}

ULONG __ASM__
Extfunclib(void)
{
    return 0;
}

Class * __ASM__ __SAVE_DS__
ObtainEngine(void)
{
    return JpegClass;
}

struct MTClassInfo * __ASM__ __SAVE_DS__
ObtainMTClassInfo(void)
{
    return JpegClassInfo();
}
