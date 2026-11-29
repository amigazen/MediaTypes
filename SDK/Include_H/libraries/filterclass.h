/*
 * filterclass.h - filter.mediatype transform base.
 */

#ifndef LIBRARIES_FILTERCLASS_H
#define LIBRARIES_FILTERCLASS_H

#ifndef LIBRARIES_MEDIATYPESCLASS_H
#include <libraries/mediatypesclass.h>
#endif

#define FILTERMEDIATYPECLASS  "filter.mediatype"

#define MTFA_InMime     (TAG_USER+1)
#define MTFA_OutMime    (TAG_USER+2)
#define MTFA_ChainNext  (TAG_USER+3)

#endif /* LIBRARIES_FILTERCLASS_H */
