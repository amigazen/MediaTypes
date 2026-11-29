/*
 * mtdecoder.h - Data-plane decoder interface (V51).
 *
 * Obtained via MTM_OBTAINDECODER. Workers call these vectors directly —
 * never DoMethod on the BOOPSI object from a worker task.
 */

#ifndef LIBRARIES_MTDECODER_H
#define LIBRARIES_MTDECODER_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef GRAPHICS_GFX_H
#include <graphics/gfx.h>
#endif
#ifndef UTILITY_HOOKS_H
#include <utility/hooks.h>
#endif
#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif
#ifndef LIBRARIES_MTSOURCE_H
#include <libraries/mtsource.h>
#endif
#ifndef LIBRARIES_MTIMAGE_H
#include <libraries/mtimage.h>
#endif
#ifndef CLIB_COMPILER_SPECIFIC_H
#include <clib/compiler-specific.h>
#endif

#define MTDI_VERSION        1

#define MDRF_PROGRESSIVE    (1L<<0)
#define MDRF_INDEX_ONLY     (1L<<1)
#define MDRF_WANT_MASK      (1L<<2)

struct MTDecodeRequest
{
    struct Rectangle *mdr_Region;
    UWORD             mdr_OutWidth;
    UWORD             mdr_OutHeight;
    ULONG             mdr_Flags;
    struct Hook      *mdr_RowHook;
    APTR              mdr_Sink;       /* usually MTImage * */
};

/* mer_Flags */
#define MERF_FILEHANDLE     (1L<<0)   /* mer_Sink is a DOS BPTR file handle */

struct MTEncodeRequest
{
    ULONG             mer_Flags;
    APTR              mer_Sink;       /* BPTR when MERF_FILEHANDLE */
    struct TagItem   *mer_AttrList;   /* MTJPEG_Quality / MTPNG_ZLevel / … */
};

struct MTDecoderIface
{
    ULONG               mdi_Version;
    APTR                mdi_Session;
    struct MTSource    *mdi_Source;
    struct MTImage     *mdi_Image;
    APTR                mdi_Object;   /* BOOPSI Object *; APTR avoids classusr.h */

    /* Stack args: codecs are PARMS=REG modules; workers must call stdargs. */
    LONG (__STDARGS__ *mdi_Header)(APTR session);
    LONG (__STDARGS__ *mdi_Decode)(APTR session, struct MTDecodeRequest *req);
    LONG (__STDARGS__ *mdi_Encode)(APTR session, struct MTEncodeRequest *req);
    LONG (__STDARGS__ *mdi_Metadata)(APTR session, ULONG flags);
    VOID (__STDARGS__ *mdi_Abort)(APTR session);
    VOID (__STDARGS__ *mdi_Close)(APTR session);
};

/* Method messages for MTM_OBTAINDECODER / RELEASEDECODER */
struct mtObtainDecoder
{
    ULONG                   MethodID;
    struct TagItem         *mtod_AttrList;
    struct MTDecoderIface **mtod_Storage;
};

struct mtReleaseDecoder
{
    ULONG                   MethodID;
    struct MTDecoderIface  *mtrd_Iface;
};

#endif /* LIBRARIES_MTDECODER_H */
