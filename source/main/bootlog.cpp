/****************************************************************************
 * WiiMC+
 *
 * bootlog.cpp
 * Start-up diary (fix318): see bootlog.h.
 * Each step opens the file, adds one line and closes it: a hang right after
 * still leaves the line on the card (libfat writes a file out on close).
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#include <unistd.h> // usleep
#include <ogc/lwp_watchdog.h>

#include "bootlog.h"
#include "threads.h"

#define MAX_EARLY 24   // steps before the app folder is known

static u64 bootStart = 0;
static char early[MAX_EARLY][100];
static int earlyCount = 0;
static char path[1100] = "";
static bool open_ = false, ended = false;
static mutex_t lock = LWP_MUTEX_NULL;
static char current[100] = "";   // the last step, for the watch
static u64 currentAt = 0;
static void StartWatch();

static unsigned SinceStartMs()
{
	if(!bootStart)
		bootStart = gettime();
	return (unsigned)ticks_to_millisecs(gettime() - bootStart);
}

// lines that could not be written when they came (the file did not open):
// kept, with the reason, and written before the next line that can be
// (seen starting from a USB stick: for a while nothing could be written)
#define MAX_PENDING 40
static char pending[MAX_PENDING][160];
static int pendingCount = 0, pendingLost = 0;

static void Append(const char *line)
{
	FILE *fp = fopen(path, "a");
	if(!fp)
	{
		int e = errno;
		if(pendingCount < MAX_PENDING)
			snprintf(pending[pendingCount++], sizeof(pending[0]), "%s   [written late: the file did not open, errno %d %s]",
				line, e, strerror(e));
		else
			pendingLost++;
		return;
	}
	for(int i = 0; i < pendingCount; i++)
	{
		fputs(pending[i], fp);
		fputc('\n', fp);
	}
	if(pendingLost)
		fprintf(fp, "(%d more lines lost)\n", pendingLost);
	pendingCount = pendingLost = 0;
	fputs(line, fp);
	fputc('\n', fp);
	fclose(fp);
}

void BootNote(const char *fmt, ...)
{
	char what[140];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(what, sizeof(what), fmt, ap);
	va_end(ap);
	if(lock == LWP_MUTEX_NULL)
		LWP_MutexInit(&lock, false);
	LWP_MutexLock(lock);
	char line[160];
	snprintf(line, sizeof(line), "%6u ms    note: %s", SinceStartMs(), what);
	if(ended)
		; // the start is over: the error log has it
	else if(open_)
		Append(line);
	else if(earlyCount < MAX_EARLY)
		snprintf(early[earlyCount++], sizeof(early[0]), "%.99s", line);
	LWP_MutexUnlock(lock);
}

void BootStep(const char *what)
{
	if(ended)
		return;
	if(lock == LWP_MUTEX_NULL)
		LWP_MutexInit(&lock, false);
	LWP_MutexLock(lock);
	char line[100];
	snprintf(line, sizeof(line), "%6u ms  %s", SinceStartMs(), what);
	snprintf(current, sizeof(current), "%s", what);
	currentAt = gettime();
	printf("boot: %s\n", line);
	if(open_)
		Append(line);
	else if(earlyCount < MAX_EARLY)
		snprintf(early[earlyCount++], sizeof(early[0]), "%s", line);
	LWP_MutexUnlock(lock);
}

void BootLogOpen(const char *appFolder)
{
	if(open_ || ended || !appFolder || !appFolder[0])
		return;
	if(lock == LWP_MUTEX_NULL)
		LWP_MutexInit(&lock, false);
	LWP_MutexLock(lock);

	// the diary of the start before is kept: after a hang, that is the one
	char prev[1100];
	snprintf(path, sizeof(path), "%s/boot_log.txt", appFolder);
	snprintf(prev, sizeof(prev), "%s/boot_log_prev.txt", appFolder);
	remove(prev);
	rename(path, prev);

	FILE *fp = fopen(path, "w");
	if(fp)
	{
		time_t now = time(NULL);
		struct tm *t = localtime(&now);
		fprintf(fp, "WiiMC+ start of %04d-%02d-%02d %02d:%02d:%02d\n",
			t ? t->tm_year + 1900 : 0, t ? t->tm_mon + 1 : 0, t ? t->tm_mday : 0,
			t ? t->tm_hour : 0, t ? t->tm_min : 0, t ? t->tm_sec : 0);
		for(int i = 0; i < earlyCount; i++)
			fprintf(fp, "%s\n", early[i]);
		fclose(fp);
		open_ = true;
	}
	LWP_MutexUnlock(lock);
	StartWatch();
}

/****************************************************************************
 * The watch of the start (docs/WAITS.md): a step that takes more than 5 s
 * (a call into the Wii's system that does not return: the DVD drive, the
 * Wii Remotes, the USB storage...) gets a line every 5 s, "still after:
 * <the last step done>", while the card can still be written. A hang
 * leaves where it was and for how long
 ***************************************************************************/
// a task of the watch (main/threads.cpp), every 0.5 s, until the start is over
#ifdef WIIMC_BOOT_TAIL
// the lines printed after the start, kept here (no file in printf) and
// written by the watch every 0.5 s
#define TAIL_MS    60000
#define TAIL_LINES 64
static char tail[TAIL_LINES][160];
static int tailCount = 0, tailLost = 0;
static u64 endedAt = 0;
static mutex_t tailLock = LWP_MUTEX_NULL;

void BootTailLine(const char *text, int len)
{
	if(!ended || !open_ || tailLock == LWP_MUTEX_NULL)
		return;
	if(ticks_to_millisecs(gettime() - endedAt) > TAIL_MS)
		return;
	while(len > 0 && (text[len-1] == '\n' || text[len-1] == '\r'))
		len--;
	if(len <= 0)
		return;
	LWP_MutexLock(tailLock);
	if(tailCount < TAIL_LINES)
		snprintf(tail[tailCount++], sizeof(tail[0]), "%6u ms  | %.*s", SinceStartMs(), len > 140 ? 140 : len, text);
	else
		tailLost++;
	LWP_MutexUnlock(tailLock);
}

// the watch after the start: the lines to the file, "alive" every 5 s
static bool Tail()
{
	static char copy[TAIL_LINES][160];
	static unsigned saidAlive = 0;
	unsigned ms = (unsigned)ticks_to_millisecs(gettime() - endedAt);
	LWP_MutexLock(tailLock);
	int n = tailCount, lost = tailLost;
	memcpy(copy, tail, n * sizeof(tail[0]));
	tailCount = tailLost = 0;
	LWP_MutexUnlock(tailLock);
	LWP_MutexLock(lock);
	for(int i = 0; i < n; i++)
		Append(copy[i]);
	if(lost)
	{
		char l[64];
		snprintf(l, sizeof(l), "(%d lines lost: too many in 0.5 s)", lost);
		Append(l);
	}
	if(ms / 5000 != saidAlive)
	{
		saidAlive = ms / 5000;
		char l[64];
		snprintf(l, sizeof(l), "%6u ms  alive, %u s after the start", SinceStartMs(), ms / 1000);
		Append(l);
	}
	LWP_MutexUnlock(lock);
	return ms <= TAIL_MS + 1000;
}
#else
void BootTailLine(const char *, int) {}
#endif

static bool Watch()
{
	static unsigned said = 0;
#ifdef WIIMC_BOOT_TAIL
	if(ended)
		return Tail(); // the diagnostic build: a minute more
#endif
	if(ended)
		return false;
	if(!currentAt)
		return true;
	unsigned s = (unsigned)(ticks_to_millisecs(gettime() - currentAt) / 1000);
	if(s >= 5 && s / 5 != said)
	{
		said = s / 5;
		char line[100], what[100];
		LWP_MutexLock(lock);
		snprintf(what, sizeof(what), "%s", current);
		LWP_MutexUnlock(lock);
		snprintf(line, sizeof(line), "%6u ms  still nothing new %u s after: %s", SinceStartMs(), s, what);
		printf("boot: %s\n", line);
		LWP_MutexLock(lock);
		if(open_ && !ended)
			Append(line);
		LWP_MutexUnlock(lock);
	}
	else if(s < 5)
		said = 0;
	return true;
}

static void StartWatch()
{
	static bool started = false;
	if(!started && !ended)
		WatchAdd("start", Watch, 500);
	started = true;
}

static void StopWatch() {} // the task ends by itself (ended)

void BootLogEnd()
{
	{
		char t[64];
		snprintf(t, sizeof(t), "threads made: %d (room for 16)", ThreadsMade());
		BootStep(t);
	}
	BootStep("menu running: start over");
#ifdef WIIMC_BOOT_TAIL
	LWP_MutexInit(&tailLock, false);
	endedAt = gettime();
	BootStep("diagnostic build: what follows is printed after the start (a minute)");
#endif
	ended = true;
	StopWatch();
}
