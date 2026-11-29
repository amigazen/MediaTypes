/*
 * mt_layout.c - DoMTAsyncLayout, PrintMTObjectA, draw helpers.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <libraries/mediatypesclass.h>
#include <mediatypes/mt_internal.h>

#define G(o) ((struct Gadget *)(o))

struct AsyncLayout
{
    struct Message        al_Message;
    struct MediaTypesLib *al_MTL;
    Object             *al_Object;
    struct Window      *al_Window;
    struct gpLayout     al_Msg;
    struct GadgetInfo   al_GInfo;
};

#define ALSIZE (sizeof(struct AsyncLayout))

static void AsyncLayoutDaemon(void);

static void
AsyncLayoutDaemon(void)
{
    struct ExecBase *SysBase;
    struct MTSpecialInfo *si;
    struct MediaTypesLib *mtl;
    struct AsyncLayout *al;
    struct Process *proc;

    SysBase = *((struct ExecBase **)4);
    proc = (struct Process *)FindTask(NULL);
    WaitPort(&proc->pr_MsgPort);
    al = (struct AsyncLayout *)GetMsg(&proc->pr_MsgPort);
    mtl = al->al_MTL;
    si = (struct MTSpecialInfo *)G(al->al_Object)->SpecialInfo;
    ObtainSemaphore(&si->si_Lock);
    al->al_Msg.MethodID = MTM_ASYNCLAYOUT;
    do {
        si->si_Flags &= ~MTSIF_NEWSIZE;
        DoMethodA(al->al_Object, (Msg)&al->al_Msg);
    } while (si->si_Flags & MTSIF_NEWSIZE);
    si->si_Flags &= ~(MTSIF_LAYOUT | MTSIF_NEWSIZE | MTSIF_LAYOUTPROC);
    ReleaseSemaphore(&si->si_Lock);
    Forbid();
    FreeVec(al);
    Permit();
}

ULONG
MTDoAsyncLayout(struct MediaTypesLib *mtl, Object *o, struct gpLayout *gpl)
{
    struct MTSpecialInfo *si;
    struct AsyncLayout *al;
    struct Process *proc;
    ULONG retval;

    retval = 0;
    if (o == NULL || gpl == NULL) {
        return 0;
    }
    si = (struct MTSpecialInfo *)G(o)->SpecialInfo;
    if (si == NULL) {
        return 0;
    }
    ObtainSemaphore(&mtl->mtl_Lock[MT_WINDOW_LIST]);
    if (si->si_Flags & MTSIF_LAYOUT) {
        si->si_Flags |= MTSIF_NEWSIZE;
        retval = 1;
    } else {
        si->si_Flags |= MTSIF_LAYOUT | MTSIF_LAYOUTPROC;
        al = (struct AsyncLayout *)AllocVec(ALSIZE, MEMF_CLEAR);
        if (al != NULL) {
            al->al_Message.mn_Node.ln_Type = NT_MESSAGE;
            al->al_Message.mn_Length = ALSIZE;
            al->al_MTL = mtl;
            al->al_Object = o;
            al->al_Window = gpl->gpl_GInfo->gi_Window;
            al->al_Msg = *gpl;
            al->al_GInfo = *(gpl->gpl_GInfo);
            al->al_Msg.gpl_GInfo = &al->al_GInfo;
            proc = CreateNewProcTags(NP_StackSize, 4096L,
                NP_Entry, AsyncLayoutDaemon,
                NP_Priority, 0L,
                NP_Name, "MTAsyncLayout",
                TAG_END);
            if (proc != NULL) {
                PutMsg(&proc->pr_MsgPort, &al->al_Message);
                retval = 1;
            } else {
                FreeVec(al);
            }
        }
    }
    ReleaseSemaphore(&mtl->mtl_Lock[MT_WINDOW_LIST]);
    return retval;
}

ULONG
MTPrintObjectA(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, struct mtPrint *msg)
{
    (void)mtl;
    if (o == NULL || msg == NULL) {
        return 0;
    }
    return DoGadgetMethodA((struct Gadget *)o, w, r, (Msg)msg);
}

LONG
MTStartDragSelect(struct MediaTypesLib *mtl, Object *o, struct Window *w, struct gpInput *gpi)
{
    (void)mtl;
    (void)o;
    (void)w;
    (void)gpi;
    return 0;
}

ULONG
MTDoDomainA(struct MediaTypesLib *mtl, Object *o, struct Window *w,
    struct Requester *r, struct RastPort *rp, ULONG which,
    struct IBox *domain, struct TagItem *attrs)
{
    struct mtDomain msg;

    (void)mtl;
    (void)rp;
    (void)which;
    (void)attrs;
    msg.MethodID = GM_DOMAIN;
    msg.mtd_GInfo = NULL;
    msg.mtd_Domain = domain;
    return DoGadgetMethodA((struct Gadget *)o, w, r, (Msg)&msg);
}
