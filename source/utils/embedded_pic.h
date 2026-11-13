/****************************************************************************
 * embedded_pic.h - cover art found inside a music file (ID3 APIC, ASF, Ogg),
 * handed from the player to the menu
 ***************************************************************************/
#ifndef _EMBEDDED_PIC_H_
#define _EMBEDDED_PIC_H_

#include <gctypes.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EMBEDDED_PIC_MAX (1536*1024)

// a buffer for a picture of len bytes (NULL if too big or no memory), to fill
// and hand over with EmbeddedPicGive (which takes ownership, also on failure)
u8 *EmbeddedPicAlloc(int len);
void EmbeddedPicGive(u8 *buf, int len);

// a new picture of len bytes: copies it (no more than EMBEDDED_PIC_MAX)
// and replaces one the menu has not taken yet
void EmbeddedPicSet(const u8 *data, int len);

// the picture, if any: the caller frees it with mem2_free(p, MEM2_OTHER)
u8 *EmbeddedPicTake(int *len);

// the picture, only if it came while `file` was being played (otherwise it
// is thrown away and NULL is returned)
u8 *EmbeddedPicTakeFor(const char *file, int *len);

// throws the waiting picture away
void EmbeddedPicDrop(void);

extern volatile int embedded_pic; // 1 while a picture is waiting

#ifdef __cplusplus
}
#endif

#endif
