/****************************************************************************
 * WiiMC+ new look: a small window in the middle of the screen, as the
 * volume's (vol-Finestra), saying what a key just did during a video:
 * Down = the audio track, Up = the subtitles (user 21/11: "so one knows
 * what one pressed"), the Format button of the video bar = the picture
 * format (24/11). Drawn by menu.cpp beside volumePopup.
 ***************************************************************************/
#ifndef _LOOK_INFOPOPUP_H_
#define _LOOK_INFOPOPUP_H_

#include "libwiigui/gui.h"
#include "look.h"

class LookInfoPopup : public GuiWindow
{
	public:
		LookInfoPopup();
		void ShowTrack(int kind); // PLAYER_TRACK_AUDIO / _SUBS / PLAYER_INFO_FIT (player.h)
		void Draw();
	protected:
		void Refresh();
		LookBox panel;
		GuiImageData audioData, subsData, fitData;
		GuiImage icon;
		GuiText title;
		GuiText line;
		int kind;
		u64 shownAt, refreshedAt;
};

extern LookInfoPopup *infoPopup; // menu.cpp, SetupGui

#endif
