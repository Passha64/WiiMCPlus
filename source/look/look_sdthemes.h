/****************************************************************************
 * WiiMC+ new look: themes on the SD (look_sdthemes.cpp)
 ***************************************************************************/
#ifndef _LOOK_SDTHEMES_H_
#define _LOOK_SDTHEMES_H_

#define LOOK_SDTHEME_NAME 64 // a folder name (or "folder/variant"), at most

// the folders of <app folder>/themes with a theme.xml, A-Z, each followed by
// its variants as "folder/variant" (<variant name> of theme.xml); how many
int LookSdThemeList(char names[][LOOK_SDTHEME_NAME], int max);
// "folder" or "folder/variant": its colours over the ones in `look` now,
// its pictures; title: its name (+ the variant's), or the folder
bool LookSdThemeLoad(const char *folder, char *title, int titleLen);
// its colours only, the screen untouched (out: filled with the default before);
// title: its name (theme.xml), or the folder
bool LookSdThemeColours(const char *folder, GXColor out[], char *title = NULL, int titleLen = 0);

#endif
