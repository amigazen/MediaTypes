/*
 * startup.c - gadgets/mediatype.gadget ClassLibrary (GetClass LVO -30).
 */

#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/resident.h>
#include <dos/dos.h>
#include <intuition/classes.h>
#include <intuition/intuitionbase.h>
#include <proto/exec.h>
#include <proto/intuition.h>

#include <mediatypes/compiler.h>
#include "mtgadget_class.h"

struct ExecBase *SysBase;
struct Library *MediaTypeGadgetBase;
static BPTR libseglist;
struct IntuitionBase *IntuitionBase;
struct Library *UtilityBase;
struct Library *DOSBase;
struct Library *GfxBase;
struct Library *MediaTypesBase;

#define MTG_VERSION   51
#define MTG_REVISION  0
#define MTG_LIBNAME   "mediatype.gadget"
#define MTG_LIBID     "mediatype.gadget 51.0 (14.11.2026)"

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
Class * __ASM__ __SAVE_DS__ MEDIATYPEGADGET_GetClass(void);

LONG __ASM__ __SAVE_DS__ Libstart(void)
{
    return -1;
}

static APTR functable[] = {
    Openlib,
    Closelib,
    Expungelib,
    Extfunclib,
    MEDIATYPEGADGET_GetClass,
    (APTR)-1
};

static ULONG inittab[] = {
    sizeof(struct ClassLibrary),
    (ULONG)functable,
    0,
    (ULONG)Initlib
};

static char __aligned libname[] = MTG_LIBNAME;
static char __aligned libid[] = MTG_LIBID;

struct Resident __aligned romtag = {
    RTC_MATCHWORD,
    &romtag,
    &romtag + 1,
    RTF_AUTOINIT,
    MTG_VERSION,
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
    struct ClassLibrary *clib;
    Class *cl;

    SysBase = sysbase;
    MediaTypeGadgetBase = libbase;
    libseglist = seglist;
    clib = (struct ClassLibrary *)libbase;

    libbase->lib_Node.ln_Type = NT_LIBRARY;
    libbase->lib_Node.ln_Name = libname;
    libbase->lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    libbase->lib_Version = MTG_VERSION;
    libbase->lib_Revision = MTG_REVISION;
    libbase->lib_IdString = (APTR)libid;
    clib->cl_Class = NULL;

    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
    UtilityBase = OpenLibrary("utility.library", 47);
    DOSBase = OpenLibrary("dos.library", 37);
    GfxBase = OpenLibrary("graphics.library", 39);
    MediaTypesBase = OpenLibrary("mediatypes.library", 51);
    if (IntuitionBase == NULL || UtilityBase == NULL || DOSBase == NULL ||
        GfxBase == NULL || MediaTypesBase == NULL) {
        if (MediaTypesBase) CloseLibrary(MediaTypesBase);
        if (GfxBase) CloseLibrary(GfxBase);
        if (DOSBase) CloseLibrary(DOSBase);
        if (UtilityBase) CloseLibrary(UtilityBase);
        if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
        return NULL;
    }

    cl = MTGadgetMakeClass();
    if (cl == NULL) {
        CloseLibrary(MediaTypesBase);
        CloseLibrary(GfxBase);
        CloseLibrary(DOSBase);
        CloseLibrary(UtilityBase);
        CloseLibrary((struct Library *)IntuitionBase);
        return NULL;
    }
    clib->cl_Class = cl;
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
    struct ClassLibrary *clib;

    if (libbase->lib_OpenCnt != 0) {
        libbase->lib_Flags |= LIBF_DELEXP;
        return 0;
    }
    clib = (struct ClassLibrary *)libbase;
    clib->cl_Class = NULL;
    MTGadgetFreeClass();
    if (MediaTypesBase) {
        CloseLibrary(MediaTypesBase);
        MediaTypesBase = NULL;
    }
    if (GfxBase) {
        CloseLibrary(GfxBase);
        GfxBase = NULL;
    }
    if (DOSBase) {
        CloseLibrary(DOSBase);
        DOSBase = NULL;
    }
    if (UtilityBase) {
        CloseLibrary(UtilityBase);
        UtilityBase = NULL;
    }
    if (IntuitionBase) {
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = NULL;
    }
    Remove((struct Node *)libbase);
    seg = libseglist;
    FreeMem((APTR)((ULONG)libbase - (ULONG)libbase->lib_NegSize),
        (ULONG)libbase->lib_NegSize + (ULONG)libbase->lib_PosSize);
    return seg;
}

ULONG __ASM__
Extfunclib(void)
{
    return 0;
}

Class * __ASM__ __SAVE_DS__
MEDIATYPEGADGET_GetClass(void)
{
    struct ClassLibrary *clib;

    clib = (struct ClassLibrary *)MediaTypeGadgetBase;
    if (clib == NULL) {
        return NULL;
    }
    return clib->cl_Class;
}
