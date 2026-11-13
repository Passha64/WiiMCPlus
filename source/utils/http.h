/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * http.h
 *
 * HTTP operations
 ***************************************************************************/

#ifndef _HTTP_H_
#define _HTTP_H_

u32 http_request (char *url, FILE *hfile, char *buffer, u32 maxsize, bool silent);
// true if the server answers with sound or video (not a playlist): only
// the headers are read (fix207)
bool http_is_media (char *url);
extern volatile bool http_cancel; // abort downloads in progress (leaving a menu / exiting)

#endif
