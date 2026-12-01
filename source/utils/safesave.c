/****************************************************************************
 * WiiMC+
 *
 * safesave.c
 * Files that survive a power cut in the middle of a save. The steps, the
 * checks and every case are in docs/SAFE-SAVING.md; the numbers of the steps
 * below are those of that page.
 *
 * Plain C with stdio only: tools/test/safesave/ builds this file on the PC
 * (SAFESAVE_HOST_TEST) and tests every case. In the test build of WiiMC+
 * (WIIMC_TEST) the scenario can stop a save after a step, as a power cut
 * would ("taglia-salvataggio").
 ***************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include "safesave.h"
#include <stdarg.h>
#include <errno.h>
#include "../main/bootlog.h"

// a line of the log, also in the start-up diary with the system's reason
// (errno), so a save that fails at the start leaves its reason on the card
static void SafeSay(const char *fmt, ...)
{
	int e = errno;
	char t[200];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(t, sizeof(t), fmt, ap);
	va_end(ap);
	fputs(t, stdout);
	size_t n = strlen(t);
	if(n && t[n-1] == '\n')
		t[n-1] = 0;
	BootNote("%s (errno %d %s)", t, e, strerror(e));
}

#if defined(WIIMC_TEST)
#include "../main/testmode.h"
static int CutStep() { return TestModeSaveCut(); }
#elif defined(SAFESAVE_HOST_TEST)
int safesave_cut_at = 0; // set by the PC test, used by one save
static int CutStep() { int n = safesave_cut_at; safesave_cut_at = 0; return n; }
#else
static int CutStep() { return 0; }
#endif

#define CHUNK 4096
#define TAIL  64   // the checks only look at the end of a file

/****************************************************************************
 * Checks
 ***************************************************************************/

static const char *BaseName(const char *path)
{
	const char *slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

static bool IsBlank(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0;
}

// the check for a name, on the end of the file (tail: its last n bytes, size:
// the whole size). Every check only needs the end.
static bool TailGood(const char *path, const char *tail, size_t n, size_t size)
{
	const char *name = BaseName(path);

	if(strcmp(name, "settings.xml") == 0)
	{
		static const char end[] = "</file>";
		size_t len = sizeof(end) - 1;
		while(n > 0 && IsBlank(tail[n-1]))
			n--;
		return n >= len && memcmp(tail + n - len, end, len) == 0;
	}
	if(strcmp(name, "restore_points") == 0)
		return size == 0 || (n > 0 && tail[n-1] == '\n');
	return true;
}

bool SafeContentGood(const char *path, const char *data, size_t size)
{
	size_t n = size > TAIL ? TAIL : size;
	return TailGood(path, data + size - n, n, size);
}

// whether the file on the card is there and good for its name
static bool FileGood(const char *path)
{
	struct stat st;
	if(stat(path, &st) != 0 || S_ISDIR(st.st_mode))
		return false;

	FILE *f = fopen(path, "rb");
	if(!f)
		return false;

	char tail[TAIL];
	size_t size = (size_t)st.st_size;
	size_t n = size > TAIL ? TAIL : size;
	bool ok = fseek(f, (long)(size - n), SEEK_SET) == 0 && fread(tail, 1, n, f) == n;
	fclose(f);
	return ok && TailGood(path, tail, n, size);
}

static bool Exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

static void CopyName(char *out, size_t outsize, const char *path, const char *ext)
{
	snprintf(out, outsize, "%s%s", path, ext);
}

const char *SafeFromName(SafeFrom from)
{
	switch(from)
	{
		case SAFE_FROM_FILE: return "the file";
		case SAFE_FROM_TMP:  return ".tmp";
		case SAFE_FROM_BAK:  return ".bak";
		default:             return "no copy";
	}
}

/****************************************************************************
 * Writing
 ***************************************************************************/

// step 1: data to tmp, flushed. cut: stop half-way (the power went)
static bool WriteTmp(const char *tmp, const char *data, size_t size, bool cut)
{
	FILE *f = fopen(tmp, "wb");
	if(!f)
		return false;

	size_t todo = cut ? size / 2 : size;
	size_t done = 0;
	while(done < todo)
	{
		size_t n = todo - done > CHUNK ? CHUNK : todo - done;
		if(fwrite(data + done, 1, n, f) != n)
			break;
		done += n;
	}
	bool ok = (done == todo);
	if(fflush(f) != 0)
		ok = false;
	fsync(fileno(f)); // libfat writes its cache to the card
	if(fclose(f) != 0)
		ok = false;
	return ok && !cut;
}

// step 2: tmp holds exactly data
static bool SameAs(const char *tmp, const char *data, size_t size)
{
	struct stat st;
	if(stat(tmp, &st) != 0 || (size_t)st.st_size != size)
		return false;

	FILE *f = fopen(tmp, "rb");
	if(!f)
		return false;

	char *buf = (char *)malloc(CHUNK);
	bool ok = (buf != NULL);
	size_t done = 0;
	while(ok && done < size)
	{
		size_t n = size - done > CHUNK ? CHUNK : size - done;
		if(fread(buf, 1, n, f) != n || memcmp(buf, data + done, n) != 0)
			ok = false;
		done += n;
	}
	free(buf);
	fclose(f);
	return ok;
}

bool SafeWriteFile(const char *path, const char *data, size_t size)
{
	char tmp[1024], bak[1024];
	CopyName(tmp, sizeof(tmp), path, ".tmp");
	CopyName(bak, sizeof(bak), path, ".bak");
	int cut = CutStep();

	// 1. the new content in path.tmp
	remove(tmp); // left by a save that was cut
	if(!WriteTmp(tmp, data, size, cut == 1))
	{
		if(cut == 1)
		{
			SafeSay("safesave: %s: cut after step 1 (half of .tmp)\n", BaseName(path));
			return false;
		}
		SafeSay("safesave: %s: could not write %s\n", BaseName(path), BaseName(tmp));
		remove(tmp);
		return false;
	}

	// 2. read back: the card has what we wrote
	if(!SameAs(tmp, data, size))
	{
		SafeSay("safesave: %s: %s read back differs, old file kept\n", BaseName(path), BaseName(tmp));
		remove(tmp);
		return false;
	}
	if(cut == 2)
	{
		SafeSay("safesave: %s: cut after step 2 (.tmp complete)\n", BaseName(path));
		return false;
	}

	// 3. the old file becomes the backup, if it is good
	bool hadOld = Exists(path);
	if(hadOld)
	{
		if(FileGood(path))
		{
			remove(bak);
			if(cut == 3)
			{
				SafeSay("safesave: %s: cut after step 3 (old .bak removed)\n", BaseName(path));
				return false;
			}
			if(rename(path, bak) != 0)
			{
				// FAT: the rename can fail only if bak is still there; the
				// old file stays, the new one cannot take its place
				SafeSay("safesave: %s: could not keep the old file as .bak\n", BaseName(path));
				remove(tmp);
				return false;
			}
		}
		else
		{
			SafeSay("safesave: %s: the old file was damaged, removed (the .bak stays)\n", BaseName(path));
			remove(path);
		}
		if(cut == 4)
		{
			SafeSay("safesave: %s: cut after step 4 (old file is .bak)\n", BaseName(path));
			return false;
		}
	}

	// 4. the new file in place
	if(rename(tmp, path) != 0)
	{
		SafeSay("safesave: %s: could not put %s in place\n", BaseName(path), BaseName(tmp));
		if(!Exists(path) && Exists(bak))
			rename(bak, path); // the old one back
		return false;
	}
	SafeSay("safesave: %s saved (%u bytes)\n", BaseName(path), (unsigned)size);
	return true;
}

/****************************************************************************
 * Reading
 ***************************************************************************/

// the whole file into buffer if it is good for the name of rule (the file
// itself: its .tmp and .bak follow the same check); its size, -1 if not good
static long ReadGood(char *buffer, size_t bufsize, const char *path, const char *rule)
{
	struct stat st;
	if(bufsize == 0 || stat(path, &st) != 0 || S_ISDIR(st.st_mode))
		return -1;
	size_t size = (size_t)st.st_size;
	if(size > bufsize - 1)
	{
		SafeSay("safesave: %s is too big (%u bytes)\n", BaseName(path), (unsigned)size);
		return -1;
	}

	FILE *f = fopen(path, "rb");
	if(!f)
		return -1;
	size_t got = fread(buffer, 1, size, f);
	fclose(f);
	buffer[got] = 0;
	if(got != size || !SafeContentGood(rule, buffer, size))
		return -1;
	return (long)size;
}

size_t SafeLoadFile(char *buffer, size_t bufsize, const char *path, SafeFrom *from)
{
	char tmp[1024], bak[1024];
	CopyName(tmp, sizeof(tmp), path, ".tmp");
	CopyName(bak, sizeof(bak), path, ".bak");
	if(from)
		*from = SAFE_FROM_NONE;

	long size = ReadGood(buffer, bufsize, path, path);
	if(size >= 0)
	{
		if(from)
			*from = SAFE_FROM_FILE;
		return (size_t)size;
	}

	bool there = Exists(path);
	if(there)
		SafeSay("safesave: %s is damaged\n", BaseName(path));

	size = ReadGood(buffer, bufsize, tmp, path);
	if(size >= 0)
	{
		// the power went between steps 3 and 4: the new file is complete
		SafeSay("safesave: %s taken from .tmp\n", BaseName(path));
		if(there)
			remove(path);
		if(rename(tmp, path) != 0)
			SafeSay("safesave: could not rename %s\n", BaseName(tmp));
		if(from)
			*from = SAFE_FROM_TMP;
		return (size_t)size;
	}

	size = ReadGood(buffer, bufsize, bak, path);
	if(size >= 0)
	{
		// kept as it is: the next save removes the damaged file and keeps it
		SafeSay("safesave: %s taken from .bak (the save before)\n", BaseName(path));
		if(from)
			*from = SAFE_FROM_BAK;
		return (size_t)size;
	}

	if(there)
		SafeSay("safesave: %s: no good copy\n", BaseName(path));
	if(bufsize > 0)
		buffer[0] = 0;
	return 0;
}
