/****************************************************************************
 * WiiMC+
 * safedir.h - making a folder without crashing
 *
 * mkdir() of the Wii's C library (devkitPPC newlib) does not check that the
 * device of the path is registered: FindDevice() returns -1 and that is used
 * as an index, reading before the list of devices. Crash photographed on
 * 18/11 (DSI, DAR 0x74, r3 = -1, mode 0777, in RefreshMyLists after a video,
 * the device of the app folder missing for a moment while the device thread
 * mounted it again); the same crash had been seen with fix210. Every folder
 * WiiMC+ makes goes through SafeMkdir.
 ***************************************************************************/
#ifndef _SAFEDIR_H_
#define _SAFEDIR_H_

#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

// mkdir() only if the device of path is registered; otherwise -1 (errno
// ENODEV) and a line in the log
int SafeMkdir(const char *path, mode_t mode);

#ifdef __cplusplus
}
#endif

#endif
