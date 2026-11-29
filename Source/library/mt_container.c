/*
 * mt_container.c - container.mediatype and substream API.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <libraries/containerclass.h>
#include <libraries/mediatypesclass.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

static Class *ContainerClass = NULL;

static MT_BOOPSI_DISPATCH(container_dispatch);

void
MTContainerClassInit(struct MediaTypesLib *mtl)
{
    Class *cl;

    if (mtl == NULL || ContainerClass != NULL) {
        return;
    }
    cl = MakeClass(CONTAINERMEDIATYPECLASS, MEDIATYPESCLASS, NULL, 0, 0);
    if (cl == NULL) {
        return;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)container_dispatch;
    AddClass(cl);
    ContainerClass = cl;
    mtl->mtl_ContainerClass = cl;
}

static MT_BOOPSI_DISPATCH(container_dispatch)
{
    struct mtGetContainerInfo *gci;

    switch (msg->MethodID) {
        case MTM_GETCONTAINERINFO:
            gci = (struct mtGetContainerInfo *)msg;
            (void)gci;
            return 0;
        default:
            return DoSuperMethodA(cl, obj, msg);
    }
}

LONG
MTGetContainerInfoA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs)
{
    struct mtGetContainerInfo gci;
    ULONG rv;
    ULONG index;

    (void)mtl;
    /*
     * Index comes from MCTA_StreamIndex in attrs (GetAttr-style storage
     * is not used for the index itself — ti_Data is the ULONG value).
     * Default 0 so single-member archives keep working.
     */
    index = GetTagData(MCTA_StreamIndex, 0UL, attrs);
    gci.MethodID = MTM_GETCONTAINERINFO;
    gci.mgci_Attrs = attrs;
    gci.mgci_Index = index;
    rv = DoMethodA(o, (Msg)&gci);
    return (LONG)rv;
}

Object *
MTNewSubstreamObjectA(struct MediaTypesLib *mtl, Object *container, ULONG index,
    struct TagItem *attrs)
{
    struct MediaContainerHandle *mch;
    struct TagItem list[6];
    ULONG n;

    (void)index;
    if (mtl == NULL || container == NULL) {
        return NULL;
    }
    mch = NULL;
    GetAttr(MTA_ContainerHandle, container, (ULONG *)&mch);
    if (mch == NULL) {
        return NULL;
    }
    /*
     * Multiplex containers publish MCHF_ELEMENTARY: demux clocks belong
     * to FastForward.  Do not invent a fake codec object.
     * MCHF_EXTERNAL playlists need Resource resolution (also deferred).
     * Byte-window archives will use MTST_SUBSTREAM + ParentSource later.
     */
    if (mch->mch_Flags & (MCHF_ELEMENTARY | MCHF_EXTERNAL)) {
        return NULL;
    }
    if (!(mch->mch_Flags & MCHF_BYTE_WINDOW) &&
        !(mch->mch_Flags & MCHF_FILTER_FEED)) {
        /* Unknown kind — refuse rather than sniff garbage. */
        return NULL;
    }
    n = 0;
    list[n].ti_Tag = MTA_SourceType;
    list[n].ti_Data = MTST_SUBSTREAM;
    n++;
    list[n].ti_Tag = MTA_Handle;
    list[n].ti_Data = (ULONG)mch;
    n++;
    list[n].ti_Tag = TAG_MORE;
    list[n].ti_Data = (ULONG)attrs;
    n++;
    return MTNewObjectA(mtl, NULL, list);
}
