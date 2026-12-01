/****************************************************************************
 * WiiMC+
 *
 * bootlog.h
 * Start-up diary (fix318): every step of the start is written, as it
 * happens, to boot_log.txt in the app folder, so that a start that hangs
 * (black screen after the channel's "Loading", remote dead: seen with a USB
 * hard disk and the USB network adapter together) shows where it stopped.
 *
 * The steps before the app folder is found are kept in memory and written
 * as soon as it is. At that moment the diary of the start before becomes
 * boot_log_prev.txt: after a hang and a restart, boot_log_prev.txt is the
 * start that hung. If it ends with "menu running", that start did not even
 * reach the card (it stopped before: IOS reload, USB start).
 ***************************************************************************/

#ifndef _BOOTLOG_H_
#define _BOOTLOG_H_

#ifdef __cplusplus
extern "C" {
#endif

// one step done (any thread; cheap)
void BootStep(const char *what);
// the app folder is known: from now on every step goes to the file
void BootLogOpen(const char *appFolder);
// the start is over (the menu runs): the diary is closed
void BootLogEnd(void);
// a detail for the diary (a file that could not be read or saved, with the
// reason), while the start lasts; not a step (the watch does not count it)
void BootNote(const char *fmt, ...);

// the diagnostic build (make DIAG=1): for a minute after the start every
// line printed goes on to boot_log.txt too, and every 5 s a line says the
// Wii is alive, so that a hang right after "menu running" shows where.
// Called by the output of printf (wiimc.cpp); nothing in the normal build
void BootTailLine(const char *text, int len);

#ifdef __cplusplus
}
#endif

#endif
