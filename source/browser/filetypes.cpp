/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * filetypes.cpp
 * File extensions: what a file is, by its name
 * Split from fileop.cpp
 ***************************************************************************/

#include "browse_area.h" // what each area lists
#include <string.h>
#include <ctype.h>

#include "fileop.h"
#include "menu.h"
#include "settings.h" // validVideoExtensions and the other lists

/****************************************************************************
 * StripExt
 *
 * Strips an extension from a filename
 ***************************************************************************/
void StripExt(char* string)
{
	char* loc_dot;

	if(string == NULL || strlen(string) < 4)
		return;

	loc_dot = strrchr(string,'.');
	if (loc_dot != NULL)
		*loc_dot = 0; // strip file extension
}

void GetExt(char *file, char *ext)
{
	ext[0] = 0;

	if(!file || file[strlen(file)-1] == '/')
		return;

	char *file_ext = strrchr(file,'.');

	if(file_ext == NULL)
		return;

	file_ext++;
	int i = 0;

	while(i < 6 && file_ext[i] != 0)
	{
		if(!isalnum(file_ext[i]))
		{
			ext[0] = 0;
			return;
		}
		
		ext[i] = file_ext[i];
		i++;
	}

	// extension is too long
	if(i == 6 && file_ext[i] != 0)
	{
		ext[0] = 0;
		return;
	}

	ext[i] = 0;

	// check if this extension contains valid characters
	for(int n=0; n < i; n++)
	{
		if(!isalnum(ext[n]))
		{
			ext[0] = 0;
			break;
		}
	}
}

bool IsPlaylistExt(char *ext)
{
	if(!ext || ext[0] == 0)
		return false;

	int j=0;
	do
	{
		if (strcasecmp(ext, validPlaylistExtensions[j]) == 0)
			return true;
	} while (validPlaylistExtensions[++j][0] != 0);

	return false;
}

bool IsVideoExt(char *ext)
{
	if(!ext || ext[0] == 0)
		return false;

	int j=0;
	do
	{
		if (strcasecmp(ext, validVideoExtensions[j]) == 0)
			return true;
	} while (validVideoExtensions[++j][0] != 0);

	return false;
}

bool IsAudioExt(char *ext)
{
	if(!ext || ext[0] == 0)
		return false;

	int j=0;
	do
	{
		if (strcasecmp(ext, validAudioExtensions[j]) == 0)
			return true;
	} while (validAudioExtensions[++j][0] != 0);

	return false;
}

bool IsImageExt(char *ext)
{
	if(!ext || ext[0] == 0)
		return false;

	int j=0;
	do
	{
		if (strcasecmp(ext, validImageExtensions[j]) == 0)
			return true;
	} while (validImageExtensions[++j][0] != 0);

	return false;
}

bool IsSubtitleExt(char *ext)
{
	if(!ext || ext[0] == 0)
		return false;

	int j=0;
	do
	{
		if (strcasecmp(ext, validSubtitleExtensions[j]) == 0)
			return true;
	} while (validSubtitleExtensions[++j][0] != 0);

	return false;
}

// check that this file's extension is on the list of visible file types
bool IsAllowedExt(char *ext)
{
	if(!ext || ext[0] == 0)
		return false;

	const AreaShows *shows = AreaWhatItShows(menuCurrent); // the navigation's rule (browse_area.cpp)
	if(shows->videos && IsVideoExt(ext)) return true;
	if(shows->audio && IsAudioExt(ext)) return true;

	return false;
}

bool IsAllowedProtocol(char *file)
{
	if(!file)
		return false;

	char *pos = strchr(file,':');
	if(pos == NULL || pos-file > 5 || pos[1] != '/' || pos[2] != '/')
		return false;

    char protocol[6];
	strncpy(protocol,file,pos-file);
	protocol[(pos-file)]='\0';

	int j=0;
	do
	{
		if (strcasecmp(protocol, validInternetProtocols[j]) == 0) 
			return true;	
	} while (validInternetProtocols[++j][0] != 0);

	return false;
}

// an http or https address (fix224: before, only "http:" was checked)
bool IsWebAddress(const char *file)
{
	return file && (strncmp(file, "http:", 5) == 0 || strncmp(file, "https:", 6) == 0);
}

// a web address of a server with no path ("http://host:8000/"): a radio
bool IsInternetStream(char *file)
{
	int skip;
	if(strncmp(file, "http://", 7) == 0)
		skip = 7;
	else if(strncmp(file, "https://", 8) == 0)
		skip = 8;
	else
		return false;

	char *pos = strchr(&file[skip], '/');
	
	if(!pos || pos == &file[strlen(file)-1])
		return true;

	return false;
}
