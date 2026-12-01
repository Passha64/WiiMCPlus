/****************************************************************************
 * WiiMC+
 * appfiles.h - the files of WiiMC+ in its own folder (docs/APP-FILES.md)
 *
 * The app folder (appPath, apps/wiimcplus on the SD or the USB drive) is
 * found at start-up by devices.cpp. Every file WiiMC+ keeps there has its
 * name here, and every path to it is made by AppFilePath(): before, each
 * place wrote its own snprintf(appPath "/...") and its own check that the
 * folder is known.
 ***************************************************************************/
#ifndef _APPFILES_H_
#define _APPFILES_H_

#include <stddef.h>

// settings (settings.cpp, docs/SETTINGS.md, docs/SAFE-SAVING.md)
#define APPFILE_SETTINGS            "settings.xml"
#define APPFILE_SETTINGS_DEFAULT    "settings.default.xml"   // shipped, read at the first start
#define APPFILE_RESTORE_POINTS      "restore_points"
// Online Media
#define APPFILE_ONLINEMEDIA         "onlinemedia.xml"
#define APPFILE_ONLINEMEDIA_DEFAULT "onlinemedia.default.xml" // shipped
#define APPFILE_LISTS               "lists"                    // My Lists, unless set elsewhere
// https: the authorities' certificates (fix224)
#define APPFILE_CACERT              "cacert.pem"
// logs (docs/LOGS.md)
#define APPFILE_ERROR_LOG           "wiimc_error_log.txt"      // the last 3 full ones: _1 .. _3
#define APPFILE_EXIT_LOG            "exit_log.txt"
#define APPFILE_HEAP_LOG            "heap_log.txt"             // refused free() calls (fix148)
#define APPFILE_DLNA_LOG            "dlna_log.txt"             // DLNA requests, with debug on
// fonts
#define APPFILE_FONTS               "fonts"                    // jp.ttf, cjk.ttf, ko.ttf (before 1.0.0: next to boot.dol)
#define APPFILE_SUBFONT             "subfont.ttf"
#define APPFILE_MONOFONT            "monospace.ttf"
// MPlayer
#define APPFILE_CSS                 "css"                      // DVD keys

#ifdef __cplusplus
extern "C" {
#endif

// the app folder is known (found at start-up)
int AppFolderKnown(void);
// appPath/name; false (out empty) if the app folder is not known
int AppFilePath(const char *name, char *out, size_t len);
// appPath/dir/name
int AppFileIn(const char *dir, const char *name, char *out, size_t len);
// the error log: n = 0 the current one, 1..3 the full ones kept (fix298)
int AppErrorLogPath(int n, char *out, size_t len);

#ifdef __cplusplus
}
#endif

#endif
