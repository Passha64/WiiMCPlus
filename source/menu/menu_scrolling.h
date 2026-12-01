/****************************************************************************
 * WiiMC+
 * menu_scrolling.h - the scroll settings in Settings > Screen
 * (the bar: libwiigui/gui_scrollbar.cpp; docs/SCROLLBAR.md)
 ***************************************************************************/
#ifndef _MENU_SCROLLING_H_
#define _MENU_SCROLLING_H_

void ScrollStyleChange();
void ScrollStyleValue(char *out, int len);
void ScrollClickChange();
void ScrollClickValue(char *out, int len);
void ScrollShowChange();
void ScrollShowValue(char *out, int len);
void ScrollRepeatChange();
void ScrollRepeatValue(char *out, int len);

#endif
