/****************************************************************************
 * WiiMC
 * netcancel.c
 *
 * See netcancel.h. A request counts only for the thread that registered the
 * wait: the DLNA and FTP code is also used by the MPlayer thread to read a
 * file, and that read must not be broken by B pressed in the menu.
 ***************************************************************************/

#include <ogcsys.h>

#include "netcancel.h"

static volatile lwp_t waitThread = LWP_THREAD_NULL;
static volatile bool requested = false;

void NetCancel_Begin(void)
{
	requested = false;
	waitThread = LWP_GetSelf();
}

void NetCancel_End(void)
{
	waitThread = LWP_THREAD_NULL;
	requested = false;
}

static void (*hook)(void) = NULL;

void NetCancel_SetHook(void (*fn)(void))
{
	hook = fn;
}

void NetCancel_Request(void)
{
	if(waitThread != LWP_THREAD_NULL)
	{
		requested = true;
		if(hook)
			hook();
	}
}

bool NetCancel_Mine(void)
{
	return waitThread != LWP_THREAD_NULL && LWP_GetSelf() == waitThread;
}

bool NetCancel_Now(void)
{
	return requested && waitThread != LWP_THREAD_NULL && LWP_GetSelf() == waitThread;
}
