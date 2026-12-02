/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * fileop.h
 *
 * File operations: declarations for devices.cpp, filetypes.cpp,
 * playlistparse.cpp and fileop.cpp
 ****************************************************************************/

#ifndef _FILEOP_H_
#define _FILEOP_H_

#include <gccore.h>
#include <stdio.h>
#include <string.h>
#include <ogcsys.h>
#include <unistd.h>
#include "filebrowser.h"
#include "utils/safesave.h" // SafeFrom


#define MAX_DEVICES 10

typedef struct
{
	char name[50];
	char mount[10];
	int type;
	DISC_INTERFACE* interface;
	sec_t sector;
} DEVICE_STRUCT;

// devices.cpp: SD, USB, DVD, partitions, paths
void ResumeDeviceThread();
void SuspendDeviceThread();
void StopDeviceThread();
bool FindDevice(char * filepath, int * device, int * devnum);
bool IsDeviceRoot(char * path);
bool IsOnlineMediaPath(char *path);
void CleanupPath(char * path);
char *GetPartitionLabel(char *path);
void GetFullPath(BROWSERENTRY *entry, char *path);
void SetStartPath(const char *argv0); // where the loader started WiiMC+ from (docs/DEVICES.md)
void FindAppPathSD();                 // the SD card, right after the IOS
void FindAppPath();                   // then the USB drive if needed
extern volatile bool appDeviceGone;     // WiiMC+'s folder is on a device taken out
extern volatile bool appDeviceGoneTell; // the menu says so once
void UnmountAllDevices();
bool CheckMount(int device, int devnum);
bool ChangeInterface(int device, int devnum, bool silent);
bool ChangeInterface(char * filepath, bool silent);
// for the start-up diary: why a file on SD/USB could not be read or saved
void NoteLocalFile(const char *what, char *filepath);
// the USB drive at work (path on usb...): begin and end of a read or save
void DeviceUSBUse(const char *path, bool begin);
bool DeviceUSBBusy();
void CreateLoadPath(char * origpath);
bool Remount(int device, int silent); // mount a device again, after a removal
extern DEVICE_STRUCT part[2][MAX_DEVICES];
extern bool devicesChanged;
extern volatile bool usbNotAnswering; // fix305: a USB drive is there but cannot be read (devices.cpp)
extern bool isInserted[];
extern u64 dvdLastUsed;
extern "C" void DVDStopMotor(const char *why); // devices.cpp: the DVD motor off now

// filetypes.cpp: file extensions
void StripExt(char* string);
void GetExt(char *file, char *ext);
bool IsPlaylistExt(char *ext);
bool IsVideoExt(char *ext);
bool IsAudioExt(char *ext);
bool IsImageExt(char *ext);
bool IsSubtitleExt(char *ext); // .srt, .sub, ...: shown next to the video
bool IsAllowedExt(char *ext);
bool IsAllowedProtocol(char *file);
bool IsWebAddress(const char *file);
bool IsInternetStream(char *file);

// playlistparse.cpp: playlists and online media lists
int ParsePlaylistFile();
bool PlaylistIsOneStation();        // the last list read = one station on several servers (fix262)
const char *PlaylistStationTitle(); // its title ("" if the list has none)
int ParseOnlineMedia();

// fileop.cpp: folder reading, sorting, file load/save
void ResumeParseThread();
void SuspendParseThread(); // a pause: the folder being read stays open
void CancelParse(); // stop and close the folder being read (before the list is refilled)
void StopParseThread();
void ResortBrowser(); // sort the current folder again with CurrentSortMode(), cursor to the top
void ResortBrowserKeepCursor(int rows); // same, the cursor stays on its entry (fix189)
void CancelFileOp();
int FileSortCallback(const void *f1, const void *f2); // the order of the browser entries
int CurrentSortMode(); // WiiSettings.musicSortMode in Music, sortMode elsewhere (fix189)
bool CurrentSortDescending(); // musicSortDescending in Music, sortDescending elsewhere (fix203)
void FindFile();
void FindDirectory();
bool ParseDone();
int ParseDirectory(bool waitParse = false);
int ParseJPEG();
size_t LoadFile (char * buffer, size_t buffersize, char *filepath, bool silent);
size_t SaveFile (char * buffer, char *filepath, size_t datasize, bool silent);
// settings.xml, restore_points: the best copy after a power cut (docs/SAFE-SAVING.md)
size_t LoadSavedFile(char *buffer, size_t buffersize, char *filepath, SafeFrom *from);
extern int findLoadedFile;
extern bool selectLoadedFile;
extern bool foundArt;
extern size_t loadOffset, loadSize;

#endif
