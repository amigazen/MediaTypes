/*
 * mt_anim.c - multi-frame picture autoplay (shared Pulse from host ticks).
 *
 * Host calls PulseMTAnimations(nowMs) once per IntuiTick. Library advances
 * at most one frame per registered object per pulse.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/lists.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <intuition/classusr.h>
#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/mtimage.h>
#include <mediatypes/mt_internal.h>

struct MTAnimNode
{
    struct MinNode  an_Node;
    Object         *an_Object;
};

static struct SignalSemaphore g_animLock;
static struct MinList g_animList;
static LONG g_animInited = FALSE;

static void
mt_anim_ensure(void)
{
    if (g_animInited) {
        return;
    }
    InitSemaphore(&g_animLock);
    NewList((struct List *)&g_animList);
    g_animInited = TRUE;
}

VOID
MTRegisterAnimation(struct MediaTypesLib *mtl, Object *o)
{
    struct MTAnimNode *n;
    struct MTAnimNode *scan;
    struct MTObjectData *mod;
    struct MTImage *img;

    (void)mtl;
    if (o == NULL) {
        return;
    }
    mt_anim_ensure();
    ObtainSemaphore(&g_animLock);
    for (scan = (struct MTAnimNode *)g_animList.mlh_Head;
         scan->an_Node.mln_Succ != NULL;
         scan = (struct MTAnimNode *)scan->an_Node.mln_Succ) {
        if (scan->an_Object == o) {
            ReleaseSemaphore(&g_animLock);
            return;
        }
    }
    n = (struct MTAnimNode *)AllocMem(sizeof(*n), MEMF_PUBLIC | MEMF_CLEAR);
    if (n == NULL) {
        ReleaseSemaphore(&g_animLock);
        return;
    }
    n->an_Object = o;
    AddTail((struct List *)&g_animList, (struct Node *)n);

    if (mtl != NULL && mtl->mtl_MTClass != NULL) {
        mod = INST_DATA(mtl->mtl_MTClass, o);
        img = mod->mto_Image;
        if (img != NULL) {
            ObtainSemaphore(&img->mti_Lock);
            if (img->mti_PlayMode == MTPLAY_OFF) {
                img->mti_PlayMode = MTPLAY_LOOP;
            }
            if (img->mti_FrameDelay < 1) {
                img->mti_FrameDelay = 10;
            }
            img->mti_NextDueMs = 0;
            if (img->mti_PlayMode == MTPLAY_ONCE) {
                img->mti_LoopsLeft = 1;
            } else if (img->mti_LoopCount == 0) {
                img->mti_LoopsLeft = 0xFFFFFFFFUL;
            } else {
                img->mti_LoopsLeft = img->mti_LoopCount;
            }
            ReleaseSemaphore(&img->mti_Lock);
        }
    }
    ReleaseSemaphore(&g_animLock);
}

VOID
MTUnregisterAnimation(struct MediaTypesLib *mtl, Object *o)
{
    struct MTAnimNode *scan;
    struct MTAnimNode *next;

    (void)mtl;
    if (o == NULL || !g_animInited) {
        return;
    }
    ObtainSemaphore(&g_animLock);
    for (scan = (struct MTAnimNode *)g_animList.mlh_Head;
         scan->an_Node.mln_Succ != NULL;
         scan = next) {
        next = (struct MTAnimNode *)scan->an_Node.mln_Succ;
        if (scan->an_Object == o) {
            Remove((struct Node *)scan);
            FreeMem(scan, sizeof(*scan));
            break;
        }
    }
    ReleaseSemaphore(&g_animLock);
}

LONG
MTGotoFrame(struct MediaTypesLib *mtl, Object *o, ULONG frame)
{
    struct mtGotoFrame msg;
    struct MTObjectData *mod;
    struct MTImage *img;
    LONG handled;

    if (mtl == NULL || o == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    msg.MethodID = MTM_GOTO_FRAME;
    msg.mtgf_Frame = frame;
    handled = (LONG)DoMethodA(o, (Msg)&msg);
    if (handled != 0) {
        if (mtl->mtl_MTClass != NULL) {
            mod = INST_DATA(mtl->mtl_MTClass, o);
            img = mod->mto_Image;
            if (img != NULL) {
                ObtainSemaphore(&img->mti_Lock);
                img->mti_CurrentFrame = frame;
                img->mti_AnimGeneration++;
                ReleaseSemaphore(&img->mti_Lock);
            }
        }
        return MTERROR_OK;
    }
    return MTERROR_NOT_AVAILABLE;
}

ULONG
MTPulseAnimations(struct MediaTypesLib *mtl, ULONG nowMs)
{
    struct MTAnimNode *scan;
    struct MTAnimNode *next;
    struct MTObjectData *mod;
    struct MTImage *img;
    ULONG advanced;
    ULONG nextf;
    ULONG delay;
    LONG rc;
    LONG remove;

    advanced = 0;
    if (mtl == NULL || !g_animInited) {
        return 0;
    }
    ObtainSemaphore(&g_animLock);
    for (scan = (struct MTAnimNode *)g_animList.mlh_Head;
         scan->an_Node.mln_Succ != NULL;
         scan = next) {
        next = (struct MTAnimNode *)scan->an_Node.mln_Succ;
        remove = FALSE;
        if (scan->an_Object == NULL || mtl->mtl_MTClass == NULL) {
            continue;
        }
        mod = INST_DATA(mtl->mtl_MTClass, scan->an_Object);
        img = mod->mto_Image;
        if (img == NULL) {
            continue;
        }
        ObtainSemaphore(&img->mti_Lock);
        if (img->mti_PlayMode == MTPLAY_OFF || img->mti_FrameCount < 2) {
            ReleaseSemaphore(&img->mti_Lock);
            continue;
        }
        if (img->mti_NextDueMs != 0 && nowMs < img->mti_NextDueMs) {
            ReleaseSemaphore(&img->mti_Lock);
            continue;
        }
        nextf = img->mti_CurrentFrame + 1;
        if (nextf >= img->mti_FrameCount) {
            if (img->mti_PlayMode == MTPLAY_ONCE) {
                img->mti_PlayMode = MTPLAY_OFF;
                ReleaseSemaphore(&img->mti_Lock);
                remove = TRUE;
            } else if (img->mti_LoopsLeft != 0xFFFFFFFFUL &&
                img->mti_LoopsLeft <= 1) {
                img->mti_PlayMode = MTPLAY_OFF;
                ReleaseSemaphore(&img->mti_Lock);
                remove = TRUE;
            } else {
                if (img->mti_LoopsLeft != 0xFFFFFFFFUL) {
                    img->mti_LoopsLeft--;
                }
                nextf = 0;
                ReleaseSemaphore(&img->mti_Lock);
            }
        } else {
            ReleaseSemaphore(&img->mti_Lock);
        }
        if (remove) {
            Remove((struct Node *)scan);
            FreeMem(scan, sizeof(*scan));
            continue;
        }

        rc = MTGotoFrame(mtl, scan->an_Object, nextf);
        if (rc == MTERROR_OK) {
            advanced++;
            ObtainSemaphore(&img->mti_Lock);
            delay = img->mti_FrameDelay;
            if (delay < 1) {
                delay = 10;
            }
            img->mti_NextDueMs = nowMs + delay * 10UL;
            ReleaseSemaphore(&img->mti_Lock);
        }
    }
    ReleaseSemaphore(&g_animLock);
    return advanced;
}
