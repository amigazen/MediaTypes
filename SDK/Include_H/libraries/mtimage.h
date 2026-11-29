/*
 * mtimage.h - MTImage handles, events, jobs, pixel formats (V51).
 */

#ifndef LIBRARIES_MTIMAGE_H
#define LIBRARIES_MTIMAGE_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef EXEC_PORTS_H
#include <exec/ports.h>
#endif
#ifndef EXEC_SEMAPHORES_H
#include <exec/semaphores.h>
#endif
#ifndef EXEC_TASKS_H
#include <exec/tasks.h>
#endif
#ifndef EXEC_NODES_H
#include <exec/nodes.h>
#endif
#ifndef GRAPHICS_GFX_H
#include <graphics/gfx.h>
#endif
#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif
#ifndef INTUITION_CLASSUSR_H
#include <intuition/classusr.h>
#endif

struct MTSource;
struct MTDecoderIface;

/*
 * Public layouts — clients may read geometry / status fields.
 * Lock, refcount, and owner are library-managed; do not mutate them.
 */
struct MTImage
{
    struct SignalSemaphore mti_Lock;
    LONG                   mti_RefCount;
    struct Task           *mti_Owner;
    ULONG                  mti_Width;
    ULONG                  mti_Height;
    ULONG                  mti_PixFmt;
    ULONG                  mti_ReadyRows;
    ULONG                  mti_Pass;
    ULONG                  mti_Flags;
    ULONG                  mti_Memory;      /* derived total = Chip + Fast */
    APTR                   mti_Master;      /* Fast chunky rows or NULL */
    ULONG                  mti_MasterSize;
    PLANEPTR               mti_Mask;
    Object                *mti_Object;      /* may be NULL */
    /* Library-managed: job currently writing rows (progressive events). */
    struct MTJob          *mti_ActiveJob;
    /* Derived residency split (MEMF_CHIP vs normal/Fast). Not encoded bytes. */
    ULONG                  mti_MemoryChip;
    ULONG                  mti_MemoryFast;
    /* Multi-frame picture (GIF etc.): stills keep FrameCount==1. */
    ULONG                  mti_FrameCount;
    ULONG                  mti_CurrentFrame;
    ULONG                  mti_LoopCount;    /* 0 = forever when playing */
    ULONG                  mti_FrameDelay;   /* centiseconds */
    ULONG                  mti_PlayMode;     /* MTPLAY_* */
    ULONG                  mti_AnimGeneration;
    ULONG                  mti_NextDueMs;    /* host Pulse clock */
    ULONG                  mti_LoopsLeft;    /* ONCE/LOOP bookkeeping */
};

#define MTIF_HAS_ALPHA      (1L<<0)
#define MTIF_HAS_MASK       (1L<<1)
#define MTIF_COMPLETE       (1L<<2)

struct MTJob
{
    struct MinNode         mtj_Node;
    ULONG                  mtj_Flags;
    LONG                   mtj_Priority;
    struct MsgPort        *mtj_ReplyPort;   /* client MTEV_* port (optional) */
    APTR                   mtj_Cookie;
    Object                *mtj_Object;
    struct MTSource       *mtj_Source;
    struct MTImage        *mtj_Image;
    struct MTDecoderIface *mtj_Iface;
    struct Task           *mtj_Worker;
    LONG                   mtj_Error;
    /* Layout-size decode hint (0 = codec intrinsic). Used by scalable
     * formats such as SVG so the master is painted at display size. */
    UWORD                  mtj_OutWidth;
    UWORD                  mtj_OutHeight;
    ULONG                  mtj_LastEventRows; /* coalesce MTEV_ROWS */
};

#define MTJF_ABORT          (1L<<0)
#define MTJF_DONE           (1L<<1)
#define MTJF_VISIBLE        (1L<<2)
#define MTJF_SYNC           (1L<<3)
#define MTJF_FASTSCALE      (1L<<4)  /* stretch existing master; no re-decode */
#define MTJF_HASPRIO        (1L<<5)  /* MTJA_Priority was supplied */

#define MTPF_CLUT8          1
#define MTPF_GRAY8          2
#define MTPF_GRAY16         3
#define MTPF_RGB15          4
#define MTPF_RGB16          5
#define MTPF_RGB24          6
#define MTPF_RGBA32         7
#define MTPF_ARGB32         8
#define MTPF_BITMAP         9
#define MTPF_MASK1          10

#define MTIA_Dummy          (TAG_USER+0x2200)
#define MTIA_Width          (MTIA_Dummy+0)   /* also MTA_Dummy+400 in arch */
#define MTIA_Height         (MTIA_Dummy+1)
#define MTIA_PixFmt         (MTIA_Dummy+2)
#define MTIA_FrameCount     (MTIA_Dummy+3)
#define MTIA_LoopCount      (MTIA_Dummy+4)
#define MTIA_HasAlpha       (MTIA_Dummy+5)
#define MTIA_HasMask        (MTIA_Dummy+6)
#define MTIA_Orientation    (MTIA_Dummy+7)
#define MTIA_DpiX           (MTIA_Dummy+8)
#define MTIA_DpiY           (MTIA_Dummy+9)
#define MTIA_Memory         (MTIA_Dummy+10) /* ULONG total derived */
#define MTIA_ReadyRows      (MTIA_Dummy+11)
#define MTIA_Pass           (MTIA_Dummy+12)
#define MTIA_Quality        (MTIA_Dummy+13)
#define MTIA_Screen         (MTIA_Dummy+14) /* struct Screen * for planar remap */
#define MTIA_ColorMap       (MTIA_Dummy+15) /* override ColorMap; else Screen's */
/* BOOL: DrawMTImageA should stretch only (skip scalable re-rasterize hints). */
#define MTIA_FastScale      (MTIA_Dummy+16)
#define MTIA_MemoryChip     (MTIA_Dummy+17) /* ULONG MEMF_CHIP / unified */
#define MTIA_MemoryFast     (MTIA_Dummy+18) /* ULONG Fast / normal */
#define MTIA_CurrentFrame   (MTIA_Dummy+19) /* ULONG index in master */
#define MTIA_FrameDelay     (MTIA_Dummy+20) /* ULONG centiseconds for current */
#define MTIA_PlayMode       (MTIA_Dummy+21) /* MTPLAY_* */
#define MTIA_AnimGeneration (MTIA_Dummy+22) /* ULONG bumps on each advance */

/* Picture autoplay policy (also MTA_PlayMode / MTJA_PlayMode). */
#define MTPLAY_OFF          0
#define MTPLAY_ONCE         1
#define MTPLAY_LOOP         2

/* SetMTMemoryBudgetA — write budget (not instance GET MTA_Memory). */
#define MTMBA_Dummy         (TAG_USER+0x2500)
#define MTMBA_Budget        (MTMBA_Dummy+1)

#define MTTA_Dummy          (TAG_USER+0x2300)
#define MTTA_Width          (MTTA_Dummy+1)
#define MTTA_Height         (MTTA_Dummy+2)

#define MTJA_Dummy          (TAG_USER+0x2400)
#define MTJA_Object         (MTJA_Dummy+1)
#define MTJA_Image          (MTJA_Dummy+2)
#define MTJA_Source         (MTJA_Dummy+3)
#define MTJA_ReplyPort      (MTJA_Dummy+4)
#define MTJA_Priority       (MTJA_Dummy+5)
#define MTJA_Visible        (MTJA_Dummy+6)
#define MTJA_Cookie         (MTJA_Dummy+7)
/*
 * MTJA_Sync TRUE  — SubmitMTJobA blocks until decode finishes (tests, simple tools).
 * MTJA_Sync FALSE — returns immediately; client must supply MTJA_ReplyPort and
 * drain GetMTEvent / AbortMTJob; FreeMTJob only after MTEV_COMPLETE or MTEV_ERROR.
 */
#define MTJA_Sync           (MTJA_Dummy+8)
#define MTJA_OutWidth       (MTJA_Dummy+9)  /* UWORD layout raster width */
#define MTJA_OutHeight      (MTJA_Dummy+10) /* UWORD layout raster height */
/* BOOL: viewer opts into stretch-only even for MTCF_SCALABLE codecs. */
#define MTJA_FastScale      (MTJA_Dummy+11)
#define MTJA_PlayMode       (MTJA_Dummy+12) /* MTPLAY_*; multi-frame autoplay */

#define MTEV_HEADER         1
#define MTEV_ROWS           2
#define MTEV_FRAME          3
#define MTEV_METADATA       4
#define MTEV_COMPLETE       5
#define MTEV_ERROR          6

struct MTEvent
{
    struct Message   mte_Message;
    ULONG            mte_Type;
    struct MTJob    *mte_Job;
    APTR             mte_Cookie;
    ULONG            mte_Width;
    ULONG            mte_Height;
    ULONG            mte_Y0;
    ULONG            mte_Y1;
    ULONG            mte_Pass;
    LONG             mte_Error;
    ULONG            mte_Frame;     /* MTEV_FRAME: current frame index */
};

struct MTLibraryInfo
{
    ULONG   mli_Version;        /* 1 */
    ULONG   mli_LibVersion;     /* 51 */
    ULONG   mli_LibRevision;
    ULONG   mli_AbiFlags;
    ULONG   mli_WorkerDefault;
    ULONG   mli_Reserved[4];
};

#define MTABI_BUFFERS       (1L<<0)
#define MTABI_GRANTS        (1L<<1)
#define MTABI_PROGRESSIVE   (1L<<2)
#define MTABI_JOBS          (1L<<3)

#endif /* LIBRARIES_MTIMAGE_H */
