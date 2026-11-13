/****************************************************************************
 * WiiMC+ channel (forwarder)
 *
 * dol.h - checking and loading a .dol program
 ***************************************************************************/

#ifndef _DOL_H_
#define _DOL_H_

#include <gccore.h>

// true if every section of the .dol in the buffer fits in MEM1 and none
// would overwrite this loader (its code, data, stack and heap)
bool DolIsSafe(const u8 *dol, u32 len);

// copies the sections to their place, puts argv where libogc's crt0 looks
// for it and returns the entry point; call with interrupts off, nothing
// else may run after it but the jump
u32 LoadDol(const u8 *dol, struct __argv *argv);

#endif
