/****************************************************************************
 * WiiMC+
 * appfiles.cpp - the files of WiiMC+ in its own folder (see appfiles.h)
 ***************************************************************************/
#include <stdio.h>

#include "appfiles.h"

extern char appPath[]; // wiimc.cpp, set by devices.cpp at start-up

extern "C" int AppFolderKnown(void)
{
	return appPath[0] != 0;
}

extern "C" int AppFilePath(const char *name, char *out, size_t len)
{
	if(!out || len == 0)
		return 0;
	out[0] = 0;
	if(!appPath[0] || !name)
		return 0;
	snprintf(out, len, "%s/%s", appPath, name);
	return 1;
}

extern "C" int AppFileIn(const char *dir, const char *name, char *out, size_t len)
{
	if(!out || len == 0)
		return 0;
	out[0] = 0;
	if(!appPath[0] || !dir || !name)
		return 0;
	snprintf(out, len, "%s/%s/%s", appPath, dir, name);
	return 1;
}

extern "C" int AppErrorLogPath(int n, char *out, size_t len)
{
	if(n <= 0)
		return AppFilePath(APPFILE_ERROR_LOG, out, len);
	char name[40];
	snprintf(name, sizeof(name), "wiimc_error_log_%d.txt", n);
	return AppFilePath(name, out, len);
}
