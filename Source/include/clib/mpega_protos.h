#ifndef CLIB_MPEGA_PROTOS_H
#define CLIB_MPEGA_PROTOS_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef LIBRARIES_MPEGA_H
#include <libraries/mpega.h>
#endif

MPEGA_STREAM *MPEGA_open(char *filename, MPEGA_CTRL *ctrl);
void MPEGA_close(MPEGA_STREAM *stream);
LONG MPEGA_decode_frame(MPEGA_STREAM *stream, WORD *pcm[MPEGA_MAX_CHANNELS]);
LONG MPEGA_seek(MPEGA_STREAM *stream, ULONG ms_time_position);
LONG MPEGA_time(MPEGA_STREAM *stream, ULONG *ms_time_position);
LONG MPEGA_find_sync(UBYTE *buffer, LONG buffer_size);
LONG MPEGA_scale(MPEGA_STREAM *stream, LONG scale_percent);

#endif
