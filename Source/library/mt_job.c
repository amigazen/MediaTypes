/*
 * mt_job.c - Sync/async decode jobs with a bounded worker pool (V51).
 *
 * MTDecoderIface is obtained on the submitter task (BOOPSI-safe). Workers
 * only call iface vectors and post events — never DoMethod.
 *
 * Decode always runs on an MTDecode worker (large stack). MTJA_Sync means
 * SubmitMTJob blocks until the job is finished. Async (Sync=FALSE) returns
 * immediately; the client drains MTJA_ReplyPort and FreeMTJob after
 * MTEV_COMPLETE / MTEV_ERROR (BOOPSI release happens in FreeMTJob).
 *
 * Concurrent workers are capped by mli_WorkerDefault (default 2). Excess
 * jobs wait on mtl_Pending until a slot frees.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/intuition.h>
#include <proto/alib.h>

#include <libraries/mediatypesclass.h>
#include <libraries/mtdecoder.h>
#include <mediatypes/mt_internal.h>

struct MTJobMsg
{
    struct Message         jm_Message;
    struct MediaTypesLib  *jm_MTL;
    struct MTJob          *jm_Job;
};

/* Pending queue entry — MTJob already uses mtj_Node on mtl_Jobs. */
struct MTPend
{
    struct MinNode         pe_Node;
    struct MTJob          *pe_Job;
};

static void mt_run_decode(struct MediaTypesLib *mtl, struct MTJob *job);
static void mt_worker(void);
static void mt_dispatch_pending(struct MediaTypesLib *mtl);
static LONG mt_launch_worker(struct MediaTypesLib *mtl, struct MTJob *job,
    struct MsgPort *syncPort);
static LONG mt_job_priority(struct MTJob *job);

static LONG
mt_obtain_iface(struct MediaTypesLib *mtl, struct MTJob *job)
{
    struct MTDecoderIface *store;
    struct mtObtainDecoder obt;
    struct MTObjectData *mod;

    store = NULL;
    if (job->mtj_Object == NULL) {
        return MTERROR_PARAM_INVALID;
    }

    if (mtl->mtl_MTClass != NULL) {
        mod = INST_DATA(mtl->mtl_MTClass, job->mtj_Object);
        if (job->mtj_Source == NULL) {
            job->mtj_Source = mod->mto_Source;
        }
        if (job->mtj_Image == NULL) {
            /*
             * A pre-existing object image gains a reference here that the
             * job owns (dropped by MTFreeJob); a freshly created one is the
             * object's own reference and must not be released by the job.
             */
            if (mod->mto_Image != NULL) {
                job->mtj_Flags |= MTJF_IMAGEREF;
            }
            job->mtj_Image = MTObtainImageA(mtl, job->mtj_Object, NULL);
            if (mod->mto_Image == NULL) {
                mod->mto_Image = job->mtj_Image;
            }
        }
    }

    obt.MethodID = MTM_OBTAINDECODER;
    obt.mtod_AttrList = NULL;
    obt.mtod_Storage = &store;
    DoMethodA(job->mtj_Object, (Msg)&obt);
    if (store == NULL || store->mdi_Header == NULL || store->mdi_Decode == NULL) {
        return MTERROR_NOT_AVAILABLE;
    }
    store->mdi_Source = job->mtj_Source;
    store->mdi_Image = job->mtj_Image;
    store->mdi_Object = (APTR)job->mtj_Object;
    job->mtj_Iface = store;
    return MTERROR_OK;
}

static void
mt_release_iface(struct MediaTypesLib *mtl, struct MTJob *job)
{
    struct mtReleaseDecoder rel;

    (void)mtl;
    if (job->mtj_Iface == NULL || job->mtj_Object == NULL) {
        return;
    }
    if (job->mtj_Iface->mdi_Close != NULL) {
        job->mtj_Iface->mdi_Close(job->mtj_Iface->mdi_Session);
        job->mtj_Iface->mdi_Close = NULL;
    }
    /* BOOPSI release must run on the submitter / FreeMTJob task. */
    rel.MethodID = MTM_RELEASEDECODER;
    rel.mtrd_Iface = job->mtj_Iface;
    DoMethodA(job->mtj_Object, (Msg)&rel);
    job->mtj_Iface = NULL;
}

static LONG
mt_job_priority(struct MTJob *job)
{
    LONG prio;

    if (job->mtj_Flags & MTJF_HASPRIO) {
        prio = job->mtj_Priority;
        if ((job->mtj_Flags & MTJF_VISIBLE) && prio < 0) {
            prio = 0;
        }
        return prio;
    }
    /* Background by default; visible jobs share the input task band. */
    if (job->mtj_Flags & MTJF_VISIBLE) {
        return 0;
    }
    return -1;
}

static void
mt_bind_image_job(struct MTJob *job, LONG bind)
{
    struct MTImage *img;

    img = job->mtj_Image;
    if (img == NULL) {
        return;
    }
    ObtainSemaphore(&img->mti_Lock);
    if (bind) {
        img->mti_ActiveJob = job;
    } else if (img->mti_ActiveJob == job) {
        img->mti_ActiveJob = NULL;
    }
    ReleaseSemaphore(&img->mti_Lock);
}

static void
mt_run_decode(struct MediaTypesLib *mtl, struct MTJob *job)
{
    struct MTDecodeRequest req;
    LONG rc;

    if (job->mtj_Iface == NULL) {
        job->mtj_Error = MTERROR_NOT_AVAILABLE;
        job->mtj_Flags |= MTJF_DONE;
        MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, job->mtj_Error);
        return;
    }

    if (job->mtj_Flags & MTJF_ABORT) {
        job->mtj_Error = MTERROR_ABORTED;
        MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, MTERROR_ABORTED);
        job->mtj_Flags |= MTJF_DONE;
        return;
    }

    mt_bind_image_job(job, TRUE);

    rc = job->mtj_Iface->mdi_Header(job->mtj_Iface->mdi_Session);
    if (rc != MTERROR_OK) {
        job->mtj_Error = rc;
        MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, rc);
        mt_bind_image_job(job, FALSE);
        job->mtj_Flags |= MTJF_DONE;
        return;
    }
    MTPostEvent(mtl, job, MTEV_HEADER, 0, 0, 0);

    req.mdr_Region = NULL;
    req.mdr_OutWidth = job->mtj_OutWidth;
    req.mdr_OutHeight = job->mtj_OutHeight;
    req.mdr_Flags = MDRF_PROGRESSIVE;
    req.mdr_RowHook = NULL;
    req.mdr_Sink = job->mtj_Image;

    rc = job->mtj_Iface->mdi_Decode(job->mtj_Iface->mdi_Session, &req);

    mt_bind_image_job(job, FALSE);

    if (job->mtj_Flags & MTJF_ABORT) {
        job->mtj_Error = MTERROR_ABORTED;
        MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, MTERROR_ABORTED);
    } else if (rc != MTERROR_OK) {
        job->mtj_Error = rc;
        MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, rc);
    } else {
        job->mtj_Error = MTERROR_OK;
        if (job->mtj_Image != NULL) {
            MTPostEvent(mtl, job, MTEV_ROWS, 0,
                job->mtj_Image->mti_ReadyRows, 0);
        }
        MTPostEvent(mtl, job, MTEV_COMPLETE, 0, 0, 0);
    }
    job->mtj_Flags |= MTJF_DONE;
}

static void
mt_worker(void)
{
    struct Process *proc;
    struct MTJobMsg *msg;
    struct Library *lib;
    struct MediaTypesLib *mtl;
    struct MTJob *job;

    proc = (struct Process *)FindTask(NULL);
    WaitPort(&proc->pr_MsgPort);
    msg = (struct MTJobMsg *)GetMsg(&proc->pr_MsgPort);
    if (msg == NULL) {
        return;
    }

    lib = OpenLibrary(MEDIATYPESNAME, MEDIATYPES_VERSION);
    mtl = (struct MediaTypesLib *)lib;
    if (mtl == NULL) {
        mtl = msg->jm_MTL;
    }
    job = msg->jm_Job;
    if (mtl != NULL && job != NULL) {
        job->mtj_Worker = (struct Task *)proc;
        mt_run_decode(mtl, job);
        /* Session close only — BOOPSI release on submitter / FreeMTJob. */
        if (job->mtj_Iface != NULL &&
            job->mtj_Iface->mdi_Close != NULL) {
            job->mtj_Iface->mdi_Close(job->mtj_Iface->mdi_Session);
            job->mtj_Iface->mdi_Close = NULL;
        }
        ObtainSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
        job->mtj_Flags &= ~MTJF_RUNNING;
        if (mtl->mtl_WorkersActive > 0) {
            mtl->mtl_WorkersActive--;
        }
        ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
        mt_dispatch_pending(mtl);
    }
    if (lib != NULL) {
        CloseLibrary(lib);
    }
    if (msg->jm_Message.mn_ReplyPort != NULL) {
        ReplyMsg((struct Message *)msg);
    } else {
        FreeMem(msg, sizeof(struct MTJobMsg));
    }
}

/*
 * Launch one worker for job. syncPort non-NULL => ReplyMsg there (caller waits).
 * async: mn_ReplyPort NULL, worker FreeMems the message.
 */
static LONG
mt_launch_worker(struct MediaTypesLib *mtl, struct MTJob *job,
    struct MsgPort *syncPort)
{
    struct MTJobMsg *msg;
    struct Process *proc;
    LONG prio;

    msg = (struct MTJobMsg *)AllocMem(sizeof(struct MTJobMsg),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (msg == NULL) {
        return MTERROR_NO_MEMORY;
    }
    msg->jm_MTL = mtl;
    msg->jm_Job = job;
    msg->jm_Message.mn_Node.ln_Type = NT_MESSAGE;
    msg->jm_Message.mn_Length = sizeof(struct MTJobMsg);
    msg->jm_Message.mn_ReplyPort = syncPort;

    prio = mt_job_priority(job);
    proc = CreateNewProcTags(
        NP_Entry, (ULONG)mt_worker,
        NP_Name, (ULONG)"MTDecode",
        NP_Priority, prio,
        NP_StackSize, 65536UL,
        TAG_DONE);
    if (proc == NULL) {
        FreeMem(msg, sizeof(struct MTJobMsg));
        return MTERROR_NO_MEMORY;
    }

    ObtainSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
    job->mtj_Flags |= MTJF_RUNNING;
    mtl->mtl_WorkersActive++;
    ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);

    PutMsg(&proc->pr_MsgPort, (struct Message *)msg);
    return MTERROR_OK;
}

static void
mt_enqueue_pending(struct MediaTypesLib *mtl, struct MTJob *job)
{
    struct MTPend *pe;

    pe = (struct MTPend *)AllocMem(sizeof(struct MTPend),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (pe == NULL) {
        job->mtj_Error = MTERROR_NO_MEMORY;
        job->mtj_Flags |= MTJF_DONE;
        MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, MTERROR_NO_MEMORY);
        mt_release_iface(mtl, job);
        return;
    }
    pe->pe_Job = job;
    ObtainSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
    if (!(job->mtj_Flags & MTJF_QUEUED)) {
        AddTail((struct List *)&mtl->mtl_Pending, (struct Node *)&pe->pe_Node);
        job->mtj_Flags |= MTJF_QUEUED;
        pe = NULL; /* owned by list */
    }
    ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
    if (pe != NULL) {
        FreeMem(pe, sizeof(struct MTPend));
    }
}

static void
mt_dispatch_pending(struct MediaTypesLib *mtl)
{
    struct MTJob *job;
    struct MTPend *pe;
    ULONG maxw;
    LONG rc;

    if (mtl == NULL) {
        return;
    }
    maxw = mtl->mtl_LibInfo.mli_WorkerDefault;
    if (maxw < 1) {
        maxw = 2;
    }

    for (;;) {
        job = NULL;
        pe = NULL;
        ObtainSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
        if (mtl->mtl_WorkersActive >= maxw ||
            IsListEmpty((struct List *)&mtl->mtl_Pending)) {
            ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
            break;
        }
        pe = (struct MTPend *)RemHead((struct List *)&mtl->mtl_Pending);
        if (pe == NULL) {
            ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
            break;
        }
        job = pe->pe_Job;
        if (job != NULL) {
            job->mtj_Flags &= ~MTJF_QUEUED;
        }
        ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
        FreeMem(pe, sizeof(struct MTPend));

        if (job == NULL) {
            continue;
        }
        if (job->mtj_Flags & (MTJF_DONE | MTJF_ABORT)) {
            if (!(job->mtj_Flags & MTJF_DONE)) {
                job->mtj_Error = MTERROR_ABORTED;
                job->mtj_Flags |= MTJF_DONE;
                MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, MTERROR_ABORTED);
            }
            continue;
        }

        /* Pending jobs are always async (sync waits in Submit). */
        rc = mt_launch_worker(mtl, job, NULL);
        if (rc != MTERROR_OK) {
            job->mtj_Error = rc;
            job->mtj_Flags |= MTJF_DONE;
            MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, rc);
        }
    }
}

struct MTJob *
MTSubmitJobA(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    struct MTJob *job;
    struct TagItem *tstate;
    struct TagItem *tag;
    struct MsgPort *syncPort;
    LONG rc;
    ULONG maxw;
    LONG launchNow;

    if (mtl == NULL) {
        return NULL;
    }

    job = (struct MTJob *)MTPoolAlloc(mtl, sizeof(struct MTJob),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (job == NULL) {
        return NULL;
    }

    tstate = attrs;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        switch (tag->ti_Tag) {
        case MTJA_Object:
            job->mtj_Object = (Object *)tag->ti_Data;
            break;
        case MTJA_Image:
            job->mtj_Image = (struct MTImage *)tag->ti_Data;
            break;
        case MTJA_Source:
            job->mtj_Source = (struct MTSource *)tag->ti_Data;
            break;
        case MTJA_ReplyPort:
            job->mtj_ReplyPort = (struct MsgPort *)tag->ti_Data;
            break;
        case MTJA_Priority:
            job->mtj_Priority = (LONG)tag->ti_Data;
            job->mtj_Flags |= MTJF_HASPRIO;
            break;
        case MTJA_Visible:
            if (tag->ti_Data) {
                job->mtj_Flags |= MTJF_VISIBLE;
            }
            break;
        case MTJA_Cookie:
            job->mtj_Cookie = (APTR)tag->ti_Data;
            break;
        case MTJA_Sync:
            if (tag->ti_Data) {
                job->mtj_Flags |= MTJF_SYNC;
            }
            break;
        case MTJA_OutWidth:
            job->mtj_OutWidth = (UWORD)tag->ti_Data;
            break;
        case MTJA_OutHeight:
            job->mtj_OutHeight = (UWORD)tag->ti_Data;
            break;
        case MTJA_FastScale:
            if (tag->ti_Data) {
                job->mtj_Flags |= MTJF_FASTSCALE;
                job->mtj_OutWidth = 0;
                job->mtj_OutHeight = 0;
            }
            break;
        default:
            break;
        }
    }

    rc = mt_obtain_iface(mtl, job);
    ObtainSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
    AddTail((struct List *)&mtl->mtl_Jobs, (struct Node *)&job->mtj_Node);
    ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);

    if (rc != MTERROR_OK) {
        job->mtj_Error = rc;
        job->mtj_Flags |= MTJF_DONE;
        MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, rc);
        return job;
    }

    maxw = mtl->mtl_LibInfo.mli_WorkerDefault;
    if (maxw < 1) {
        maxw = 2;
    }

    if (job->mtj_Flags & MTJF_SYNC) {
        /*
         * Sync always runs now (does not sit in the pending queue) so the
         * caller is not blocked behind unrelated async work. Cap still
         * applies to *async* concurrency.
         */
        syncPort = CreateMsgPort();
        if (syncPort == NULL) {
            job->mtj_Error = MTERROR_NO_MEMORY;
            job->mtj_Flags |= MTJF_DONE;
            MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, MTERROR_NO_MEMORY);
            mt_release_iface(mtl, job);
            return job;
        }
        rc = mt_launch_worker(mtl, job, syncPort);
        if (rc != MTERROR_OK) {
            DeleteMsgPort(syncPort);
            job->mtj_Error = rc;
            job->mtj_Flags |= MTJF_DONE;
            MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, rc);
            mt_release_iface(mtl, job);
            return job;
        }
        WaitPort(syncPort);
        {
            struct MTJobMsg *done;

            done = (struct MTJobMsg *)GetMsg(syncPort);
            if (done != NULL) {
                FreeMem(done, sizeof(struct MTJobMsg));
            }
        }
        DeleteMsgPort(syncPort);
        /* Worker finished; release BOOPSI decoder on submitter task. */
        mt_release_iface(mtl, job);
        return job;
    }

    /* Async: need a ReplyPort so the client can see completion. */
    if (job->mtj_ReplyPort == NULL) {
        job->mtj_Error = MTERROR_PARAM_INVALID;
        job->mtj_Flags |= MTJF_DONE;
        MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, MTERROR_PARAM_INVALID);
        mt_release_iface(mtl, job);
        return job;
    }

    ObtainSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
    launchNow = (mtl->mtl_WorkersActive < maxw) ? TRUE : FALSE;
    ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);

    if (launchNow) {
        rc = mt_launch_worker(mtl, job, NULL);
        if (rc != MTERROR_OK) {
            job->mtj_Error = rc;
            job->mtj_Flags |= MTJF_DONE;
            MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, rc);
            mt_release_iface(mtl, job);
        }
    } else {
        mt_enqueue_pending(mtl, job);
    }
    return job;
}

/*
 * Free only after the job is done (sync Submit already waited; async
 * clients wait for MTEV_COMPLETE/ERROR). Releases BOOPSI iface if still held.
 */
VOID
MTFreeJob(struct MediaTypesLib *mtl, struct MTJob *job)
{
    struct MTImage *img;

    if (mtl == NULL || job == NULL) {
        return;
    }

    /*
     * Best-effort: drop from pending if not started. Do not FreeMTJob an
     * async job that is still MTJF_RUNNING — Abort + wait for MTEV_* first.
     */
    ObtainSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
    if (job->mtj_Flags & MTJF_QUEUED) {
        struct MTPend *pe;
        struct MTPend *next;

        pe = (struct MTPend *)mtl->mtl_Pending.mlh_Head;
        while (pe != NULL && pe->pe_Node.mln_Succ != NULL) {
            next = (struct MTPend *)pe->pe_Node.mln_Succ;
            if (pe->pe_Job == job) {
                Remove((struct Node *)&pe->pe_Node);
                FreeMem(pe, sizeof(struct MTPend));
                break;
            }
            pe = next;
        }
        job->mtj_Flags &= ~MTJF_QUEUED;
        job->mtj_Flags |= MTJF_ABORT | MTJF_DONE;
        job->mtj_Error = MTERROR_ABORTED;
    }
    Remove((struct Node *)&job->mtj_Node);
    ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);

    mt_bind_image_job(job, FALSE);

    if (job->mtj_Iface != NULL) {
        mt_release_iface(mtl, job);
    }
    img = NULL;
    if (job->mtj_Flags & MTJF_IMAGEREF) {
        img = job->mtj_Image;
    }
    job->mtj_Image = NULL;
    MTPoolFreeVec(mtl, job);
    if (img != NULL) {
        MTReleaseImage(mtl, img);
    }
}

VOID
MTAbortJob(struct MediaTypesLib *mtl, struct MTJob *job)
{
    LONG wasQueued;
    struct MTPend *pe;
    struct MTPend *next;

    if (job == NULL) {
        return;
    }
    wasQueued = FALSE;
    ObtainSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);
    job->mtj_Flags |= MTJF_ABORT;
    if (job->mtj_Flags & MTJF_QUEUED) {
        pe = (struct MTPend *)mtl->mtl_Pending.mlh_Head;
        while (pe != NULL && pe->pe_Node.mln_Succ != NULL) {
            next = (struct MTPend *)pe->pe_Node.mln_Succ;
            if (pe->pe_Job == job) {
                Remove((struct Node *)&pe->pe_Node);
                FreeMem(pe, sizeof(struct MTPend));
                break;
            }
            pe = next;
        }
        job->mtj_Flags &= ~MTJF_QUEUED;
        wasQueued = TRUE;
        job->mtj_Error = MTERROR_ABORTED;
        job->mtj_Flags |= MTJF_DONE;
    }
    ReleaseSemaphore(&mtl->mtl_Lock[MT_JOB_LOCK]);

    if (wasQueued) {
        MTPostEvent(mtl, job, MTEV_ERROR, 0, 0, MTERROR_ABORTED);
        return;
    }
    if (job->mtj_Iface != NULL && job->mtj_Iface->mdi_Abort != NULL) {
        job->mtj_Iface->mdi_Abort(job->mtj_Iface->mdi_Session);
    }
    if (job->mtj_Source != NULL) {
        ObtainSemaphore(&job->mtj_Source->mts_Lock);
        job->mtj_Source->mts_Flags |= MTSF_ABORT;
        ReleaseSemaphore(&job->mtj_Source->mts_Lock);
    }
}

struct MTEvent *
MTGetEvent(struct MediaTypesLib *mtl, struct MsgPort *port)
{
    struct Message *msg;

    (void)mtl;
    if (port == NULL) {
        return NULL;
    }
    msg = GetMsg(port);
    return (struct MTEvent *)msg;
}

VOID
MTReplyEvent(struct MediaTypesLib *mtl, struct MTEvent *ev)
{
    (void)mtl;
    if (ev == NULL) {
        return;
    }
    if (ev->mte_Message.mn_ReplyPort != NULL) {
        ReplyMsg((struct Message *)ev);
    } else {
        FreeMem(ev, sizeof(struct MTEvent));
    }
}
