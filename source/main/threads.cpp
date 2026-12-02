/****************************************************************************
 * WiiMC+
 *
 * threads.cpp
 * See threads.h and docs/THREADS.md.
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <unistd.h>
#include <ogc/lwp_watchdog.h>

#include "threads.h"

static volatile int made = 0;

// the names of the threads made, for the log (DrawCheckThread)
#define NAMES 24
static struct { lwp_t t; const char *name; } names[NAMES];

static void NameAdd(lwp_t t, const char *name)
{
	for(int i = 0; i < NAMES; i++)
		if(names[i].t == LWP_THREAD_NULL || names[i].t == t) { names[i].t = t; names[i].name = name; return; }
}

static void NameRemove(lwp_t t)
{
	for(int i = 0; i < NAMES; i++)
		if(names[i].t == t) { names[i].t = LWP_THREAD_NULL; names[i].name = NULL; }
}

const char *ThreadNameOf(lwp_t t)
{
	for(int i = 0; i < NAMES; i++)
		if(names[i].t == t && names[i].name) return names[i].name;
	return NULL;
}

int ThreadStart(lwp_t *t, const char *name, void *(*fn)(void *), void *arg,
	void *stack, u32 stackSize, u8 prio)
{
	int r = LWP_CreateThread(t, fn, arg, stack, stackSize, prio);
	if(r < 0)
	{
		*t = LWP_THREAD_NULL;
		printf("threads: \"%s\" could not be made (%d made, the Wii has room for 16)\n", name, made);
	}
	else
	{
		made++;
		NameAdd(*t, name);
	}
	return r;
}

void ThreadJoin(lwp_t *t)
{
	if(*t == LWP_THREAD_NULL)
		return;
	LWP_JoinThread(*t, NULL);
	NameRemove(*t);
	*t = LWP_THREAD_NULL;
	made--;
}

int ThreadsMade(void) { return made; }

/****************************************************************************
 * The watch: one thread for the periodic checks
 ***************************************************************************/
#define WATCH_TASKS 8
static struct { const char *name; WatchTask task; int period; u64 last; } tasks[WATCH_TASKS];
static volatile int taskCount = 0;
static volatile bool watchRun = false;
static lwp_t watchThread = LWP_THREAD_NULL;
static u8 watchStack[24*1024] ATTRIBUTE_ALIGN(32);
static mutex_t watchLock = LWP_MUTEX_NULL;

static void *WatchThread(void *arg)
{
	while(watchRun)
	{
		usleep(100 * 1000);
		u64 now = gettime();
		for(int i = 0; i < taskCount && watchRun; i++)
		{
			if(!tasks[i].task || diff_msec(tasks[i].last, now) < (u32)tasks[i].period)
				continue;
			tasks[i].last = now;
			if(!tasks[i].task())
			{
				printf("watch: \"%s\" done\n", tasks[i].name);
				tasks[i].task = NULL;
			}
		}
	}
	return NULL;
}

void WatchAdd(const char *name, WatchTask task, int periodMs)
{
	u32 level = IRQ_Disable();
	if(watchLock == LWP_MUTEX_NULL)
		LWP_MutexInit(&watchLock, false);
	IRQ_Restore(level);
	LWP_MutexLock(watchLock);
	int i;
	// already watched: once is enough (user's log 02/12: "player state" was
	// added at every return to the menu, the table filled up and other tasks,
	// like "network try", would have found no room)
	for(i = 0; i < taskCount; i++)
		if(tasks[i].task == task)
			break;
	if(i < taskCount)
	{
		LWP_MutexUnlock(watchLock);
		return;
	}
	for(i = 0; i < taskCount && tasks[i].task; i++);
	if(i < WATCH_TASKS)
	{
		tasks[i].name = name;
		tasks[i].period = periodMs < 100 ? 100 : periodMs;
		tasks[i].last = gettime();
		tasks[i].task = task; // last: the thread may look at it now
		if(i == taskCount)
			taskCount++;
	}
	else
		printf("watch: no room for \"%s\"\n", name);
	if(watchThread == LWP_THREAD_NULL && !watchRun)
	{
		watchRun = true;
		if(ThreadStart(&watchThread, "watch", WatchThread, NULL, watchStack, sizeof(watchStack), 80) < 0)
			watchRun = false;
	}
	LWP_MutexUnlock(watchLock);
}

void WatchStop(void)
{
	if(watchThread == LWP_THREAD_NULL)
		return;
	watchRun = false;
	ThreadJoin(&watchThread);
}
