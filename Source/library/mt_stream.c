/*
 * mt_stream.c - Compatibility PushMTData / Flush / Abort (V51).
 *
 * PushMTData copies into a pooled MTBuffer then PushMTBuffer — prefer
 * PushMTBuffer for zero-copy. Routes through the object's MTSource.
 */

#include <exec/types.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <string.h>

#include <libraries/mediatypesclass.h>
#include <mediatypes/mt_internal.h>

LONG
MTStreamPushData(struct MediaTypesLib *mtl, Object *o, APTR data, ULONG len, ULONG flags)
{
    struct MTObjectData *mod;
    struct MTBuffer *buf;
    struct TagItem tags[4];
    LONG rc;
    ULONG pflags;

    if (mtl == NULL || o == NULL || mtl->mtl_MTClass == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (data == NULL || len == 0) {
        if (flags & MTPF_EOF) {
            return MTStreamFlushData(mtl, o);
        }
        return MTERROR_PARAM_INVALID;
    }

    mod = INST_DATA(mtl->mtl_MTClass, o);
    if (mod->mto_Source == NULL) {
        struct TagItem st[2];

        st[0].ti_Tag = MTSA_Stream;
        st[0].ti_Data = TRUE;
        st[1].ti_Tag = TAG_DONE;
        mod->mto_Source = MTCreateSourceA(mtl, st);
        if (mod->mto_Source == NULL) {
            return MTERROR_NO_MEMORY;
        }
    }

    tags[0].ti_Tag = MTBA_Length;
    tags[0].ti_Data = len;
    tags[1].ti_Tag = MTBA_Writable;
    tags[1].ti_Data = FALSE;
    tags[2].ti_Tag = TAG_DONE;
    buf = MTCreateBufferA(mtl, tags);
    if (buf == NULL) {
        return MTERROR_NO_MEMORY;
    }
    CopyMem(data, buf->mtb_Data, len);

    pflags = 0;
    if (flags & MTPF_EOF) {
        pflags |= MTPF_EOF;
    }
    if (flags & MTPF_ABORT) {
        pflags |= MTPF_ABORT;
    }

    rc = MTPushBuffer(mtl, mod->mto_Source, buf, pflags);
    MTReleaseBuffer(mtl, buf); /* Push retained its own ref */
    return rc;
}

LONG
MTStreamFlushData(struct MediaTypesLib *mtl, Object *o)
{
    struct MTObjectData *mod;

    if (mtl == NULL || o == NULL || mtl->mtl_MTClass == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    mod = INST_DATA(mtl->mtl_MTClass, o);
    if (mod->mto_Source == NULL) {
        return MTERROR_OK;
    }
    ObtainSemaphore(&mod->mto_Source->mts_Lock);
    mod->mto_Source->mts_Flags |= MTSF_EOF;
    ReleaseSemaphore(&mod->mto_Source->mts_Lock);
    if (mod->mto_Source->mts_SignalTask != NULL &&
        mod->mto_Source->mts_SignalMask != 0) {
        Signal(mod->mto_Source->mts_SignalTask, mod->mto_Source->mts_SignalMask);
    }
    return MTERROR_OK;
}

LONG
MTStreamAbortLoad(struct MediaTypesLib *mtl, Object *o)
{
    struct MTObjectData *mod;

    if (mtl == NULL || o == NULL || mtl->mtl_MTClass == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    mod = INST_DATA(mtl->mtl_MTClass, o);
    if (mod->mto_Source != NULL) {
        ObtainSemaphore(&mod->mto_Source->mts_Lock);
        mod->mto_Source->mts_Flags |= MTSF_ABORT;
        ReleaseSemaphore(&mod->mto_Source->mts_Lock);
    }
    return MTERROR_OK;
}
