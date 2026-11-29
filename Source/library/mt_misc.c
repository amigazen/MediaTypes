/*
 * mt_misc.c - LockMediaType, CopyMTMethods, MTFindMethod, SaveMTObject, etc.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/intuition.h>

#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>

struct MediaType *
MTLockMediaType(struct MediaTypesLib *mtl, STRPTR basename)
{
    struct Node *n;
    struct MediaType *mt;
    struct Token *tok;

    if (mtl == NULL || basename == NULL) {
        return NULL;
    }
    tok = mtl->mtl_Token;
    if (tok == NULL) {
        return NULL;
    }
    ObtainSemaphoreShared(&tok->t_Lock);
    for (n = tok->t_IFFList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        mt = (struct MediaType *)n;
        if (mt->mtn_Header != NULL && mt->mtn_Header->mth_BaseName != NULL &&
            Stricmp(mt->mtn_Header->mth_BaseName, basename) == 0) {
            MTRetainMediaType(mtl, mt);
            ReleaseSemaphore(&tok->t_Lock);
            return mt;
        }
    }
    for (n = tok->t_BinaryList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        mt = (struct MediaType *)n;
        if (mt->mtn_Header != NULL && mt->mtn_Header->mth_BaseName != NULL &&
            Stricmp(mt->mtn_Header->mth_BaseName, basename) == 0) {
            MTRetainMediaType(mtl, mt);
            ReleaseSemaphore(&tok->t_Lock);
            return mt;
        }
    }
    for (n = tok->t_ASCIIList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        mt = (struct MediaType *)n;
        if (mt->mtn_Header != NULL && mt->mtn_Header->mth_BaseName != NULL &&
            Stricmp(mt->mtn_Header->mth_BaseName, basename) == 0) {
            MTRetainMediaType(mtl, mt);
            ReleaseSemaphore(&tok->t_Lock);
            return mt;
        }
    }
    ReleaseSemaphore(&tok->t_Lock);
    return NULL;
}

void
MTUnlockMediaType(struct MediaTypesLib *mtl, struct MediaType *mt)
{
    MTReleaseMediaType(mtl, mt);
}

ULONG *
MTCopyMethods(ULONG *methods, ULONG *inc, ULONG *exc)
{
    ULONG count;
    ULONG i;
    ULONG j;
    ULONG *out;
    ULONG mid;

    count = 0;
    if (methods != NULL) {
        for (i = 0; methods[i] != 0 && methods[i] != ~0UL; i++) {
            count++;
        }
    }
    if (inc != NULL) {
        for (j = 0; inc[j] != 0; j++) {
            count++;
        }
    }
    out = (ULONG *)AllocVec((count + 2) * sizeof(ULONG), MEMF_CLEAR);
    if (out == NULL) {
        return NULL;
    }
    i = 0;
    if (methods != NULL) {
        for (j = 0; methods[j] != 0 && methods[j] != ~0UL; j++) {
            mid = methods[j];
            if (exc != NULL && MTFindMethod(exc, mid)) {
                continue;
            }
            out[i++] = mid;
        }
    }
    if (inc != NULL) {
        for (j = 0; inc[j] != 0; j++) {
            out[i++] = inc[j];
        }
    }
    out[i] = ~0UL;
    return out;
}

struct MTMethod *
MTCopyTriggerMethods(struct MTMethod *m, struct MTMethod *inc, struct MTMethod *exc)
{
    (void)m;
    (void)inc;
    (void)exc;
    return NULL;
}

void
MTFreeMethods(APTR m)
{
    if (m != NULL) {
        FreeVec(m);
    }
}

ULONG *
MTFindMethod(ULONG *m, ULONG id)
{
    ULONG i;

    if (m == NULL) {
        return 0;
    }
    for (i = 0; m[i] != 0 && m[i] != ~0UL; i++) {
        if (m[i] == id) {
            return &m[i];
        }
    }
    return 0;
}

struct MTMethod *
MTFindTriggerMethod(struct MTMethod *m, STRPTR command, ULONG id)
{
    ULONG i;

    if (m == NULL) {
        return NULL;
    }
    for (i = 0; m[i].mtm_Method != 0; i++) {
        if (id != ~0UL && m[i].mtm_Method == id) {
            return &m[i];
        }
        if (command != NULL && m[i].mtm_Command != NULL &&
            Stricmp(m[i].mtm_Command, command) == 0) {
            return &m[i];
        }
    }
    return NULL;
}

ULONG
MTGetTriggerMethodDataFlags(struct MTMethod *m)
{
    (void)m;
    return 0;
}

ULONG *
MTGetMethods(Object *o)
{
    ULONG *m;

    m = NULL;
    if (o != NULL) {
        GetAttr(MTA_Methods, o, (ULONG *)&m);
    }
    return m;
}

struct MTMethods *
MTGetTriggerMethods(Object *o)
{
    struct MTMethods *m;

    m = NULL;
    if (o != NULL) {
        GetAttr(MTA_TriggerMethods, o, (ULONG *)&m);
    }
    return m;
}

struct ToolNode *
MTFindToolNodeA(struct MediaTypesLib *mtl, struct List *toollist, struct TagItem *attrs)
{
    (void)mtl;
    (void)toollist;
    (void)attrs;
    return NULL;
}

ULONG
MTLaunchToolA(struct MediaTypesLib *mtl, struct Tool *tool, STRPTR project, struct TagItem *attrs)
{
    (void)mtl;
    (void)tool;
    (void)project;
    (void)attrs;
    return 0;
}

ULONG
MTSaveObjectA(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, STRPTR file, ULONG mode, BOOL saveicon, struct TagItem *attrs)
{
    BPTR fh;
    ULONG rc;
    struct mtWrite msg;

    (void)saveicon;
    if (file == NULL) {
        return 0;
    }
    fh = Open(file, MODE_NEWFILE);
    if (fh == 0) {
        return 0;
    }
    msg.MethodID = MTM_WRITE;
    msg.mtw_GInfo = NULL;
    msg.mtw_FileHandle = fh;
    msg.mtw_Mode = mode;
    msg.mtw_AttrList = attrs;
    rc = MTDoMethodA(mtl, o, w, r, (Msg)&msg);
    Close(fh);
    if (rc == 0) {
        DeleteFile(file);
    }
    return rc;
}

Object *
MTWrapDTObject(struct MediaTypesLib *mtl, Object *dtobj, struct TagItem *attrs)
{
    struct TagItem list[4];

    (void)attrs;
    if (mtl == NULL || dtobj == NULL) {
        return NULL;
    }
    list[0].ti_Tag = MTA_LegacyDTObject;
    list[0].ti_Data = (ULONG)dtobj;
    list[1].ti_Tag = TAG_END;
    return NewObjectA(mtl->mtl_LegacyWrapClass, NULL, list);
}
