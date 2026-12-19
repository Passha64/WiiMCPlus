/*
 * WiiMC+: reading ahead on the Wii's DVD drive (user 08/12, SpongeBob: the
 * sound of the opening comes in clumps about 2 s apart and the player read
 * the disc only when it needed the next clump, holding the picture 0.1-0.2 s
 * every 2 s). The players on PCs and the DVD players read ahead in the
 * background; MPlayer's own cache cannot be used with the disc's menus (it
 * reads past stills, waits and cell changes), so this one is below them:
 * the raw sectors of the drive, the same for menus, keys and films.
 *
 * Reads that follow each other: a thread reads the next sectors into a ring
 * of 2 MB (agreed with the user: 2 MB, more if needed; the end of the
 * stream cache's buffer, unused with a disc) while the film plays;
 * a read inside the ring is a copy. A read elsewhere (a jump, a menu) is read
 * from the drive as before and the ring starts again after it.
 *
 * The same for a DVD copied as a file or a folder (.iso, VIDEO_TS; user
 * 13/12): from a network share each read of a few KB was a round trip, the
 * picture held ~50 ms every second. Where to read from comes with each read
 * (a fetch function and its source): the drive, or one open file. A read from
 * another source counts as a jump.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ogcsys.h>
#include <di/di.h>
#include <ogc/lwp_watchdog.h>
#include "di_readahead.h"

#define SECTOR      2048
#define RING        1024            /* sectors: 2 MB */
#define CHUNK       32              /* sectors read at a time: 64 KB */
#define WAIT_MS     2000            /* a read waits at most this for the thread */

static u8 *ring;                    /* RING sectors: the last 2 MB of the stream cache's buffer */
extern unsigned char *global_buffer; /* playback.cpp: 16 MB; a DVD's cache (dvd://) uses 8 MB at most,
                                       dvdnav none, only web videos all 16 (never with a disc) */
#define GLOBAL_BUFFER_SIZE (16 * 1024 * 1024)
static u8 *chunk;                   /* the thread reads here, then copies */
static ra_fetch_t fetch;            /* where the ring reads from: the drive or a file */
/* the speed of the reads, into the log every 10 s (user 14/12: Wi-Fi and
   the LAN adapter compared). The thread reads one chunk after the other,
   so bytes over the time spent inside the reads is the link's speed, not
   the film's bitrate */
static u64 stat_bytes, stat_us, stat_reads, stat_last;
static void *source;
static int start_lba, count, head;  /* sectors [start_lba, start_lba+count) at ring[head..] */
static volatile int active;         /* the thread reads ahead */
static volatile int generation;     /* changes at every jump: a chunk read before it is dropped */
static mutex_t state = LWP_MUTEX_NULL, drive = LWP_MUTEX_NULL;
static lwp_t thread = LWP_THREAD_NULL;
static u8 stack[16 * 1024] ATTRIBUTE_ALIGN(32);
static int ready;

static void *reader(void *arg)
{
	(void)arg;
	while (1) {
		int lba, pos, n, gen, ret;
		ra_fetch_t f;
		void *src;
		LWP_MutexLock(state);
		if (!ring || !active || count + CHUNK > RING) {
			LWP_MutexUnlock(state);
			usleep(4000);
			continue;
		}
		lba = start_lba + count;
		pos = (head + count) % RING;
		n = CHUNK;
		if (pos + n > RING)
			n = RING - pos; // to the end of the ring, the rest next time
		gen = generation;
		f = fetch;
		src = source;
		LWP_MutexUnlock(state);

		LWP_MutexLock(drive);
		{
			u64 t0 = gettime();
			ret = f(src, chunk, n, lba);
			if (ret > 0) {
				stat_bytes += (u64)ret * SECTOR;
				stat_us += ticks_to_microsecs(gettime() - t0);
				stat_reads++;
			}
		}
		LWP_MutexUnlock(drive);
		if (stat_reads && ticks_to_millisecs(gettime() - stat_last) >= 10000) {
			if (stat_last && stat_us) {
				// straight to the log with write(): this thread's own stdout
				// buffer kept the line from the log on the Wii
				char line[200];
				int n = snprintf(line, sizeof(line), "dvd: reading ahead from the %s: %u KB in %u ms of reading, %u KB/s (%u reads of %u KB, %u ms each)\n",
					src ? "file" : "drive", (unsigned)(stat_bytes / 1024), (unsigned)(stat_us / 1000),
					(unsigned)(stat_bytes * 1000000 / stat_us / 1024), (unsigned)stat_reads,
					(unsigned)(stat_bytes / stat_reads / 1024), (unsigned)(stat_us / stat_reads / 1000));
				if (n > 0) write(1, line, n < (int)sizeof(line) ? n : (int)sizeof(line) - 1);
			}
			stat_bytes = stat_us = stat_reads = 0;
			stat_last = gettime();
		}

		LWP_MutexLock(state);
		if (gen == generation) {
			if (ret > 0) {
				memcpy(ring + pos * SECTOR, chunk, ret * SECTOR);
				count += ret;
			}
			if (ret < n)
				active = 0; // the end of the disc or file, or an error: wait for the next read
		}
		LWP_MutexUnlock(state);
	}
	return NULL;
}

static int setup(void)
{
	if (ready)
		return ring != NULL;
	ready = 1;
	ring = global_buffer ? global_buffer + GLOBAL_BUFFER_SIZE - RING * SECTOR : NULL;
	chunk = memalign(32, CHUNK * SECTOR);
	if (!ring || !chunk) {
		free(chunk);
		ring = NULL;
		chunk = NULL;
		return 0; // no reading ahead: the drive as before
	}
	if (state == LWP_MUTEX_NULL)
		LWP_MutexInit(&state, false);
	if (drive == LWP_MUTEX_NULL)
		LWP_MutexInit(&drive, false);
	if (thread == LWP_THREAD_NULL)
		LWP_CreateThread(&thread, reader, NULL, stack, sizeof(stack), 60);
	printf("dvd: reading ahead, %d KB\n", RING * SECTOR / 1024);
	return 1;
}

/* The drive: blocks read, or -1 (DI_ReadDVD wants an aligned buffer) */
static int disc_fetch(void *src, void *buffer, int blocks, int lba)
{
	(void)src;
	return DI_ReadDVD(buffer, blocks, lba) < 0 ? -1 : blocks;
}

/* The source straight, as before (into an aligned buffer). */
static int direct(ra_fetch_t f, void *src, void *buffer, int blocks, int lba)
{
	void *bfr = memalign(32, blocks * SECTOR);
	int ret;
	if (!bfr)
		return -1;
	if (drive != LWP_MUTEX_NULL)
		LWP_MutexLock(drive);
	ret = f(src, bfr, blocks, lba);
	if (drive != LWP_MUTEX_NULL)
		LWP_MutexUnlock(drive);
	if (ret > 0)
		memcpy(buffer, bfr, ret * SECTOR);
	free(bfr);
	return ret;
}

/* Copies [lba, lba+blocks) from the ring (the caller holds state) and drops
 * what is before lba. */
static void take(void *buffer, int blocks, int lba)
{
	int skip = lba - start_lba, i;
	head = (head + skip) % RING;
	count -= skip;
	start_lba = lba;
	for (i = 0; i < blocks; i++)
		memcpy((u8 *)buffer + i * SECTOR, ring + ((head + i) % RING) * SECTOR, SECTOR);
}

int ra_read(ra_fetch_t f, void *src, void *buffer, int blocks, int lba)
{
	unsigned waited = 0;
	if (blocks <= 0 || blocks > RING / 2 || lba < 0 || !setup())
		return direct(f, src, buffer, blocks, lba);
	LWP_MutexLock(state);
	for (;;) {
		if (active && src == source && lba >= start_lba && lba + blocks <= start_lba + RING) {
			if (lba + blocks <= start_lba + count) {
				take(buffer, blocks, lba);
				LWP_MutexUnlock(state);
				return blocks;
			}
			if (waited < WAIT_MS) {
				// on its way: the thread is reading it
				LWP_MutexUnlock(state);
				usleep(1000);
				waited++;
				LWP_MutexLock(state);
				continue;
			}
		}
		break;
	}
	// a jump, another source, nothing ahead yet, or the thread too slow:
	// read it now and start the ring again after it
	generation++;
	fetch = f;
	source = src;
	start_lba = lba + blocks;
	count = 0;
	head = 0;
	active = 1;
	LWP_MutexUnlock(state);
	return direct(f, src, buffer, blocks, lba);
}

int di_ra_read(void *buffer, int blocks, int lba)
{
	int ret = ra_read(disc_fetch, NULL, buffer, blocks, lba);
	return ret < blocks ? -1 : ret; // the drive: all or nothing, as before
}

/* A file closed: if the ring reads from it, it stops (the thread is not in
   the middle of a read when this returns) */
void ra_forget(void *src)
{
	int mine;
	if (!ready || !src || state == LWP_MUTEX_NULL)
		return;
	LWP_MutexLock(state);
	mine = source == src;
	LWP_MutexUnlock(state);
	if (mine)
		di_ra_stop();
}

void di_ra_stop(void)
{
	if (!ready)
		return;
	if (state != LWP_MUTEX_NULL)
		LWP_MutexLock(state);
	active = 0;
	generation++;
	if (state != LWP_MUTEX_NULL)
		LWP_MutexUnlock(state);
	if (drive != LWP_MUTEX_NULL)
		LWP_MutexLock(drive); // the thread is not in the middle of a read
	if (state != LWP_MUTEX_NULL)
		LWP_MutexLock(state);
	free(chunk); // the ring is the cache's buffer again: nothing to give back
	ring = NULL;
	chunk = NULL;
	source = NULL;
	ready = 0;
	count = 0;
	if (state != LWP_MUTEX_NULL)
		LWP_MutexUnlock(state);
	if (drive != LWP_MUTEX_NULL)
		LWP_MutexUnlock(drive);
}
