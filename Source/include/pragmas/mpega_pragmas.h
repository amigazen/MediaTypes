#ifndef PRAGMAS_MPEGA_PRAGMAS_H
#define PRAGMAS_MPEGA_PRAGMAS_H
/*
 * mpega.library — SAS/C pragmas (from mpega.fd, bias 30).
 */
#pragma libcall MPEGABase MPEGA_open 1e 9802
#pragma libcall MPEGABase MPEGA_close 24 801
#pragma libcall MPEGABase MPEGA_decode_frame 2a 9802
#pragma libcall MPEGABase MPEGA_seek 30 0802
#pragma libcall MPEGABase MPEGA_time 36 9802
#pragma libcall MPEGABase MPEGA_find_sync 3c 0802
#pragma libcall MPEGABase MPEGA_scale 42 0802
#endif
