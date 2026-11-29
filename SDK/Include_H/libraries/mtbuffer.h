/*
 * mtbuffer.h - Zero-copy / pooled MTBuffer and ownership grants (V51).
 *
 * Performance: prefer CreateMTBufferA wrap mode over copy.
 * Safety: single owner task; Grant transfers ownership; immutable shares
 * may be Retained by other tasks.
 */

#ifndef LIBRARIES_MTBUFFER_H
#define LIBRARIES_MTBUFFER_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef EXEC_LISTS_H
#include <exec/lists.h>
#endif
#ifndef EXEC_TASKS_H
#include <exec/tasks.h>
#endif
#ifndef UTILITY_HOOKS_H
#include <utility/hooks.h>
#endif
#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#define MTBF_MAGIC          MAKE_ID('M','T','B','F')

#define MTBF_IMMUTABLE      (1L<<0)
#define MTBF_WRAPPED        (1L<<1)
#define MTBF_POOLED         (1L<<2)
#define MTBF_CHIP           (1L<<3)
#define MTBF_FAST           (1L<<4)
#define MTBF_GRANTED        (1L<<5)

struct MTBuffer
{
    struct MinNode   mtb_Node;
    ULONG            mtb_Magic;
    ULONG            mtb_Flags;
    ULONG            mtb_Length;
    APTR             mtb_Data;
    LONG             mtb_RefCount;
    struct Task     *mtb_Owner;
    struct Task     *mtb_Writer;
    struct Hook     *mtb_ReleaseHook;
    APTR             mtb_UserData;
    APTR             mtb_Pool;
};

#define MTBA_Dummy          (TAG_USER+0x2000)
#define MTBA_Length         (MTBA_Dummy+1)
#define MTBA_Data           (MTBA_Dummy+2)
#define MTBA_ReleaseHook    (MTBA_Dummy+3)
#define MTBA_UserData       (MTBA_Dummy+4)
#define MTBA_MemFlags       (MTBA_Dummy+5)
#define MTBA_Writable       (MTBA_Dummy+6)
#define MTBA_Clear          (MTBA_Dummy+7)

#define MTPF_EOF            (1L<<0)
#define MTPF_ABORT          (1L<<1)

#endif /* LIBRARIES_MTBUFFER_H */
