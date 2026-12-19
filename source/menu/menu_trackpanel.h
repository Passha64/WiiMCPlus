/****************************************************************************
 * WiiMC+ the panel "Audio and subtitles" over a video (24/11, bozza bv-2:
 * as Netflix / Plex on TVs). Opened by its button on the video bar; two
 * columns, the languages and the subtitles of the file, a tick on the one
 * in use. ◀ ▶ change column, ▲ ▼ move, A chooses (at once, the panel stays
 * open), B closes; the pointer moves on the rows and A on a row chooses it
 * (pointing elsewhere, A goes to what is pointed at: the bar's buttons).
 * The tracks are read and chosen through the player's track manager
 * (player.h, player_tracks.cpp).
 *
 * While it is open it takes the keys of the video itself (GUI thread,
 * Update): input.cpp only lets Home through (MPlayerInput, TrackPanelIsOpen)
 ***************************************************************************/
#ifndef _MENU_TRACKPANEL_H_
#define _MENU_TRACKPANEL_H_

#include "libwiigui/gui.h"
#include "look/look.h"
#include "player.h"

// rows shown in a column: 4, the panel stays over the bar and under the top
// of the screen (5 went out at the top). More tracks: the column scrolls
// one row before its edge, with no arrows (user 24/11): the cursor on the
// last row shown, one more comes up; its label says how many there are.
// The pointer does not scroll (user 24/11)
#define TP_ROWS 4

class TrackPanel : public GuiWindow
{
	public:
		TrackPanel();
		void Open();   // reads the tracks, shows the panel
		void Close();
		bool IsOpen() { return open; }
		void Update(GuiTrigger *t);
		void Draw();
	private:
		struct Column
		{
			int kind;            // PLAYER_TRACK_AUDIO / _SUBS
			int items;           // rows of the column (subtitles: "None" first)
			int chosen;          // the row in use (the tick)
			int top;             // the first row shown
			GuiText *label;
			GuiText *text[TP_ROWS];
			GuiImage *tick[TP_ROWS];
			char name[PLAYER_TRACKS_MAX + 1][64]; // as PlayerTracks
		};
		void Read(Column &c);
		void Layout();
		void Show(Column &c);
		void Choose(int col, int row);
		int RowAt(int px, int py, int *col); // a row under the pointer, -1 none
		bool open;
		bool aHeld;            // the A that opened the panel is still down: it does not choose
		void KeepInSight(Column &k, int row);   // a row in sight past the cursor
		int col, row;          // the cursor: column and row
		u64 readAt;            // the tracks are read again now and then (the player changes them)
		Column cols[2];
		LookBox panel, cursor, divider;
		GuiImageData titleData, tickData;
		GuiImage titleIcon;
		GuiText title, hint;
};

extern TrackPanel *trackPanel; // SetupVideobar (menu_videobar.cpp)

// for input.cpp (MPlayer's thread): the keys of the video wait while it is open
bool TrackPanelIsOpen();
void TrackPanelClose();

#endif
