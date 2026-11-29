#ifndef PROTO_MEDIATYPEGADGET_H
#define PROTO_MEDIATYPEGADGET_H
/*
** Lattice 'C' style prototype/pragma header for mediatype.gadget
*/

#ifdef _NO_INLINE

#include <clib/mediatypegadget_protos.h>

#else

#ifndef __NOLIBBASE__
#ifndef EXEC_LIBRARIES_H
#include <exec/libraries.h>
#endif
extern struct Library *MediaTypeGadgetBase;
#endif

#if defined(LATTICE) || defined(__SASC) || defined(_DCC)
#ifndef PRAGMAS_MEDIATYPEGADGET_PRAGMAS_H
#include <pragmas/mediatypegadget_pragmas.h>
#endif
#else
#include <clib/mediatypegadget_protos.h>
#endif

#endif /* _NO_INLINE */

#endif /* PROTO_MEDIATYPEGADGET_H */
