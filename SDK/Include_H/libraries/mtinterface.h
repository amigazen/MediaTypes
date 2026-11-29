/*
 * mtinterface.h - mediatypes.library runtime interfaces / reflection (V51).
 *
 * Format classes are flat subclasses of mediatypesclass: png.mediatype does
 * not derive from a "picture" root and sound formats will not derive from a
 * "sound" root.  Instead every mediatype can be asked, at run time, for a
 * named standard interface - a versioned table of function vectors with
 * the same layout for every format that offers it.  All picture mediatypes
 * therefore expose identical picture methods without sharing a superclass.
 *
 *  (a) Interrogation without instantiating anything:
 *
 *      struct List *l = ListMediaTypes(MTLT_Interface, MTIID_PICTURE,
 *                                      TAG_END);
 *      for (n = l->lh_Head; n->ln_Succ; n = n->ln_Succ)
 *          ... ((struct MTTypeNode *)n)->mtyn_MediaType ...
 *      FreeMediaTypeList(l);
 *
 *      MediaTypeHasInterface(mt, MTIID_PICTURE) returns the highest
 *      interface version the type offers (0 = not offered).
 *
 *  (b) Method access on a live object:
 *
 *      struct MTPictureIface *pic;
 *      pic = (struct MTPictureIface *)GetMTInterface(obj, MTIID_PICTURE,
 *                                       MTIT_Version, MTIV_PICTURE, TAG_END);
 *      if (pic) {
 *          pic->mpic_Decode(pic, obj, NULL);
 *          pic->mpic_Draw(pic, obj, rp, NULL, &dst, NULL);
 *      }
 *
 * Resolution order: GetMTInterfaceA() sends MTM_GETINTERFACE to the object.
 * A format class that implements an interface natively answers for that ID
 * (MIFF_NATIVE) and passes every other ID to its superclass.  The root
 * mediatypesclass answers with a library adapter (MIFF_ADAPTER) built on the
 * generic machinery (decoder jobs, MTImage, DrawMTImageA, metadata store) when
 * the object's media type qualifies.  A class can therefore override one
 * vector table without re-implementing the others.
 *
 * Lifetime: an interface pointer is valid for as long as the object it was
 * obtained from.  Tables are never freed by the caller.
 *
 * Calling convention: all vectors are stack-argument C functions
 * (__STDARGS__).  Clients built with PARAMETERS=REGISTERS still call them
 * correctly because the pointer types carry the qualifier; implementations
 * in a .mediatype must also be __SAVE_DS__ to reach their own globals.
 * Vectors are callable from any task that may use the object, except where
 * a vector's comment says it needs the object's owning task.
 */

#ifndef LIBRARIES_MTINTERFACE_H
#define LIBRARIES_MTINTERFACE_H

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
#ifndef GRAPHICS_GFX_H
#include <graphics/gfx.h>
#endif
#ifndef GRAPHICS_RASTPORT_H
#include <graphics/rastport.h>
#endif
#ifndef INTUITION_CLASSUSR_H
#include <intuition/classusr.h>
#endif
#ifndef COMPILER_SPECIFIC_H
#include <clib/compiler-specific.h>
#endif
#ifndef __STDARGS__
#define __STDARGS__
#endif

/* Forward decls only when the full definitions are not already visible —
 * SAS/C warns (W63) on a second "struct Foo;" after a complete struct. */
#ifndef LIBRARIES_MEDIATYPES_H
struct MediaType;
#endif
#ifndef LIBRARIES_MTIMAGE_H
struct MTImage;
#endif
#ifndef LIBRARIES_METADATACLASS_H
struct MTMetadata;
#endif
#ifndef LIBRARIES_MTDECODER_H
struct MTDecoderIface;
#endif

/*****************************************************************************/
/* Interface identifiers and current versions                                */
/*****************************************************************************/

#define MTIID_PICTURE       MAKE_ID('P','I','C','T')
#define MTIID_DECODER       MAKE_ID('D','E','C','O')
#define MTIID_METADATA      MAKE_ID('M','E','T','A')
#define MTIID_ENGINE        MAKE_ID('E','N','G','N')
#define MTIID_SEGMENTS      MAKE_ID('S','E','G','S')
#define MTIID_SOUNDTRACK    MAKE_ID('S','N','D','T')

#define MTIV_PICTURE        1
#define MTIV_DECODER        1
#define MTIV_METADATA       1
#define MTIV_ENGINE         2   /* + Copyright / SourceURL / License */
#define MTIV_SEGMENTS       1
#define MTIV_SOUNDTRACK     1

/*****************************************************************************/
/* Optional DTYP chunk MTIF - static interface table (data, not code)        */
/*                                                                           */
/* Sibling of MIME / MTCA.  Classic datatypes.library skips unknown chunks.  */
/*                                                                           */
/*   ULONG  mtif_Version   = MTIF_VERSION_1                                  */
/*   ULONG  mtif_Count                                                       */
/*   repeat mtif_Count:                                                      */
/*       ULONG  mtie_ID        MTIID_*                                       */
/*       UWORD  mtie_Version   MTIV_* the class implements                   */
/*       UWORD  mtie_Flags     MTIEF_*                                       */
/*                                                                           */
/* When present, ListMediaTypesA / MediaTypeHasInterface prefer this list    */
/* over group/MTCA inference.  No plugin is loaded to answer those queries.  */
/*****************************************************************************/

#define ID_MTIF             MAKE_ID('M','T','I','F')
#define MTIF_VERSION_1      1

#define MTIEF_NATIVE        (1L<<0) /* class answers MTM_GETINTERFACE itself */
#define MTIEF_OPTIONAL      (1L<<1) /* may be absent on a given object       */

struct MTIfaceEntry
{
    struct Node     mie_Node;       /* full Node: lives on a struct List      */
    ULONG           mie_ID;
    UWORD           mie_Version;
    UWORD           mie_Flags;
};

/*****************************************************************************/
/* Common interface header                                                   */
/*****************************************************************************/

struct MTInterface
{
    ULONG           mif_ID;         /* MTIID_*                                */
    UWORD           mif_Version;    /* MTIV_* the table implements            */
    UWORD           mif_Size;       /* sizeof the complete table, bytes       */
    CONST_STRPTR    mif_Name;       /* "picture", "decoder", "metadata"       */
    ULONG           mif_Flags;      /* MIFF_*                                 */
    CONST ULONG    *mif_Methods;    /* BOOPSI method IDs the interface rides  */
                                    /* on, 0-terminated (for DoMethod users)  */
};

#define MIFF_NATIVE         (1L<<0) /* supplied by the format class           */
#define MIFF_ADAPTER        (1L<<1) /* synthesised by mediatypes.library      */

/*****************************************************************************/
/* MTIID_PICTURE                                                             */
/*****************************************************************************/

struct MTPictureInfo
{
    ULONG   mpin_Width;
    ULONG   mpin_Height;
    ULONG   mpin_PixFmt;        /* MTPF_*                                     */
    ULONG   mpin_Flags;         /* MTIF_HAS_ALPHA | MTIF_HAS_MASK | ...        */
    ULONG   mpin_ReadyRows;     /* rows decoded so far                        */
    ULONG   mpin_FrameCount;    /* 1 for stills                               */
};

struct MTPictureIface
{
    struct MTInterface mpic_If;

    /*
     * Decode the whole picture into the object's MTImage on the calling
     * task.  Returns MTERROR_OK immediately if already complete.
     * Must run on the task that owns the object (it sends BOOPSI methods).
     */
    LONG (__STDARGS__ *mpic_Decode)(struct MTPictureIface *self, Object *o,
        struct TagItem *tags);

    /*
     * Fill *info.  Decodes first (as mpic_Decode) if the geometry is not yet
     * known, because a source cannot be rewound for a header-only pass.
     */
    LONG (__STDARGS__ *mpic_GetInfo)(struct MTPictureIface *self, Object *o,
        struct MTPictureInfo *info);

    /* ObtainMTImageA / ReleaseMTImage with the reference held by caller.   */
    struct MTImage *(__STDARGS__ *mpic_ObtainImage)(
        struct MTPictureIface *self, Object *o, struct TagItem *tags);
    VOID (__STDARGS__ *mpic_ReleaseImage)(struct MTPictureIface *self,
        struct MTImage *img);

    /*
     * Render (decoding on demand) via DrawMTImageA; src NULL = whole image,
     * dst required.  tags are passed to DrawMTImageA (MTIA_Screen, ...).
     */
    LONG (__STDARGS__ *mpic_Draw)(struct MTPictureIface *self, Object *o,
        struct RastPort *rp, struct Rectangle *src, struct Rectangle *dst,
        struct TagItem *tags);
};

/*****************************************************************************/
/* MTIID_DECODER                                                             */
/*****************************************************************************/

struct MTDecoderAccessIface
{
    struct MTInterface mdac_If;

    /*
     * MTM_OBTAINDECODER with mdi_Source / mdi_Image / mdi_Object bound to
     * the object, ready for the worker-safe mdi_* vectors.  Owning task only.
     */
    struct MTDecoderIface *(__STDARGS__ *mdac_Obtain)(
        struct MTDecoderAccessIface *self, Object *o, struct TagItem *tags);

    /* Closes the session (mdi_Close) and sends MTM_RELEASEDECODER.         */
    VOID (__STDARGS__ *mdac_Release)(struct MTDecoderAccessIface *self,
        Object *o, struct MTDecoderIface *dec);
};

/*****************************************************************************/
/* MTIID_METADATA                                                            */
/*****************************************************************************/

struct MTMetadataIface
{
    struct MTInterface mmif_If;

    struct MTMetadata *(__STDARGS__ *mmif_Get)(struct MTMetadataIface *self,
        Object *o, ULONG id, struct TagItem *tags);
    LONG (__STDARGS__ *mmif_Set)(struct MTMetadataIface *self, Object *o,
        struct MTMetadata *entry, struct TagItem *tags);
    struct List *(__STDARGS__ *mmif_List)(struct MTMetadataIface *self,
        Object *o, struct TagItem *tags);
    VOID (__STDARGS__ *mmif_FreeList)(struct MTMetadataIface *self,
        struct List *list);
    struct MTMetadata *(__STDARGS__ *mmif_GetCoverArt)(
        struct MTMetadataIface *self, Object *o, ULONG index,
        struct TagItem *tags);
};

/*****************************************************************************/
/* MTIID_ENGINE - codec engine identity (never exposes libpng/libjpeg ptrs)  */
/*****************************************************************************/

struct MTEngineInfo
{
    CONST_STRPTR    mengi_Name;       /* "libjpeg", "libpng", "adapter", …  */
    CONST_STRPTR    mengi_Version;    /* engine version string or ""         */
    CONST_STRPTR    mengi_Vendor;     /* optional; may be NULL               */
    ULONG           mengi_Flags;      /* reserved; 0                          */
    /* MTIV_ENGINE >= 2 — attribution (static strings; may be NULL)          */
    CONST_STRPTR    mengi_Copyright;  /* e.g. "Copyright (c) …"               */
    CONST_STRPTR    mengi_SourceURL;  /* upstream project / source URL        */
    CONST_STRPTR    mengi_License;    /* short license name, e.g. "libpng"    */
};

struct MTEngineIface
{
    struct MTInterface meng_If;

    LONG (__STDARGS__ *meng_GetInfo)(struct MTEngineIface *self, Object *o,
        struct MTEngineInfo *info);
};

/*****************************************************************************/
/* MTIID_SOUNDTRACK - PCM data plane for soundtrack.mediatype                */
/*                                                                           */
/* Simple: GetInfo + PreviewStart/Stop (host or plugin drains DecodeFrames   */
/*   to AHI).  Complex: Seek + DecodeFrames into MTPcm / caller buffer for   */
/*   convert, remaster, split, encode.  Clocked mixing stays FastForward.    */
/*****************************************************************************/

#ifndef LIBRARIES_MTPCM_H
struct MTPcm;
#endif

struct MTSoundtrackInfo
{
    ULONG   mtsi_SampleRate;
    UWORD   mtsi_Channels;
    UWORD   mtsi_Bits;          /* 16 for MTPCM_FMT_S16 */
    ULONG   mtsi_DurationMs;
    ULONG   mtsi_Bitrate;       /* kbps when known; else 0 */
    ULONG   mtsi_Flags;         /* SOUNDTRACKF_* / plugin bits */
    ULONG   mtsi_Format;        /* MTPCM_FMT_* */
};

struct MTSoundtrackIface
{
    struct MTInterface mts_If;

    /* Open/prepare decoder on the object's owning task. */
    LONG (__STDARGS__ *mts_Open)(struct MTSoundtrackIface *self, Object *o,
        struct TagItem *tags);

    LONG (__STDARGS__ *mts_GetInfo)(struct MTSoundtrackIface *self, Object *o,
        struct MTSoundtrackInfo *info);

    LONG (__STDARGS__ *mts_Seek)(struct MTSoundtrackIface *self, Object *o,
        ULONG ms);

    /*
     * Decode up to max_frames into interleaved S16 at *pcm (must have
     * Capacity >= Frames+max_frames, or Capacity frames from offset 0 if
     * Frames is reset).  On return *got_frames is frames written this call.
     * Returns MTERROR_OK, MTERROR_NOT_ENOUGH_DATA (EOF → MTPCMF_EOF), or error.
     */
    LONG (__STDARGS__ *mts_DecodeFrames)(struct MTSoundtrackIface *self,
        Object *o, struct MTPcm *pcm, ULONG max_frames, ULONG *got_frames);

    /* Allocate / release an MTPcm sized for tags (MTPA_Capacity, …). */
    struct MTPcm *(__STDARGS__ *mts_ObtainPcm)(struct MTSoundtrackIface *self,
        Object *o, struct TagItem *tags);
    VOID (__STDARGS__ *mts_ReleasePcm)(struct MTSoundtrackIface *self,
        struct MTPcm *pcm);

    /*
     * Simple preview: seek 0, set PLAYING.  Host (or later plugin AHI task)
     * pulls mts_DecodeFrames.  Not a FastForward transport graph.
     */
    LONG (__STDARGS__ *mts_PreviewStart)(struct MTSoundtrackIface *self,
        Object *o, struct TagItem *tags);
    LONG (__STDARGS__ *mts_PreviewStop)(struct MTSoundtrackIface *self,
        Object *o);
};

/* Alias used in domains.md */
#define MTAudioIface        MTSoundtrackIface
#define MTIID_AUDIO         MTIID_SOUNDTRACK

/*****************************************************************************/
/* MTIID_SEGMENTS - named chunks / markers (PNG chunks, JPEG APPn, …)        */
/*****************************************************************************/

struct MTSegment
{
    struct Node     msg_Node;       /* ln_Name = four-char type or label     */
    ULONG           msg_Type;       /* MAKE_ID('e','X','I','f') etc, or 0    */
    ULONG           msg_Index;      /* nth occurrence of this type           */
    ULONG           msg_Length;     /* payload bytes                         */
    APTR            msg_Data;       /* optional copy; NULL until Read        */
    ULONG           msg_Flags;      /* MTSGF_*                               */
};

#define MTSGF_LOADED        (1L<<0)
#define MTSGF_READONLY      (1L<<1)

struct MTSegmentsIface
{
    struct MTInterface mseg_If;

    /* Snapshot of segment headers (msg_Data usually NULL). */
    struct List *(__STDARGS__ *mseg_List)(struct MTSegmentsIface *self,
        Object *o, struct TagItem *tags);
    VOID (__STDARGS__ *mseg_FreeList)(struct MTSegmentsIface *self,
        struct List *list);

    /*
     * Load payload for type+index into *seg (caller supplies MTSegment or
     * NULL to allocate).  tags reserved.
     */
    LONG (__STDARGS__ *mseg_Read)(struct MTSegmentsIface *self, Object *o,
        ULONG type, ULONG index, struct MTSegment **seg, struct TagItem *tags);

    /* Optional; NULL vector or MTERROR_UNSUPPORTED if the class is decode-only. */
    LONG (__STDARGS__ *mseg_Write)(struct MTSegmentsIface *self, Object *o,
        struct MTSegment *seg, struct TagItem *tags);
};

/*****************************************************************************/
/* MTM_GETINTERFACE - BOOPSI side of GetMTInterfaceA()                       */
/*****************************************************************************/

#ifndef MTM_GETINTERFACE
#define MTM_GETINTERFACE    (0x800+0x40)
#endif

struct mtGetInterface
{
    ULONG                   MethodID;       /* MTM_GETINTERFACE               */
    ULONG                   mtgi_ID;        /* MTIID_*                        */
    ULONG                   mtgi_Version;   /* minimum acceptable version     */
    struct TagItem         *mtgi_Attrs;
    struct MTInterface    **mtgi_Storage;   /* result; also the return value  */
};

/*****************************************************************************/
/* GetMTInterfaceA() tags                                                    */
/*****************************************************************************/

#define MTIT_Dummy          (TAG_USER+0x2600)
#define MTIT_Version        (MTIT_Dummy+1)  /* ULONG min version, default 1  */
#define MTIT_NativeOnly     (MTIT_Dummy+2)  /* BOOL reject library adapters  */

/*****************************************************************************/
/* ListMediaTypesA() - filters are ANDed; all optional                       */
/*****************************************************************************/

#define MTLT_Dummy          (TAG_USER+0x2700)
#define MTLT_Interface      (MTLT_Dummy+1)  /* ULONG MTIID_* (repeatable)    */
#define MTLT_InterfaceMask  (MTLT_Dummy+2)  /* ULONG MTI_* bits, all needed  */
#define MTLT_GroupID        (MTLT_Dummy+3)  /* ULONG GID_*                    */
#define MTLT_Method         (MTLT_Dummy+4)  /* ULONG MTM_* in MTCA (repeat.) */
#define MTLT_MIME           (MTLT_Dummy+5)  /* STRPTR: type has this alias,  */
                                            /* or with MTLT_Method MTM_WRITE */
                                            /* can write this format         */

struct MTTypeNode
{
    struct Node         mtyn_Node;          /* ln_Name = base name            */
    struct MediaType   *mtyn_MediaType;     /* retained until FreeMediaTypeList */
    ULONG               mtyn_GroupID;       /* GID_*                          */
    ULONG               mtyn_Interfaces;    /* MTI_* bits (MTA_SupportedInterfaces) */
    STRPTR              mtyn_MIME;          /* primary MIME alias or NULL     */
};

#endif /* LIBRARIES_MTINTERFACE_H */
