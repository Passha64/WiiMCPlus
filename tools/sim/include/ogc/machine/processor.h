/* WiiMC+ simulator */
#pragma once
#include <gccore.h>
static inline u32 IRQ_Disable(void){return 0;}
static inline void IRQ_Restore(u32 l){(void)l;}
