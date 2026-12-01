/****************************************************************************
 * WiiMC+
 *
 * threads.h
 * The threads manager (docs/THREADS.md). The Wii (libogc2) has room for 16
 * threads: every thread of WiiMC+ is made through ThreadStart, which says in
 * the log when one can't be made; and the small checks that run every so
 * often (network, a video that stopped, the start, the menu) are tasks of
 * one shared thread, the watch, instead of a thread each. Callable from C.
 ***************************************************************************/

#ifndef _THREADS_H_
#define _THREADS_H_

#include <stdbool.h>
#include <ogc/lwp.h>

#ifdef __cplusplus
extern "C" {
#endif

// LWP_CreateThread with a name: a failure is logged (and the thread is
// LWP_THREAD_NULL). Same result as LWP_CreateThread
int ThreadStart(lwp_t *t, const char *name, void *(*fn)(void *), void *arg,
	void *stack, u32 stackSize, u8 prio);
// LWP_JoinThread, and the place counted free again
void ThreadJoin(lwp_t *t);
int ThreadsMade(void); // made and not joined (diagnostics)
const char *ThreadNameOf(lwp_t t); // NULL: not made with ThreadStart (the main thread)

// a task of the watch: called every periodMs (at least 100 ms) from the
// watch thread; it must be quick. It returns false to stop being called
typedef bool (*WatchTask)(void);
void WatchAdd(const char *name, WatchTask task, int periodMs);
void WatchStop(void); // at exit: no task runs any more

#ifdef __cplusplus
}
#endif

#endif
