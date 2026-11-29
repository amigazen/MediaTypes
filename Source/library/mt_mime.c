/*
 * mt_mime.c - MIME type registry and alias lookup.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <mediatypes/mt_amiga.h>
#include <proto/alib.h>
#include <libraries/mediatypes.h>
#include <libraries/capabilityclass.h>
#include <mediatypes/mt_internal.h>

struct MediaType *
MTMimeFind(struct MediaTypesLib *mtl, STRPTR mime)
{
    struct Token *tok;
    struct MimeAlias *ma;
    struct Node *n;

    if (mtl == NULL || mime == NULL) {
        return NULL;
    }
    tok = mtl->mtl_Token;
    if (tok == NULL) {
        return NULL;
    }
    ObtainSemaphoreShared(&tok->t_Lock);
    for (n = tok->t_MimeList.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
        ma = (struct MimeAlias *)n;
        if (ma->ma_Mime != NULL && Stricmp(ma->ma_Mime, mime) == 0) {
            ReleaseSemaphore(&tok->t_Lock);
            return ma->ma_MediaType;
        }
    }
    ReleaseSemaphore(&tok->t_Lock);
    return NULL;
}

LONG
MTMimeAddAlias(struct MediaTypesLib *mtl, struct MediaType *mt, STRPTR mime)
{
    struct Token *tok;
    struct MimeAlias *ma;
    ULONG len;

    if (mtl == NULL || mt == NULL || mime == NULL) {
        return 0;
    }
    tok = mtl->mtl_Token;
    if (tok == NULL) {
        return 0;
    }
    len = MT_StrLen(mime);
    ma = (struct MimeAlias *)AllocMem(sizeof(struct MimeAlias) + len + 1, MEMF_CLEAR);
    if (ma == NULL) {
        return 0;
    }
    ma->ma_Mime = (STRPTR)((UBYTE *)ma + sizeof(struct MimeAlias));
    CopyMem(mime, ma->ma_Mime, len + 1);
    ma->ma_MediaType = mt;
    ObtainSemaphore(&tok->t_Lock);
    AddTail(&tok->t_MimeList, (struct Node *)ma);
    ReleaseSemaphore(&tok->t_Lock);
    return 1;
}

void
MTRegistryInit(struct MediaTypesLib *mtl)
{
    struct Token *tok;

    if (mtl == NULL) {
        return;
    }
    tok = (struct Token *)AllocMem(sizeof(struct Token), MEMF_CLEAR);
    if (tok == NULL) {
        return;
    }
    InitSemaphore(&tok->t_Lock);
    NewList(&tok->t_IFFList);
    NewList(&tok->t_ASCIIList);
    NewList(&tok->t_BinaryList);
    NewList(&tok->t_AuxList);
    NewList(&tok->t_MimeList);
    tok->t_MaxLen = 512;
    mtl->mtl_Token = tok;
}

void
MTRegistryFree(struct MediaTypesLib *mtl)
{
    struct Token *tok;
    struct Node *n;
    struct Node *nn;
    struct MimeAlias *ma;
    struct MediaType *mt;

    if (mtl == NULL) {
        return;
    }
    tok = mtl->mtl_Token;
    if (tok == NULL) {
        return;
    }
    ObtainSemaphore(&tok->t_Lock);
    for (n = tok->t_MimeList.lh_Head; n->ln_Succ != NULL; n = nn) {
        nn = n->ln_Succ;
        ma = (struct MimeAlias *)n;
        Remove(n);
        FreeMem(ma, sizeof(struct MimeAlias) + MT_StrLen(ma->ma_Mime) + 1);
    }
    for (n = tok->t_IFFList.lh_Head; n->ln_Succ != NULL; n = nn) {
        nn = n->ln_Succ;
        mt = (struct MediaType *)n;
        Remove(n);
        MTCapabilityFreeMediaType(mt);
        if (mt->mtn_Length > 0) {
            FreeMem(mt, mt->mtn_Length);
        }
    }
    for (n = tok->t_ASCIIList.lh_Head; n->ln_Succ != NULL; n = nn) {
        nn = n->ln_Succ;
        mt = (struct MediaType *)n;
        Remove(n);
        MTCapabilityFreeMediaType(mt);
        if (mt->mtn_Length > 0) {
            FreeMem(mt, mt->mtn_Length);
        }
    }
    for (n = tok->t_BinaryList.lh_Head; n->ln_Succ != NULL; n = nn) {
        nn = n->ln_Succ;
        mt = (struct MediaType *)n;
        Remove(n);
        MTCapabilityFreeMediaType(mt);
        if (mt->mtn_Length > 0) {
            FreeMem(mt, mt->mtn_Length);
        }
    }
    for (n = tok->t_AuxList.lh_Head; n->ln_Succ != NULL; n = nn) {
        nn = n->ln_Succ;
        mt = (struct MediaType *)n;
        Remove(n);
        MTCapabilityFreeMediaType(mt);
        if (mt->mtn_Length > 0) {
            FreeMem(mt, mt->mtn_Length);
        }
    }
    ReleaseSemaphore(&tok->t_Lock);
    FreeMem(tok, sizeof(struct Token));
    mtl->mtl_Token = NULL;
}
