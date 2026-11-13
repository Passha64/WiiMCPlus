/****************************************************************************
 * WiiMC
 *
 * settings_internal.h
 * Definitions shared between settings.cpp, onlinemedia.cpp and thumbs.cpp
 *
 * This header is internal to the settings module: it is not meant to be
 * included by the rest of the application.
 ***************************************************************************/

#ifndef _SETTINGS_INTERNAL_H_
#define _SETTINGS_INTERNAL_H_

/* Size of the buffer used to read an XML file from disk or network
 * before handing it to the mxml parser. */
#define SAVEBUFFERSIZE (64*1024)

#endif
