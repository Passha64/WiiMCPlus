/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * thumbs.cpp
 * Loading of the thumbnail metadata file (thumbs.xml)
 *
 * Split out of settings.cpp. The XML tree, the parser root and the read
 * buffer are local to each function: they used to be file scope statics
 * shared with the settings loaders, which meant that loading a thumbs file
 * overwrote the tree used by SaveSettings().
 ***************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <mxml.h>

#include "wiimc.h"
#include "settings.h"
#include "settings_internal.h"
#include "thumbs.h"
#include "fileop.h"
#include "utils/mem2_manager.h"
#include "utils/http.h"

static void RecurseThumbs(mxml_node_t * top, char * path)
{
	mxml_node_t * next;

	next = mxmlFindElement(top, top, "image", NULL, NULL, MXML_DESCEND_FIRST);

	while(next != NULL)
	{
		const char *number = mxmlElementGetAttr(next, "number");
		const char *year = mxmlElementGetAttr(next, "year");
		const char *desc = mxmlElementGetAttr(next, "desc");

		if(number)
		{
			//loadXMLVal(&WiiSettings.numThumb, "number");
			WiiSettings.numThumb = atoi(number); //mem2_strdup(number, MEM2_BROWSER);
		//	printf("THUMB: %d", WiiSettings.numThumb);

			if(year)
			{
				WiiSettings.yearNum = mem2_strdup(year, MEM2_DESC);
			}
			if(desc)
			{
				WiiSettings.descTxt = mem2_strdup(desc, MEM2_DESC);
			}
			//ShowAreaInfo(MEM2_BROWSER);
		}
		next = mxmlFindElement(next, top, "image", NULL, NULL, MXML_NO_DESCEND);
	}
}

/****************************************************************************
 * Load number of thumbs, year, and desc from specified file
 ***************************************************************************/
void LoadThumbsFile(char * filepath)
{
	int offset = 0;
	char * savebuffer = NULL;
	mxml_node_t * xml = NULL;
	mxml_node_t * data = NULL;

	savebuffer = (char *)mem2_malloc(SAVEBUFFERSIZE, MEM2_OTHER);

	if(!savebuffer)
		return;

	memset(savebuffer, 0, SAVEBUFFERSIZE);
	offset = LoadFile(savebuffer, SAVEBUFFERSIZE-1, filepath, SILENT); // keep the final 0 for the xml parser

	//printf("GIMMIE %s", filepath);

	if (offset > 0)
	{
		xml = mxmlLoadString(NULL, savebuffer, MXML_TEXT_CALLBACK);

		if(xml)
		{
			data = mxmlFindElement(xml, xml, "file", NULL, NULL, MXML_DESCEND);
			if(data) RecurseThumbs(data, (char *)"");
			mxmlDelete(xml);
		}
	}
	mem2_free(savebuffer, MEM2_OTHER);
}

/****************************************************************************
 * Load number of thumbs, year, and desc from specified HTTP link
 ***************************************************************************/
void LoadThumbsFileHTTP(char * filepath)
{
	int offset = 0;
	char * savebuffer = NULL;
	mxml_node_t * xml = NULL;
	mxml_node_t * data = NULL;

	// This case is to reduce the number of http_requests
	// when using dynamic artwork.
	if(filepath == NULL) {
		if (WiiSettings.descTxt && WiiSettings.yearNum) {
			WiiSettings.descTxt = NULL;
			WiiSettings.yearNum = NULL;
		}
		return;
	}

	savebuffer = (char *)mem2_malloc(SAVEBUFFERSIZE, MEM2_OTHER);

	if(!savebuffer)
		return;

	memset(savebuffer, 0, SAVEBUFFERSIZE);
	offset = http_request(filepath, NULL, savebuffer, SAVEBUFFERSIZE-1, SILENT); // keep the final 0 for the xml parser

	if (offset > 0)
	{
		xml = mxmlLoadString(NULL, savebuffer, MXML_TEXT_CALLBACK);

		if(xml)
		{
			data = mxmlFindElement(xml, xml, "file", NULL, NULL, MXML_DESCEND);
			if(data) RecurseThumbs(data, (char *)"");
			mxmlDelete(xml);
		}
	} else if (WiiSettings.descTxt && WiiSettings.yearNum) {  // Works well
		WiiSettings.descTxt = NULL;
		WiiSettings.yearNum = NULL;
	}
	mem2_free(savebuffer, MEM2_OTHER);
}
