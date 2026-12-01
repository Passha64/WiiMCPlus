/****************************************************************************
 * WiiMC
 * netcancel.h
 *
 * B pressed while a network folder is being read (DLNA, FTP): the waits of
 * that one thread give up at once instead of running to their timeouts.
 * Only the thread that called NetCancel_Begin() is stopped: a song read
 * from the same server by the MPlayer thread goes on (fix299).
 ***************************************************************************/

#ifndef _NETCANCEL_H_
#define _NETCANCEL_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>

void NetCancel_Begin(void);   // this thread starts a wait that B may stop
void NetCancel_End(void);     // done (also clears a request)
void NetCancel_Request(void); // B: stop the wait (any thread)
bool NetCancel_Now(void);     // in the network loops: give up now?
bool NetCancel_Mine(void);    // this thread's wait is the one B may stop
// called by NetCancel_Request (any thread), for a wait inside a library that
// can't look at NetCancel_Now: SMB closes the socket it waits on
void NetCancel_SetHook(void (*fn)(void));

#ifdef __cplusplus
}
#endif

#endif
