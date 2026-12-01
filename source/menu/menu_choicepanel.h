/****************************************************************************
 * WiiMC+ a panel of choices over the screen (24/11, bozze r2 and r4: "Save
 * to a list" under the star of the radio, "Options" of a station in a list).
 * One column of rows: an icon, a text, a box to tick when the row is on or
 * off; a line can part the last rows ("New list..."). A title with its
 * icon, or a small upper line and a title ("OPTIONS" / the station), and a
 * hint at the bottom.
 *
 * Modal, as the dialogs (menu thread): Run() keeps the rest of the screen
 * disabled until it closes. Up/down move, A chooses, B closes; the pointer
 * on a row moves the cursor there and A chooses it. A choice goes to the
 * caller's function, which says if the panel stays open (a box ticked, a
 * row moved) or closes; it can change the rows meanwhile.
 *
 *   ChoicePanel p("Save to a list");
 *   p.SetTitleIcon(look_ch_star_png);
 *   p.Add("Favourites", look_ch_star_png, CHOICE_BOX_ON);
 *   ...
 *   p.Run(right, top, OnChoice, &data);
 ***************************************************************************/
#ifndef _MENU_CHOICEPANEL_H_
#define _MENU_CHOICEPANEL_H_

#include <gctypes.h>

#define CHOICE_ROWS_MAX 40 // more than fit on the screen: the panel scrolls (26/11)

// a panel is open now (over a video: input.cpp lets only Home through to
// MPlayer, the panel takes the keys itself)
bool ChoicePanelIsOpen();

enum { CHOICE_NO_BOX = -1, CHOICE_BOX_OFF = 0, CHOICE_BOX_ON = 1 };

class ChoicePanel;
// a row chosen: true keeps the panel open
typedef bool (*ChoiceFn)(ChoicePanel *panel, int row, void *data);

class ChoicePanel
{
	public:
		ChoicePanel(const char *title);
		~ChoicePanel();
		void SetTitleIcon(const u8 *png);       // before the title, the accent colour
		void SetKicker(const char *kicker);     // a small line over the title ("OPTIONS")
		void SetHint(const char *hint);
		// a row; icon NULL: none; accent: the row in the accent colour
		// ("New list..."); lineBefore: a line parts it from the rows above
		int Add(const char *text, const u8 *icon, int box = CHOICE_NO_BOX,
			bool accent = false, bool lineBefore = false);
		void SetDanger(int row);                // red: it deletes ("Delete list")
		void SetText(int row, const char *text);
		void SetBox(int row, bool on);
		bool GetBox(int row);
		void SetCursor(int row);
		// up to 4 squares of colour in place of the icon (the themes: what
		// a theme looks like before choosing it, user 26/11)
		void SetSwatches(int row, const GXColor *colours, int n);
		// lower rows (32 every 34): more rows on the screen (the themes)
		void SetCompact(bool c) { compact = c; }
		void SetWidth(int w) { panelW = w; }  // wider than the usual 328 (the list of the themes: long names)
		int Rows() { return count; }
		// shown with its right edge at right and its top at top (screen
		// points), until B or a choice the function does not keep open.
		// The last row chosen, -1 closed with B
		int Run(int right, int top, ChoiceFn fn, void *data);
	private:
		struct Row
		{
			char text[128];
			const u8 *icon;
			int box;
			bool accent, lineBefore, danger;
			GXColor swatch[4];
			int swatches;
		};
		bool compact;
		int panelW;      // the width (CP_W, or SetWidth)
		const char *title, *kicker, *hint;
		const u8 *titleIcon;
		int count;
		int cursorRow; // where the cursor is (or starts)
		Row rows[CHOICE_ROWS_MAX];
		void *gui;   // the elements while it is shown (menu_choicepanel.cpp)
		void Refresh();
};

#endif
