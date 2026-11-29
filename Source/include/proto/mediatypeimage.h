#ifndef PROTO_MEDIATYPEIMAGE_H
#define PROTO_MEDIATYPEIMAGE_H
/*
** Lattice 'C' style prototype/pragma header for mediatype.image
*/

#ifdef _NO_INLINE

#include <clib/mediatypeimage_protos.h>

#else

#ifndef __NOLIBBASE__
#ifndef EXEC_LIBRARIES_H
#include <exec/libraries.h>
#endif
extern struct Library *MediaTypeImageBase;
#endif

#if defined(LATTICE) || defined(__SASC) || defined(_DCC)
#ifndef PRAGMAS_MEDIATYPEIMAGE_PRAGMAS_H
#include <pragmas/mediatypeimage_pragmas.h>
#endif
#else
#include <clib/mediatypeimage_protos.h>
#endif

#endif /* _NO_INLINE */

#endif /* PROTO_MEDIATYPEIMAGE_H */
