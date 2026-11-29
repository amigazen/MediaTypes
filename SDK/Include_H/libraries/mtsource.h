/*
 * mtsource.h - Contiguous byte source for codecs (V51).
 *
 * Hot path: PeekMTSource / ConsumeMTSource / WaitMTSource — never
 * byte-at-a-time DoMethod I/O.
 */

#ifndef LIBRARIES_MTSOURCE_H
#define LIBRARIES_MTSOURCE_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef DOS_DOS_H
#include <dos/dos.h>
#endif
#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif
#ifndef UTILITY_HOOKS_H
#include <utility/hooks.h>
#endif
#ifndef LIBRARIES_MTBUFFER_H
#include <libraries/mtbuffer.h>
#endif

struct MTSource;   /* opaque to clients */

#define MTSA_Dummy          (TAG_USER+0x2100)
#define MTSA_FileLock       (MTSA_Dummy+1)
#define MTSA_FileHandle     (MTSA_Dummy+2)
#define MTSA_Memory         (MTSA_Dummy+3)
#define MTSA_Length         (MTSA_Dummy+4)
#define MTSA_Stream         (MTSA_Dummy+5)
#define MTSA_Hook           (MTSA_Dummy+6)
#define MTSA_ParentSource   (MTSA_Dummy+7)
#define MTSA_SubOffset      (MTSA_Dummy+8)
#define MTSA_SubLength      (MTSA_Dummy+9)
#define MTSA_TotalSize      (MTSA_Dummy+10)
#define MTSA_SignalTask     (MTSA_Dummy+11)
#define MTSA_SignalBit      (MTSA_Dummy+12)

#define MTSF_EOF            (1L<<0)
#define MTSF_ABORT          (1L<<1)
#define MTSF_ERROR          (1L<<2)
#define MTSF_STREAM         (1L<<3)
#define MTSF_MEMORY         (1L<<4)
#define MTSF_FILE           (1L<<5)
#define MTSF_HOOK           (1L<<6)
#define MTSF_SUBSTREAM      (1L<<7)

#define MTWAIT_NONE         0
#define MTWAIT_CAN_BLOCK    (1L<<0)

#endif /* LIBRARIES_MTSOURCE_H */
