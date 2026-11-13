/****************************************************************************
 * smb2_devoptab.h - SMB2/SMB3 network shares as devices ("smb1:", "smb2:"...)
 * on top of libsmb2
 ***************************************************************************/
#ifndef _SMB2_DEVOPTAB_H_
#define _SMB2_DEVOPTAB_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// connects to \\server\share and mounts it as device "name" (e.g. "smb1").
// user may be "DOMAIN\user"; an empty user logs in as guest.
// Returns false if the server can't be reached or doesn't speak SMB2/3
// (the message from libsmb2 is in smb2LastError()).
bool smb2InitDevice(const char *name, const char *user, const char *password,
                    const char *share, const char *server);

// unmounts the device and drops the connection
void smb2Close(const char *name);

// true if "name" is a device mounted by smb2InitDevice
bool smb2IsDevice(const char *name);

// last connection error (for the log)
const char *smb2LastError(void);

#ifdef __cplusplus
}
#endif

#endif
