/*
 * mtclassinfo.h - .mediatype plugin reflection (V51).
 */

#ifndef LIBRARIES_MTCLASSINFO_H
#define LIBRARIES_MTCLASSINFO_H

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef INTUITION_CLASSES_H
#include <intuition/classes.h>
#endif

struct MTClassEntry {
    Class          *mce_Class;
    CONST_STRPTR    mce_SuperName;
    CONST_STRPTR   *mce_MIMEList;
    ULONG           mce_Interfaces;
    ULONG           mce_Flags;
    struct List    *mce_Capabilities;
};

struct MTClassInfo {
    ULONG                 mci_Version;
    ULONG                 mci_LibVersion;
    ULONG                 mci_GearAttnFlags;
    CONST_STRPTR          mci_GearName;
    ULONG                 mci_NumClasses;
    struct MTClassEntry  *mci_Classes;
};

#ifndef MTCF_THREADSAFE_DECODER
#define MTCF_THREADSAFE_DECODER (1L<<8)
#endif
/* Resolution-independent picture: prefer decode at layout size via
 * MTJA_OutWidth/OutHeight instead of stretching a fixed master. */
#ifndef MTCF_SCALABLE
#define MTCF_SCALABLE           (1L<<9)
#endif

#endif /* LIBRARIES_MTCLASSINFO_H */
