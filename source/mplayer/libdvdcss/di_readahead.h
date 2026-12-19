#ifndef DI_READAHEAD_H
#define DI_READAHEAD_H
/* WiiMC+: reading ahead on the Wii's DVD drive and in DVD copies (di_readahead.c) */
/* reads blocks at lba of src into buf: blocks read (fewer at the end), or -1 */
typedef int (*ra_fetch_t)(void *src, void *buf, int blocks, int lba);
int ra_read(ra_fetch_t f, void *src, void *buffer, int blocks, int lba); /* blocks read, or -1 */
void ra_forget(void *src);                         /* src closed: the ring stops if it reads it */
int di_ra_read(void *buffer, int blocks, int lba); /* the drive: blocks read, or -1 */
void di_ra_stop(void);                             /* the disc closed: memory back */
#endif
