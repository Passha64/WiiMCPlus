/****************************************************************************
 * WiiMC+
 * A DVD copied as a folder (VIDEO_TS) in a folder list
 *
 * The user (08/12): not everyone converts a DVD at once, and it takes a PC;
 * the copied folders are to be played as they are. The movie's folder with
 * VIDEO_TS in it shows as one DVD to play, named as the folder; a VIDEO_TS
 * folder on its own shows as the DVD itself. Opening it plays its
 * VIDEO_TS.IFO, which starts the DVD with its menus (playback.cpp).
 ***************************************************************************/

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "dvdfolder.h"

static bool IsFile(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && !S_ISDIR(st.st_mode);
}

static bool SlowPlace(const char *dir)
{
	return strncmp(dir, "dlna:", 5) == 0 || strncmp(dir, "ftp", 3) == 0 ||
	       strncmp(dir, "http", 4) == 0;
}

// the last folder's name in dir ("sd1:/Film/Totoro/" -> "Totoro"); "" at
// the top of a device
static void LastFolder(const char *dir, char *out, int len)
{
	char tmp[1024];
	snprintf(tmp, sizeof(tmp), "%s", dir);
	int n = strlen(tmp);
	while(n > 0 && tmp[n - 1] == '/')
		tmp[--n] = 0;
	char *slash = strrchr(tmp, '/');
	const char *name = slash ? slash + 1 : "";
	if(!slash || strchr(name, ':'))
		name = "";
	snprintf(out, len, "%s", name);
}

bool DvdFolderFind(const char *dir, const char *name, char *rel, int rellen,
                   char *shown, int shownlen)
{
	char path[1024];
	if(!dir || !name || !name[0] || SlowPlace(dir))
		return false;

	if(strcasecmp(name, "VIDEO_TS") == 0)
	{
		// VIDEO_TS on its own: the DVD itself, named as the folder it is in
		static const char *ifos[] = { "VIDEO_TS.IFO", "video_ts.ifo" };
		for(int i = 0; i < 2; i++)
		{
			snprintf(path, sizeof(path), "%s%s/%s", dir, name, ifos[i]);
			if(IsFile(path))
			{
				snprintf(rel, rellen, "%s/%s", name, ifos[i]);
				LastFolder(dir, shown, shownlen);
				if(!shown[0])
					snprintf(shown, shownlen, "DVD");
				return true;
			}
		}
		return false;
	}

	// the movie's folder with VIDEO_TS in it (an ordinary folder: two
	// looks, the second only where names are told apart by case)
	static const char *subs[] = { "VIDEO_TS", "video_ts" };
	static const char *ifos[] = { "VIDEO_TS.IFO", "video_ts.ifo" };
	for(int i = 0; i < 2; i++)
	{
		struct stat st;
		snprintf(path, sizeof(path), "%s%s/%s", dir, name, subs[i]);
		if(stat(path, &st) != 0 || !S_ISDIR(st.st_mode))
			continue;
		for(int j = 0; j < 2; j++)
		{
			snprintf(path, sizeof(path), "%s%s/%s/%s", dir, name, subs[i], ifos[j]);
			if(IsFile(path))
			{
				snprintf(rel, rellen, "%s/%s/%s", name, subs[i], ifos[j]);
				snprintf(shown, shownlen, "%s", name);
				return true;
			}
		}
	}
	return false;
}
