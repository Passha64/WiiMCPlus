/****************************************************************************
 * WiiMC+
 *
 * menu_settings_grid.h
 * The first settings screen as the drafts (tema-Impostazioni): the sections
 * on tiles, two columns; each tile an icon, the name and a line under it.
 * The pointer lights the tile it is on; the arrows move a cursor, A opens
 ***************************************************************************/

#ifndef _MENU_SETTINGS_GRID_H_
#define _MENU_SETTINGS_GRID_H_

#include "libwiigui/gui.h"
#include "look/look.h"

#define GRID_MAX 12
#define GRID_HEAD -2 // Update(): the strip over the tiles was chosen

class SettingsGrid
{
	public:
		SettingsGrid();
		~SettingsGrid();
		// the tiles, in order (left to right, top to bottom); then Place()
		void Clear();
		void Add(const u8 *iconPng, const char *name, const char *hint);
		void SetHint(int i, const char *hint);
		// the strip over the tiles (the drafts 1-Home, 1b: "Calibrate the TV"):
		// an icon, a name, a line (accent: in the accent colour), a pill on the right
		void SetHead(const u8 *iconPng, const char *name, const char *line, bool accent, const char *pill);
		void Place();
		int Columns(); //!< 4 with more than 10 tiles (icon over a short name), else 2 // sizes after how many there are, between top and bottom
		void AppendTo(GuiWindow *w);
		void RemoveFrom(GuiWindow *w);
		// each turn: the arrows, A; the tile chosen (-1: none)
		int Update();
		int Count() { return count; }
		bool TileCentre(int n, int *x, int *y); // the bench
	private:
		void ShowCursor();
		int count, cursor;
		bool padMode;      // the arrows choose (the cursor's tile lit); the pointer moving ends it
		int lastX, lastY;  // where the pointer was when the arrows took over
		LookBox *bg[GRID_MAX], *over[GRID_MAX];
		GuiImageData *iconData[GRID_MAX];
		GuiImage *icon[GRID_MAX];
		GuiText *name[GRID_MAX], *hint[GRID_MAX];
		GuiButton *btn[GRID_MAX];
		// the strip (SetHead)
		LookBox *headBg, *headOver, *headPill, *headPillOver;
		GuiImageData *headIconData;
		GuiImage *headIcon;
		GuiText *headName, *headLine, *headPillTxt;
		GuiButton *headBtn;
		int pillW;
};

// the bench (punta-sezione): the middle of tile n of the grid on screen
bool SettingsGridTileCentre(int n, int *x, int *y);

#endif
