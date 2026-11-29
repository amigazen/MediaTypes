/*
 * startup.c - ogg.mediatype Exec library (ObtainEngine / ObtainMTClassInfo).
 */

#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/resident.h>
#include <intuition/intuitionbase.h>
#include <proto/exec.h>
#include <proto/intuition.h>

#include <mediatypes/compiler.h>
#include "ogg_class.h"

struct ExecBase *SysBase;
struct Library *OggBase;
static BPTR libseglist;
struct IntuitionBase *IntuitionBase;
struct Library *UtilityBase;
struct Library *DOSBase;

extern struct Library *MediaTypesBase;

#define OGG_VERSION   51
#define OGG_REVISION  0
#define OGG_LIBNAME   "ogg.mediatype"
#define OGG_LIBID     "ogg.mediatype 51.0 (29.11.2026)"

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

static char __aligned libname[] = OGG_LIBNAME;
static char __aligned libid[] = OGG_LIBID;

struct Resident __aligned romtag = {
    RTC_MATCHWORD,
    &romtag,
    &romtag + 1,
    RTF_AUTOINIT,
    OGG_VERSION,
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
    OggBase = libbase;
    libseglist = seglist;
    libbase->lib_Node.ln_Type = NT_LIBRARY;
    libbase->lib_Node.ln_Name = libname;
    libbase->lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    libbase->lib_Version = OGG_VERSION;
    libbase->lib_Revision = OGG_REVISION;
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
    if (OggMakeClass() == NULL) {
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
    OggFreeClass();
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
    return OggClass;
}

struct MTClassInfo * __ASM__ __SAVE_DS__
ObtainMTClassInfo(void)
{
    return OggClassInfo();
}
