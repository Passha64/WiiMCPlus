/****************************************************************************
 * heapcheck.c - diagnostics for the MEM1 malloc heap (libogc2: dlmalloc 2.8)
 *
 * Walks the heap chunk by chunk, from a block allocated at startup up to the
 * current program break, and checks that every chunk header is consistent.
 * It never dereferences anything outside the heap range, so a damaged heap is
 * reported instead of crashing. The first damage found is written to
 * exit_log.txt with the phase it was found in and the bytes around it: what
 * was written over the header usually tells who wrote it.
 ***************************************************************************/
#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ogc/machine/processor.h>
#include <ogc/lwp_watchdog.h>
#include "../main/appfiles.h" // AppFilePath

extern unsigned char __bss_end[];  // end of the program's static data (linker)

extern int WiiDebugLevel(void);

// written to heap_log.txt in the app folder (and to the message log)
static void ExitLog(const char *line)
{
	char path[1100];
	FILE *f;
	printf("%s\n", line);
	if(!AppFilePath(APPFILE_HEAP_LOG, path, sizeof(path)))
		return;
	f = fopen(path, "a");
	if(!f)
		return;
	fprintf(f, "%s\r\n", line);
	fclose(f);
}

static const char *heap_last_ok = "start";
static u64 heap_last_ok_time = 0;

// dlmalloc chunk: [prev_foot][head = size | CINUSE(2) | PINUSE(1)] [payload...]
#define PINUSE_BIT  1u
#define CINUSE_BIT  2u
#define FLAG_BITS   7u
#define FENCEPOST   (PINUSE_BIT | CINUSE_BIT | sizeof(size_t))

static unsigned char *heap_first = NULL; // chunk of the probe block
static int freed_reported = 0;

// an address a free list can hold: MEM1 or MEM2, 8-byte aligned
static int heap_ptr_ok(size_t a)
{
	if(a & 7)
		return 0;
	return (a >= 0x80000000 && a < 0x81800000) || (a >= 0x90000000 && a < 0x94000000);
}
static int heap_reported = 0;
static unsigned heap_checks = 0;
static unsigned heap_last_count = 0;
static unsigned heap_last_end = 0;

void HeapCheckInit(void)
{
	void *probe = malloc(16);
	if(probe)
		heap_first = (unsigned char *)probe - 2*sizeof(size_t);
	// keep the probe allocated: its chunk is our fixed starting point
}

static void log_bytes(const char *what, unsigned char *p, unsigned char *lo, unsigned char *hi)
{
	char line[200];
	int n = 0, i;
	n += sprintf(line + n, "   %s %08x:", what, (unsigned)p);
	for(i = 0; i < 32; i++)
	{
		if(p + i < lo || p + i >= hi) { n += sprintf(line + n, " .."); continue; }
		n += sprintf(line + n, " %02x", p[i]);
	}
	ExitLog(line);

	// the same bytes as text: strings left by the culprit are easy to spot
	n = sprintf(line, "   %s text: ", what);
	for(i = 0; i < 32; i++)
	{
		unsigned char c = (p + i < lo || p + i >= hi) ? '.' : p[i];
		line[n++] = (c >= 32 && c < 127) ? c : '.';
	}
	line[n] = 0;
	ExitLog(line);
}

// one walk of the heap; report = 0: just say whether it looks fine
static int HeapCheckOnce(const char *phase, int report)
{
	unsigned char *p, *prev = NULL, *end;
	size_t head, size, prevsize = 0;
	unsigned count = 0;
	u32 level;
	char msg[200];
	int ok = 1;

	if(report)
		heap_checks++;

	_CPU_ISR_Disable(level); // no thread switch while walking (single core)
	end = (unsigned char *)sbrk(0);
	// libogc2's sbrk moves on to MEM2 when MEM1 is used up: the heap is then
	// split in two segments; only walk the one our probe block is in (MEM1)
	if((((unsigned)end) & 0xF0000000) != (((unsigned)heap_first) & 0xF0000000))
		end = (unsigned char *)((((unsigned)heap_first) & 0xF0000000) | 0x01800000);
	p = heap_first;

	while(p + 2*sizeof(size_t) <= end)
	{
		head = ((size_t *)p)[1];
		if(head == FENCEPOST)
			break; // end of the segment
		size = head & ~FLAG_BITS;

		// (compared as a length: a garbage size wrapped p + size around 4 GB
		// and the damage was taken for a valid chunk)
		if(size < 16 || (size & 7) || size > (size_t)(end - p))
		{
			// the top chunk reaches (almost) the break: a size that ends right
			// there is the last chunk, not damage
			if(size >= 16 && !(size & 7) && size <= (size_t)(end - p) + 64)
				break;
			ok = 0;
			break;
		}

		// a free block keeps the addresses of its neighbours in the free list
		// in its first bytes: data there means someone wrote into memory
		// after freeing it (dlmalloc then crashes in malloc: "Program"
		// exception in tmalloc_small). The big free reserve at the end and a
		// block just split from it may hold anything: skip the last 64 KB
		if(0 && // off: false alarms, see below
			!(((size_t *)(p + size))[1] & PINUSE_BIT) && size >= 32 &&
			p + size + 65536 < end && !freed_reported)
		{
			size_t fd = ((size_t *)p)[2], bk = ((size_t *)p)[3];
			if(!heap_ptr_ok(fd) || !heap_ptr_ok(bk))
			{
				freed_reported = 1;
				sprintf(msg, "FREED BLOCK OVERWRITTEN (found at: %s): block %08x size %u fd %08x bk %08x",
					phase, (unsigned)(p + 2*sizeof(size_t)), (unsigned)size, (unsigned)fd, (unsigned)bk);
				_CPU_ISR_Restore(level);
				ExitLog(msg);
				sprintf(msg, "   last check without damage: %s, %u ms before", heap_last_ok,
					(unsigned)ticks_to_millisecs(diff_ticks(heap_last_ok_time, gettime())));
				ExitLog(msg);
				log_bytes("data", p + 2*sizeof(size_t), heap_first, end);
				log_bytes("more", p + 2*sizeof(size_t) + 32, heap_first, end);
				_CPU_ISR_Disable(level);
			}
		}

		{
			unsigned char *next = p + size;
			if(next + 2*sizeof(size_t) <= end)
			{
				size_t nhead = ((size_t *)next)[1];
				if(!(head & CINUSE_BIT))
				{
					size_t nsize = nhead & ~FLAG_BITS;

					// the top chunk (big free reserve at the end of the segment)
					// is followed by its foot: a small size with no flag bits
					// (TOP_FOOT_SIZE), or, for an older segment, by the segment
					// record (small, in use) and a fencepost
					if(nhead == nsize && nsize >= 16 && nsize <= 256)
						break; // current top: end of the segment
					if((nhead & PINUSE_BIT) && nsize >= 16 && nsize <= 256 &&
						next + nsize + 2*sizeof(size_t) <= end &&
						((size_t *)(next + nsize))[1] == FENCEPOST)
						break; // old segment end

					// an ordinary free chunk: the next one must say "previous is
					// free" and carry our size in its prev_foot
					if((nhead & PINUSE_BIT) || ((size_t *)next)[0] != size)
						{ ok = 0; break; }
				}
				else if(nhead != FENCEPOST && !(nhead & PINUSE_BIT))
				{
					ok = 0; // in use, but the next chunk thinks we are free
					break;
				}
			}
		}

		prev = p;
		prevsize = size;
		p += size;
		count++;
		if(count > 2000000) break; // never loop forever
	}
	_CPU_ISR_Restore(level);
	heap_last_count = count;
	heap_last_end = (unsigned)end;

	if(ok)
	{
		heap_last_ok = phase;
		heap_last_ok_time = gettime();
		return 1;
	}
	if(!report)
		return 0;

	// confirm once (a thread could have been inside malloc when we stopped it)
	usleep(2000);
	heap_reported = 1; // avoid recursion through ExitLog -> malloc
	{
		// re-walk quickly to see if the same chunk is still bad
		int still = 0;
		unsigned char *q = heap_first;
		_CPU_ISR_Disable(level);
		end = (unsigned char *)sbrk(0);
		while(q + 2*sizeof(size_t) <= end && q <= p)
		{
			size_t h = ((size_t *)q)[1], s = h & ~FLAG_BITS;
			if(q == p) { still = (h == ((size_t *)p)[1]); break; }
			if(s < 16 || (s & 7) || s > (size_t)(end - q)) { still = 1; break; }
			q += s;
		}
		_CPU_ISR_Restore(level);
		if(!still)
		{
			heap_reported = 0; // was a transient state, keep checking
			return 1;
		}
	}

	sprintf(msg, "HEAP DAMAGED (found at: %s, check #%u, chunk #%u)", phase, heap_checks, count);
	ExitLog(msg);
	sprintf(msg, "   last check without damage: %s, %u ms before", heap_last_ok,
		(unsigned)ticks_to_millisecs(diff_ticks(heap_last_ok_time, gettime())));
	ExitLog(msg);
	sprintf(msg, "   bad chunk %08x head %08x prev_foot %08x | previous chunk %08x size %u",
		(unsigned)p, (unsigned)((size_t *)p)[1], (unsigned)((size_t *)p)[0], (unsigned)prev, (unsigned)prevsize);
	ExitLog(msg);
	if(prev)
		log_bytes("prev", prev + 2*sizeof(size_t), heap_first, end);
	log_bytes("before", p - 32, heap_first, end);
	log_bytes("bad", p, heap_first, end);
	log_bytes("after", p + 32, heap_first, end);
	return 0;
}

// returns 1 if the heap looks fine, 0 if damage was found (logged once).
// A thread stopped in the middle of malloc/free leaves the heap half updated
// for a moment (a free block whose neighbour doesn't know it yet): damage is
// reported only if it is still there after giving the other threads time to
// finish, three walks in a row.
// (The check of the free list pointers inside free blocks is off: dlmalloc
// keeps one free block out of the lists, the "designated victim", whose
// pointers are old data - it was reported as "FREED BLOCK OVERWRITTEN".)
int HeapCheck(const char *phase)
{
	int i;
	if(!heap_first || heap_reported || WiiDebugLevel() != 4) // 5 is the no-pointer mode, not a deeper level
		return 1;
	for(i = 0; i < 2; i++)
	{
		if(HeapCheckOnce(phase, 0))
		{
			heap_checks++;
			return 1;
		}
		usleep(10000);
	}
	return HeapCheckOnce(phase, 1);
}

// one line for the log: how many checks ran and whether damage was found
void HeapCheckSummary(void)
{
	char msg[120];
	sprintf(msg, "heap: %u checks, %s (walked %08x-%08x, %u blocks)", heap_checks,
		heap_reported ? "DAMAGE FOUND (see above)" : "no damage found",
		(unsigned)heap_first, heap_last_end, heap_last_count);
	ExitLog(msg);
}

/****************************************************************************
 * HeapChunkOk - checks the header and the footer (the word right after the
 * block, since fix128) of one malloc'd block before freeing it. Damage in
 * either makes free() crash (DSI or Program in mspace_free). Returns 0 and
 * writes what is around it to heap_log.txt (with any diagnostics level) when
 * the header is not valid: the caller then keeps the block instead of
 * freeing it. Works at every diagnostics level.
 ***************************************************************************/
static int chunk_reports = 0;

// libogc2's dlmalloc is built with FOOTERS: the word right after an in-use
// block (the next chunk's prev_foot) holds the heap's id, the same for every
// block. free() checks it and crashes in mspace_free (DSI or Program) when
// something wrote past the end of the block. The probe block of
// HeapCheckInit() is still in use, so its footer is the right value.
static size_t reference_footer(void)
{
	size_t psize = ((size_t *)heap_first)[1] & ~FLAG_BITS;
	return *(size_t *)(heap_first + psize);
}

// the structure that holds the pointer (e.g. the connection data): its block
// header and first 64 bytes. If the structure itself was freed and reused,
// its header shows it (in-use bit off, other size) and the bytes show what
// was written over it.
static void log_owner(const void *owner)
{
	unsigned char *o = (unsigned char *)owner;
	unsigned char *lo, *hi;
	char msg[120];

	if(!o)
		return;
	// the owner's own memory, not the block's: a MEM1 structure can hold a MEM2
	// block (fix148 printed ".." for such an owner)
	if((unsigned)o >= 0x90000000 && (unsigned)o < 0x94000000)
	{
		lo = (unsigned char *)0x90000000;
		hi = (unsigned char *)0x94000000;
	}
	else
	{
		lo = (unsigned char *)0x80000000;
		hi = (unsigned char *)0x81800000;
	}
	snprintf(msg, sizeof(msg), "   held in the structure at %08x (its block header first):", (unsigned)o);
	ExitLog(msg);
	log_bytes("owner-8", o - 2*sizeof(size_t), lo, hi);
	log_bytes("owner", o, lo, hi);
	log_bytes("owner+32", o + 32, lo, hi);
}

int HeapChunkOkIn(void *mem, const char *where, const void *owner)
{
	unsigned char *c, *lo, *hi, *next = NULL;
	size_t head, size, nhead, foot = 0, ref = 0;
	char msg[200];

	if(!mem || !heap_first)
		return 1;

	c = (unsigned char *)mem - 2*sizeof(size_t);
	// the MEM1 heap starts after the program's static data; blocks freed before
	// the probe (heap_first) can be handed out again below it (fix147)
	lo = __bss_end;
	hi = (unsigned char *)((((unsigned)heap_first) & 0xF0000000) | 0x01800000); // end of MEM1
	// MEM2 (0x90000000-0x93ffffff): the same heap goes on there when MEM1 is
	// full, with the same block format and footer value, so it is checked the
	// same way (fix146: a DLNA/http buffer at 9000fa40 with its header
	// overwritten by 3fa6c918 crashed in free(), it was let through before)
	if((unsigned)mem >= 0x90000000 && (unsigned)mem < 0x94000000)
	{
		lo = (unsigned char *)0x90000000;
		hi = (unsigned char *)0x94000000;
	}
	if(c < lo || c + 2*sizeof(size_t) > hi)
	{
		// anywhere else it is not a block of ours at all: free() would crash
		// reading its header (DSI in mspace_free; fix135, a DLNA video with
		// the pointer 3fa63cc0 in the connection data)
		if(chunk_reports++ < 5 && WiiDebugLevel() >= 1)
		{
			snprintf(msg, sizeof(msg), "NOT A HEAP POINTER before free (%s): %08x, not freed",
				where, (unsigned)mem);
			ExitLog(msg);
			log_owner(owner);
			snprintf(msg, sizeof(msg), "   last heap check without damage: %s, %u ms before", heap_last_ok,
				(unsigned)ticks_to_millisecs(diff_ticks(heap_last_ok_time, gettime())));
			ExitLog(msg);
		}
		else
			printf("heap: %08x is not a heap pointer (%s), not freed\n", (unsigned)mem, where);
		return 0;
	}

	head = ((size_t *)c)[1];
	size = head & ~FLAG_BITS;
	if((head & CINUSE_BIT) && size >= 16 && !(size & 7) && size <= (size_t)(hi - c))
	{
		next = c + size;
		if(next + 2*sizeof(size_t) > hi)
			return 1;
		nhead = ((size_t *)next)[1];
		foot = ((size_t *)next)[0];
		ref = reference_footer();
		// footer value known only for MEM1 (see chunk_problem)
		if((nhead & PINUSE_BIT) && (foot == ref || lo != __bss_end))
			return 1; // looks fine
	}

	if(chunk_reports++ < 5 && WiiDebugLevel() >= 1)
	{
		sprintf(msg, "BAD BLOCK HEADER before free (%s): block %08x head %08x prev_foot %08x",
			where, (unsigned)mem, (unsigned)head, (unsigned)((size_t *)c)[0]);
		ExitLog(msg);
		if(next)
		{
			// the end of the block: what was written past it usually tells who
			sprintf(msg, "   footer %08x (expected %08x), next head %08x",
				(unsigned)foot, (unsigned)ref, (unsigned)((size_t *)next)[1]);
			ExitLog(msg);
			log_bytes("end-32", next - 32, lo, hi);
			log_bytes("end", next, lo, hi);
		}
		sprintf(msg, "   last heap check without damage: %s, %u ms before", heap_last_ok,
			(unsigned)ticks_to_millisecs(diff_ticks(heap_last_ok_time, gettime())));
		ExitLog(msg);
		log_bytes("-64", c - 64, lo, hi);
		log_bytes("-32", c - 32, lo, hi);
		log_bytes("hdr", c, lo, hi);
		log_owner(owner);
	}
	else
		printf("heap: bad block header %08x (%s), not freed\n", (unsigned)mem, where);
	return 0;
}

int HeapChunkOk(void *mem, const char *where)
{
	return HeapChunkOkIn(mem, where, NULL);
}

/****************************************************************************
 * __wrap_free - every free() of the program comes here first (the Makefile
 * links with --wrap,free): ours, MPlayer's and libogc2's.
 *
 * fix146 logs showed buffers of http connections, made by malloc(), inside
 * memb_mem_pool_pbufs: the static pool of the Bluetooth stack (wiimote
 * data). malloc can only hand out such an address if somebody freed a
 * pointer into that pool before: dlmalloc then took the static memory for
 * a free block, and the Bluetooth stack and our code have shared it since
 * (wiimote floats over heap headers, a byte of the file name changed with
 * no CPU store). Such a free() is refused here and its caller is kept, to
 * be logged by HeapLogBadFrees() from the GUI thread (free() may run in a
 * callback where writing to the SD card is not allowed).
 ***************************************************************************/
void __real_free(void *p);
void *__real_realloc(void *p, size_t size);

// why a free() was refused
#define BAD_STATIC  1 // a pointer into the program's static memory (code, data, bss)
#define BAD_HEADER  2 // the block header is not that of a block in use
#define BAD_FOOTER  3 // the word after the block was overwritten (the block overflowed)

#define BAD_FREES 8
static volatile struct { void *p; void *from; int why; unsigned head; } bad_free[BAD_FREES];
static volatile int bad_free_count = 0;  // seen (only the first BAD_FREES kept)
static int bad_free_logged = 0;

// silent check of a block about to be freed (no logging: free() may run where
// writing to the SD card is not allowed). 0 = fine or can't judge.
static int chunk_problem(void *mem, unsigned *headOut)
{
	unsigned a = (unsigned)mem;
	unsigned char *c, *lo, *hi, *next;
	size_t head, size;

	*headOut = 0;
	if(a >= 0x80000000 && a < (unsigned)__bss_end)
		return BAD_STATIC;
	if(!heap_first)
		return 0; // before HeapCheckInit(): nothing to compare with
	if(a >= 0x90000000 && a < 0x94000000)
	{
		lo = (unsigned char *)0x90000000;
		hi = (unsigned char *)0x94000000;
	}
	else
	{
		lo = __bss_end;
		hi = (unsigned char *)0x81800000;
	}
	c = (unsigned char *)mem - 2*sizeof(size_t);
	if(c < lo || c + 2*sizeof(size_t) > hi)
		return 0; // not MEM1/MEM2 heap memory as we know it: let free() decide
	head = ((size_t *)c)[1];
	*headOut = head;
	size = head & ~FLAG_BITS;
	if(!(head & CINUSE_BIT) || size < 16 || (size & 7) || size > (size_t)(hi - c))
		return BAD_HEADER;
	next = c + size;
	if(next + 2*sizeof(size_t) > hi)
		return 0;
	if(!(((size_t *)next)[1] & PINUSE_BIT))
		return BAD_FOOTER; // the next block says this one is free: its size or the next header is wrong
	// the footer value is known only for MEM1 (the probe block is there): MEM2
	// may belong to another malloc space with another value
	if(lo == __bss_end && ((size_t *)next)[0] != reference_footer())
		return BAD_FOOTER;
	return 0;
}

static void keep_bad_free(void *p, void *from, int why, unsigned head)
{
	int n = bad_free_count;
	if(n < BAD_FREES)
	{
		bad_free[n].p = p;
		bad_free[n].from = from;
		bad_free[n].why = why;
		bad_free[n].head = head;
	}
	bad_free_count = n + 1;
}

void __wrap_free(void *p)
{
	unsigned head;
	int why;

	if(!p)
		return;
	why = chunk_problem(p, &head);
	if(why)
	{
		// not freed: static memory would be handed out by malloc, a damaged
		// block would crash mspace_free (DSI or Program)
		keep_bad_free(p, __builtin_return_address(0), why, head);
		return;
	}
	__real_free(p);
}

static int static_memory(void *p);
static void keep_bad_alloc(void *p, void *from, size_t size);

// realloc() frees the old block as well (fix148); the new one is checked like malloc's (fix149)
void *__wrap_realloc(void *p, size_t size)
{
	unsigned head;
	int why;

	if(p && (why = chunk_problem(p, &head)) != 0)
	{
		keep_bad_free(p, __builtin_return_address(0), why, head);
		return NULL; // the old block is kept; the caller sees an allocation failure
	}
	{
		void *q = __real_realloc(p, size);
		if(static_memory(q))
		{
			// the old block is gone already (moved): keep the bad one, give a new one
			keep_bad_alloc(q, __builtin_return_address(0), size);
			return NULL;
		}
		return q;
	}
}

/****************************************************************************
 * __wrap_malloc, __wrap_calloc, __wrap_memalign - the other side (fix149).
 *
 * fix148 logs: an http buffer at 810087a0, inside the Bluetooth pool, and no
 * refused free(). Every free() of the program, libc's included (_free_r),
 * goes through __wrap_free, so the pool address did not get into malloc's
 * lists by being freed: a free block's list pointer was overwritten with it
 * (somebody writing into memory after freeing it). Such a block is never
 * given to the caller: it is kept (not freed, the pool stays the Bluetooth
 * stack's), recorded, and malloc is asked again.
 ***************************************************************************/
void *__real_malloc(size_t size);
void *__real_calloc(size_t n, size_t size);
void *__real_memalign(size_t align, size_t size);

#define BAD_ALLOCS 8
static volatile struct { void *p; void *from; unsigned size; } bad_alloc[BAD_ALLOCS];
static volatile int bad_alloc_count = 0;
static int bad_alloc_logged = 0;

static int static_memory(void *p)
{
	unsigned a = (unsigned)p;
	return a >= 0x80000000 && a < (unsigned)__bss_end;
}

static void keep_bad_alloc(void *p, void *from, size_t size)
{
	int n = bad_alloc_count;
	if(n < BAD_ALLOCS)
	{
		bad_alloc[n].p = p;
		bad_alloc[n].from = from;
		bad_alloc[n].size = size;
	}
	bad_alloc_count = n + 1;
}

// a few attempts: the damaged list may hold more than one bad address
#define ALLOC_TRIES 8

void *__wrap_malloc(size_t size)
{
	int i;
	void *p = NULL;
	for(i = 0; i < ALLOC_TRIES; i++)
	{
		p = __real_malloc(size);
		if(!static_memory(p))
			return p;
		keep_bad_alloc(p, __builtin_return_address(0), size);
	}
	return NULL;
}

void *__wrap_calloc(size_t n, size_t size)
{
	int i;
	void *p = NULL;
	for(i = 0; i < ALLOC_TRIES; i++)
	{
		p = __real_calloc(n, size);
		if(!static_memory(p))
			return p;
		keep_bad_alloc(p, __builtin_return_address(0), n * size);
	}
	return NULL;
}

void *__wrap_memalign(size_t align, size_t size)
{
	int i;
	void *p = NULL;
	for(i = 0; i < ALLOC_TRIES; i++)
	{
		p = __real_memalign(align, size);
		if(!static_memory(p))
			return p;
		keep_bad_alloc(p, __builtin_return_address(0), size);
	}
	return NULL;
}

// writes the refused frees to heap_log.txt and the message log. Called by the
// GUI thread a few times a second and by the MPlayer thread during a video
// (the GUI is stopped then), and before the error log is saved.
void HeapLogBadFrees(void)
{
	static const char *reason[] = { "", "static memory", "bad block header", "block overflowed (footer)" };
	char msg[200];
	int n = bad_free_count;

	while(bad_free_logged < n && bad_free_logged < BAD_FREES)
	{
		int i = bad_free_logged++;
		snprintf(msg, sizeof(msg), "FREE REFUSED (%s): %08x head %08x, called from %08x (addr2line on the ELF)",
			reason[bad_free[i].why], (unsigned)bad_free[i].p, bad_free[i].head, (unsigned)bad_free[i].from);
		ExitLog(msg);
	}
	if(n > BAD_FREES && bad_free_logged == BAD_FREES)
	{
		bad_free_logged++;
		ExitLog("   (more refused frees, not kept)");
	}

	n = bad_alloc_count;
	while(bad_alloc_logged < n && bad_alloc_logged < BAD_ALLOCS)
	{
		int i = bad_alloc_logged++;
		snprintf(msg, sizeof(msg), "MALLOC GAVE STATIC MEMORY: %08x (%u bytes), called from %08x; not used, asked again",
			(unsigned)bad_alloc[i].p, bad_alloc[i].size, (unsigned)bad_alloc[i].from);
		ExitLog(msg);
		if(i == 0)
		{
			snprintf(msg, sizeof(msg), "   last heap check without damage: %s, %u ms before", heap_last_ok,
				(unsigned)ticks_to_millisecs(diff_ticks(heap_last_ok_time, gettime())));
			ExitLog(msg);
		}
	}
	if(n > BAD_ALLOCS && bad_alloc_logged == BAD_ALLOCS)
	{
		bad_alloc_logged++;
		ExitLog("   (more static memory from malloc, not kept)");
	}
}

