/****************************************************************************
 * WiiMC+
 *
 * safesave.h
 * Files that survive a power cut in the middle of a save: written to
 * <file>.tmp, checked, then put in place, the old one kept as <file>.bak;
 * read back from the best copy there is. All the cases are in
 * docs/SAFE-SAVING.md.
 *
 * Plain C with stdio only (no Wii calls): tools/test/safesave/ builds this
 * file on the PC and tests every power-cut case.
 ***************************************************************************/

#ifndef _SAFESAVE_H_
#define _SAFESAVE_H_

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// which copy SafeLoadFile used
typedef enum
{
	SAFE_FROM_NONE = 0, // no good copy: the caller starts from the defaults
	SAFE_FROM_FILE,     // the file itself (the normal case)
	SAFE_FROM_TMP,      // <file>.tmp: the power went just before it was put in place
	SAFE_FROM_BAK       // <file>.bak: the file was damaged, the save before is used
} SafeFrom;

// writes size bytes to path through path.tmp (see docs/SAFE-SAVING.md).
// true when path now holds exactly data; false leaves the old path (or, if
// the last rename failed, path.bak put back). size 0 writes an empty file.
// No messages, no GUI: the caller (SaveFile) shows them.
bool SafeWriteFile(const char *path, const char *data, size_t size);

// reads the best copy of path (path, path.tmp, path.bak, the first that is
// good for its name) into buffer, at most bufsize-1 bytes, and puts a 0 after
// them. Returns the size read (0 and *from = SAFE_FROM_NONE when no copy is
// good). A good path.tmp found with path missing or damaged is renamed to
// path. from may be NULL.
size_t SafeLoadFile(char *buffer, size_t bufsize, const char *path, SafeFrom *from);

// whether data (size bytes) is a complete file for the name of path:
// settings.xml ends with </file>, restore_points is empty or ends with a new
// line, any other name is always good
bool SafeContentGood(const char *path, const char *data, size_t size);

// the name of a copy, for the log
const char *SafeFromName(SafeFrom from);

#ifdef __cplusplus
}
#endif

#endif
