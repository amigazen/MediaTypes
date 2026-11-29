/*
 * compiler.h - SAS/C register conventions for mediatypes.library.
 */

#ifndef MEDIATYPES_COMPILER_H
#define MEDIATYPES_COMPILER_H

#include <clib/compiler-specific.h>

/*
 * Use clib/compiler-specific.h macros only:
 *   __ASM__  — registerized entry; EVERY arg needs __REG__(reg, type name)
 *   __REG__  — one parameter in a named 68k register
 *   __SAVE_DS__ — restore library A4 (near data / globals)
 *   __STDARGS__ — force stack args even when the file is built PARMS=REG
 *
 * Never write bare __asm without __REG__ on each parameter (SAS/C Error 200).
 *
 * BOOPSI / CallHookPkt: A0=Class*, A2=Object*, A1=Msg
 * Caller must already include intuition class headers for Class/Object/Msg.
 */
#define MT_BOOPSI_DISPATCH(name) \
    ULONG __ASM__ __SAVE_DS__ name( \
        __REG__(a0, Class *cl), \
        __REG__(a2, Object *obj), \
        __REG__(a1, Msg msg))

#endif /* MEDIATYPES_COMPILER_H */
