/*
 * mt_document.c - document.mediatype root class (in-library).
 */

#include <exec/types.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <libraries/documentclass.h>
#include <mediatypes/mt_internal.h>
#include <mediatypes/compiler.h>

static Class *DocumentClass = NULL;

static MT_BOOPSI_DISPATCH(doc_dispatch);

void
MTDocumentClassInit(struct MediaTypesLib *mtl)
{
    Class *cl;

    if (mtl == NULL || DocumentClass != NULL) {
        return;
    }
    cl = MakeClass(DOCUMENTMEDIATYPECLASS, MEDIATYPESCLASS, NULL,
        sizeof(struct Document), 0);
    if (cl == NULL) {
        return;
    }
    cl->cl_Dispatcher.h_Entry = (HOOKFUNC)doc_dispatch;
    AddClass(cl);
    DocumentClass = cl;
    mtl->mtl_DocumentClass = cl;
}

static MT_BOOPSI_DISPATCH(doc_dispatch)
{
    struct Document *doc;
    struct mtGotoPage *gp;

    /* OM_NEW must not INST_DATA — obj is not an instance yet. */
    if (msg->MethodID == OM_NEW || msg->MethodID == OM_DISPOSE) {
        return DoSuperMethodA(cl, obj, msg);
    }
    doc = (struct Document *)INST_DATA(cl, obj);
    switch (msg->MethodID) {
        case MTM_GOTO_PAGE:
            gp = (struct mtGotoPage *)msg;
            if (doc != NULL && gp->PageNum > 0) {
                doc->doc_CurrentPage = gp->PageNum;
                return 1;
            }
            return 0;
        case MTM_NEXT_PAGE:
            if (doc != NULL && doc->doc_CurrentPage < doc->doc_NumPages) {
                doc->doc_CurrentPage++;
                return 1;
            }
            return 0;
        case MTM_PREV_PAGE:
            if (doc != NULL && doc->doc_CurrentPage > 1) {
                doc->doc_CurrentPage--;
                return 1;
            }
            return 0;
        default:
            return DoSuperMethodA(cl, obj, msg);
    }
}
