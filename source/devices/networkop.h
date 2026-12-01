/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * networkop.h
 * Network and SMB support routines
 ****************************************************************************/

#ifndef _NETWORKOP_H_
#define _NETWORKOP_H_

struct SMBSettings {
	char	ip[81];
	char	share[81];
	char	user[21];
	char	pwd[15];
	char	displayname[41];
};

struct FTPSettings {
	char	ip[81];
	char	folder[81];
	char	user[21];
	char	pwd[21];
	int		port;
	int		passive;
	char	displayname[41];
};

void UpdateCheck();
bool DownloadUpdate();
// --- when the network starts (the manager, docs/NETWORK.md) ---
// WiiMC+'s start: the start-up thread is made (memory set aside) but waits
void NetStartupBegin();
// "menu running": the network starts now or only when needed (Start Network)
void NetStartupOver();
// held for WiiMC+'s start and about to go (the device thread's first look at
// USB waits for it, fix304)
bool NetComingSoon();
// the user opens a network source: started now if needed, with the window
bool InitializeNetwork(bool silent);
bool NetworkLost();
void CancelNetworkInit(); // B while the network starts (menu_dialogs.cpp)
bool NetworkStarting();
// --- the network and the USB drive: they do not run together ---
// before the USB drive is used: wait while the network starts (silent false:
// the user asked, a window says why)
void NetUSBWait(bool silent);
// a path on a network source (smb, ftp, dlna, http...)
bool NetPathNeedsNetwork(const char *path);
// a network folder reopened by itself: the network is up, or comes up from
// the start going now (with the wait window); never started for it
bool NetReadyForReopen();
bool NetworkReady(); // the network is up and the Wii has an IP (fix305) // the network thread is still bringing the network up (fix304) // the Wii has no IP any more (cable out): the next InitializeNetwork() starts it again (fix301)
// a folder of a network source could not be opened (fileop.cpp): the
// manager starts the Wii's network again if it was lost (the window, B) and
// opens the source's connection again (the old ones died with it).
// userRetry false: only after a lost network, true: the old connection is
// opened again for SMB anyway (the user chose Retry). True: try now
bool NetRecoverSource(int device, int num, bool userRetry);
bool ConnectShare (int num, bool silent);
void CloseShare(int num);
void ReconnectShare(int num, bool silent);
bool ConnectFTP(int num, bool silent);
void CloseFTP(int num);
void ReconnectFTP(int num, bool silent); // after the network was started again
bool ConnectDLNA(bool silent);
void CloseNetworkForExit();

extern bool updateFound;
extern char wiiIP[16];
#endif
