/****************************************************************************
 * WiiMC+
 * safedir.c - making a folder without crashing (see safedir.h)
 ***************************************************************************/
#include <stdio.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/iosupport.h>

#include "safedir.h"

int SafeMkdir(const char *path, mode_t mode)
{
	if(!path || !path[0])
	{
		errno = EINVAL;
		return -1;
	}
	if(FindDevice(path) < 0) // the C library's mkdir would crash (see safedir.h)
	{
		printf("files: folder %s not made: its device is not mounted\n", path);
		errno = ENODEV;
		return -1;
	}
	return mkdir(path, mode);
}
