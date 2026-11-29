/*
 * mt_object.c - NewMTObjectA, DisposeMTObject, window integration, attrs (V51).
 *
 * Native plugins: OpenLibrary LIBS:MediaTypes/<base>.mediatype, then call
 * LVO -30 ObtainEngine (datatype-class convention). Keep the library open
 * for the object lifetime.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/mtimage.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#define G(o) ((struct Gadget *)(o))

/*
 * Call LVO -30 ObtainEngine on a .mediatype library. A6 must be the
 * class library base (datatype convention). Same entry-pointer math as
 * AWEBLIBENTRY(base, 0). Uses NDK __ASM__/__REG__ macros.
 */
static Class * __ASM__
mt_call_obtain_engine(__REG__(a6, struct Library *base))
{
    Class *(*fn)(void);

    fn = (Class *(*)(void))((ULONG)base - 30UL);
    return (*fn)();
}

static struct Library *
mt_open_mediatype_class(STRPTR basename)
{
    UBYTE buf[128];

    Strncpy(buf, "MediaTypes/", sizeof(buf));
    Strncat(buf, basename, sizeof(buf));
    Strncat(buf, ".mediatype", sizeof(buf));
    return OpenLibrary(buf, 0);
}

static Class *
mt_plugin_class_from_lib(struct Library *lib)
{
    if (lib == NULL) {
        return NULL;
    }
    return mt_call_obtain_engine(lib);
}

Object *
MTNewObjectA(struct MediaTypesLib *mtl, APTR name, struct TagItem *attrs)
{
    struct MediaType *mtn;
    struct Library *mtc;
    Class *cl;
    Object *o;
    APTR handle;
    ULONG stype;
    ULONG groupid;
    STRPTR libname;
    BPTR lock;
    struct TagItem list[8];
    struct MTObjectData *mod;
    struct MTSource *src;
    LONG metadata_only;

    o = NULL;
    mtc = NULL;
    cl = NULL;
    src = NULL;
    metadata_only = FALSE;

    if (mtl == NULL) {
        return NULL;
    }

    stype = (ULONG)GetTagData(MTA_SourceType, MTST_FILE, attrs);
    mtn = (struct MediaType *)GetTagData(MTA_MediaType, NULL, attrs);
    handle = (APTR)GetTagData(MTA_Handle, NULL, attrs);
    groupid = GetTagData(MTA_GroupID, 0UL, attrs);
    metadata_only = (LONG)GetTagData(MTA_MetadataOnly, FALSE, attrs);

    if (mtn == NULL) {
        if (handle != NULL) {
            mtn = MTObtainMediaTypeA(mtl, stype, handle, attrs);
        } else if (stype == MTST_FILE && name != NULL) {
            lock = Lock((STRPTR)name, ACCESS_READ);
            if (lock != 0) {
                mtn = MTObtainMediaTypeA(mtl, stype, (APTR)lock, attrs);
                if (mtn != NULL) {
                    if (groupid != 0 && mtn->mtn_Header != NULL &&
                        mtn->mtn_Header->mth_GroupID != groupid) {
                        MTReleaseMediaType(mtl, mtn);
                        SetIoErr(ERROR_OBJECT_WRONG_TYPE);
                        mtn = NULL;
                        UnLock(lock);
                    } else {
                        handle = (APTR)lock;
                    }
                } else {
                    UnLock(lock);
                }
            }
        } else if (stype == MTST_STREAM || stype == MTST_HOOK ||
                   stype == MTST_MEMORY || stype == MTST_MTBUFFER) {
            STRPTR mime;
            APTR addr;
            ULONG sz;

            /* Resolve class via MIME or by sniffing the memory bytes. */
            mime = (STRPTR)GetTagData(MTA_MIMEType, NULL, attrs);
            if (mime != NULL) {
                mtn = MTMimeFind(mtl, mime);
                if (mtn != NULL) {
                    MTRetainMediaType(mtl, mtn);
                }
            }
            if (mtn == NULL && stype == MTST_MEMORY) {
                addr = (APTR)GetTagData(MTA_SourceAddress, NULL, attrs);
                sz = GetTagData(MTA_SourceSize, 0UL, attrs);
                if (addr != NULL && sz > 0) {
                    mtn = MTSniffFromBuffer(mtl, addr, sz, attrs);
                    if (mtn != NULL) {
                        MTRetainMediaType(mtl, mtn);
                    }
                }
            }
        }
    }

    libname = NULL;
    if (mtn != NULL && mtn->mtn_Header != NULL) {
        libname = mtn->mtn_Header->mth_BaseName;
    }

    if (libname != NULL) {
        mtc = mt_open_mediatype_class(libname);
        cl = mt_plugin_class_from_lib(mtc);
        if (cl == NULL) {
            if (mtc != NULL) {
                CloseLibrary(mtc);
                mtc = NULL;
            }
            /*
             * Picture group with no native .mediatype: open pictdt so
             * picture.datatype pixels land in MTImage (MediaView / draw).
             */
            if (mtn->mtn_Header != NULL &&
                mtn->mtn_Header->mth_GroupID == GID_PICTURE) {
                mtc = mt_open_mediatype_class("pictdt");
                cl = mt_plugin_class_from_lib(mtc);
            }
            if (cl == NULL) {
                if (mtc != NULL) {
                    CloseLibrary(mtc);
                    mtc = NULL;
                }
                /* Opaque datatypes wrap (no MTImage publish). */
                o = MTLegacyWrapCreate(mtl, mtn, name, attrs, handle, stype);
                if (o != NULL) {
                    return o;
                }
                /* Last resort: base mediatypesclass. */
                cl = MTObtainEngine(mtl);
            }
        }
    } else {
        cl = MTObtainEngine(mtl);
    }

    if (cl == NULL) {
        if (mtn != NULL) {
            MTReleaseMediaType(mtl, mtn);
        }
        if (mtc != NULL) {
            CloseLibrary(mtc);
        }
        SetIoErr(MTERROR_UNKNOWN_MEDIATYPE);
        return NULL;
    }

    list[0].ti_Tag = MTA_Name;
    list[0].ti_Data = (ULONG)name;
    list[1].ti_Tag = MTA_MediaType;
    list[1].ti_Data = (ULONG)mtn;
    list[2].ti_Tag = MTA_Handle;
    list[2].ti_Data = (ULONG)handle;
    list[3].ti_Tag = MTA_SourceType;
    list[3].ti_Data = stype;
    list[4].ti_Tag = TAG_MORE;
    list[4].ti_Data = (ULONG)attrs;

    /*
     * NewObjectA → png/picture/mediatypesclass OM_NEW chain. Dispatchers
     * must use A0/A2/A1 (__asm/__saveds); wrong convention hangs here.
     */
    o = NewObjectA(cl, NULL, list);
    if (o == NULL) {
        if (mtn != NULL) {
            MTReleaseMediaType(mtl, mtn);
        }
        if (mtc != NULL) {
            CloseLibrary(mtc);
        }
        return NULL;
    }

    /* Attach source + bookkeeping on the root instance data. */
    if (mtl->mtl_MTClass != NULL) {
        mod = INST_DATA(mtl->mtl_MTClass, o);
        if (mod != NULL) {
            mod->mto_MediaType = mtn;
            mod->mto_Handle = handle;
            mod->mto_SourceType = stype;
            mod->mto_ClassLib = mtc;
            mtc = NULL; /* owned by object now */
            if (name != NULL) {
                mod->mto_Name = (STRPTR)name;
            }
            if (metadata_only) {
                mod->mto_Flags |= MMOF_METADATA_ONLY;
            }

            /* Build an MTSource for file/memory/stream feeds. */
            if (stype == MTST_STREAM) {
                struct TagItem st[3];

                st[0].ti_Tag = MTSA_Stream;
                st[0].ti_Data = TRUE;
                st[1].ti_Tag = TAG_DONE;
                src = MTCreateSourceA(mtl, st);
            } else if (stype == MTST_MEMORY) {
                struct TagItem st[4];
                APTR addr;
                ULONG sz;

                addr = (APTR)GetTagData(MTA_SourceAddress, NULL, attrs);
                sz = GetTagData(MTA_SourceSize, 0UL, attrs);
                st[0].ti_Tag = MTSA_Memory;
                st[0].ti_Data = (ULONG)addr;
                st[1].ti_Tag = MTSA_Length;
                st[1].ti_Data = sz;
                st[2].ti_Tag = TAG_DONE;
                src = MTCreateSourceA(mtl, st);
            } else if (stype == MTST_FILE && handle != NULL) {
                struct TagItem st[3];

                st[0].ti_Tag = MTSA_FileLock;
                st[0].ti_Data = (ULONG)handle;
                st[1].ti_Tag = TAG_DONE;
                src = MTCreateSourceA(mtl, st);
            }
            mod->mto_Source = src;
        }
    }

    if (mtc != NULL) {
        /* Opened class lib but object did not take ownership. */
        CloseLibrary(mtc);
    }

    if (IoErr() == ERROR_OBJECT_NOT_FOUND) {
        SetIoErr(MTERROR_COULDNT_OPEN);
    }
    return o;
}

void
MTDisposeObject(struct MediaTypesLib *mtl, Object *o)
{
    struct MTObjectData *mod;
    struct MTSpecialInfo *si;
    struct Library *mtc;

    mtc = NULL;
    if (o == NULL) {
        return;
    }

    /* Drop autoplay before tearing down image/source. */
    MTUnregisterAnimation(mtl, o);

    /*
     * Only wait on SpecialInfo if we installed an MTSpecialInfo. Gadget
     * SpecialInfo is otherwise NULL or unrelated — treating random pointers
     * as MTSpecialInfo caused wild reads/frees on dispose.
     */
    if (mtl != NULL && mtl->mtl_MTClass != NULL) {
        mod = INST_DATA(mtl->mtl_MTClass, o);
        if (mod != NULL && (mod->mto_Flags & MMOF_HAS_SPECIALINFO)) {
            si = (struct MTSpecialInfo *)G(o)->SpecialInfo;
            if (si != NULL) {
                while (si->si_Flags & (MTSIF_PRINTING | MTSIF_LAYOUTPROC)) {
                    Delay(1);
                }
            }
        }
        if (mod != NULL) {
            if (mod->mto_Source != NULL) {
                MTDisposeSource(mtl, mod->mto_Source);
                mod->mto_Source = NULL;
            }
            if (mod->mto_Image != NULL) {
                MTReleaseImage(mtl, mod->mto_Image);
                mod->mto_Image = NULL;
            }
            if (mod->mto_MediaType != NULL) {
                MTReleaseMediaType(mtl, mod->mto_MediaType);
                mod->mto_MediaType = NULL;
            }
            if (mod->mto_Handle != NULL && mod->mto_SourceType == MTST_FILE) {
                UnLock((BPTR)mod->mto_Handle);
                mod->mto_Handle = NULL;
            }
            if (mod->mto_Metadata != NULL) {
                MTAttachedMetadataDispose(mtl, mod->mto_Metadata);
                mod->mto_Metadata = NULL;
            }
            /*
             * DisposeObject still needs the plugin class dispatcher — close
             * the .mediatype library only after the object is gone.
             */
            mtc = mod->mto_ClassLib;
            mod->mto_ClassLib = NULL;
        }
    }

    DisposeObject(o);
    if (mtc != NULL) {
        CloseLibrary(mtc);
    }
}

LONG
MTAddObject(struct MediaTypesLib *mtl, struct Window *win, struct Requester *req,
    Object *o, LONG pos)
{
    (void)mtl;
    return (LONG)AddGList(win, (struct Gadget *)o, pos, 1, req);
}

LONG
MTRemoveObject(struct MediaTypesLib *mtl, struct Window *win, Object *o)
{
    (void)mtl;
    return (LONG)RemoveGList(win, (struct Gadget *)o, 1);
}

ULONG
MTSetAttrsA(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, struct TagItem *tags)
{
    (void)mtl;
    (void)w;
    (void)r;
    return SetAttrsA(o, tags);
}

ULONG
MTGetAttrsA(struct MediaTypesLib *mtl, Object *o, struct TagItem *tags)
{
    struct MTObjectData *mod;
    struct TagItem *tstate;
    struct TagItem *tag;
    ULONG count;

    count = 0;
    if (o == NULL) {
        return 0;
    }

    if (mtl != NULL && mtl->mtl_MTClass != NULL) {
        mod = INST_DATA(mtl->mtl_MTClass, o);
        tstate = tags;
        while ((tag = NextTagItem(&tstate)) != NULL) {
            switch (tag->ti_Tag) {
            case MTA_MediaType:
                *((ULONG *)tag->ti_Data) = (ULONG)mod->mto_MediaType;
                count++;
                break;
            case MTA_SourceType:
                *((ULONG *)tag->ti_Data) = mod->mto_SourceType;
                count++;
                break;
            case MTA_Handle:
                *((ULONG *)tag->ti_Data) = (ULONG)mod->mto_Handle;
                count++;
                break;
            case MTA_MTSource:
                *((ULONG *)tag->ti_Data) = (ULONG)mod->mto_Source;
                count++;
                break;
            case MTA_MTImage:
                *((ULONG *)tag->ti_Data) = (ULONG)mod->mto_Image;
                count++;
                break;
            case MTA_Name:
                *((ULONG *)tag->ti_Data) = (ULONG)mod->mto_Name;
                count++;
                break;
            case MTA_Scalable:
                *((ULONG *)tag->ti_Data) = FALSE;
                if (mod->mto_MediaType != NULL &&
                    (mod->mto_MediaType->mtn_Flags & MTNF_SCALABLE)) {
                    *((ULONG *)tag->ti_Data) = TRUE;
                }
                count++;
                break;
            case MTA_Memory:
            case MTA_MemoryChip:
            case MTA_MemoryFast:
                *((ULONG *)tag->ti_Data) = 0;
                if (mod->mto_Image != NULL) {
                    ObtainSemaphore(&mod->mto_Image->mti_Lock);
                    if (tag->ti_Tag == MTA_Memory) {
                        *((ULONG *)tag->ti_Data) = mod->mto_Image->mti_Memory;
                    } else if (tag->ti_Tag == MTA_MemoryChip) {
                        *((ULONG *)tag->ti_Data) =
                            mod->mto_Image->mti_MemoryChip;
                    } else {
                        *((ULONG *)tag->ti_Data) =
                            mod->mto_Image->mti_MemoryFast;
                    }
                    ReleaseSemaphore(&mod->mto_Image->mti_Lock);
                }
                count++;
                break;
            default:
                break;
            }
        }
    }

    /* Ask the object for attributes we did not handle above. */
    {
        struct TagItem *ts2;
        struct TagItem *tg2;
        ULONG storage;

        ts2 = tags;
        while ((tg2 = NextTagItem(&ts2)) != NULL) {
            if (tg2->ti_Tag == MTA_MediaType || tg2->ti_Tag == MTA_SourceType ||
                tg2->ti_Tag == MTA_Handle || tg2->ti_Tag == MTA_MTSource ||
                tg2->ti_Tag == MTA_MTImage || tg2->ti_Tag == MTA_Name ||
                tg2->ti_Tag == MTA_Scalable || tg2->ti_Tag == MTA_Memory ||
                tg2->ti_Tag == MTA_MemoryChip || tg2->ti_Tag == MTA_MemoryFast) {
                continue;
            }
            if (tg2->ti_Data == 0) {
                continue;
            }
            storage = 0;
            if (GetAttr(tg2->ti_Tag, o, &storage)) {
                *((ULONG *)tg2->ti_Data) = storage;
                count++;
            }
        }
    }
    return count;
}

ULONG
MTDoMethodA(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, Msg msg)
{
    (void)mtl;
    (void)w;
    (void)r;
    if (o == NULL || msg == NULL) {
        return 0;
    }
    return DoMethodA(o, msg);
}

void
MTRefreshObjectA(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, struct TagItem *tags)
{
    (void)mtl;
    (void)tags;
    if (w != NULL && o != NULL) {
        RefreshGList((struct Gadget *)o, w, r, 1);
    }
}

ULONG
MTDrawObjectA(struct MediaTypesLib *mtl, struct RastPort *rp, Object *o,
    LONG x, LONG y, LONG w, LONG h, LONG th, LONG tv, struct TagItem *attrs)
{
    struct MTImage *img;
    struct Rectangle dst;
    LONG rc;

    (void)th;
    (void)tv;
    (void)attrs;
    if (o == NULL || rp == NULL) {
        return 0;
    }
    img = MTObtainImageA(mtl, o, NULL);
    if (img != NULL) {
        dst.MinX = x;
        dst.MinY = y;
        dst.MaxX = x + w - 1;
        dst.MaxY = y + h - 1;
        rc = MTDrawImageA(mtl, rp, img, NULL, &dst, attrs);
        MTReleaseImage(mtl, img);
        return (ULONG)rc;
    }
    return 0;
}

APTR
MTObtainDrawInfoA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs)
{
    (void)attrs;
    return (APTR)MTObtainImageA(mtl, o, NULL);
}

void
MTReleaseDrawInfo(struct MediaTypesLib *mtl, Object *o, APTR handle)
{
    (void)o;
    MTReleaseImage(mtl, (struct MTImage *)handle);
}
