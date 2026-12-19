/****************************************************************************
 * WiiMC+ new look: the window of Down (audio track) / Up (subtitles)
 * during a video; see look_infopopup.h
 ***************************************************************************/

#include <stdio.h>
#include <ogc/lwp_watchdog.h>

#include "look_infopopup.h"
#include "player.h"
#include "menu/filelist.h"
#include "utils/gettext.h"

LookInfoPopup *infoPopup = NULL;

// as the volume's window: 340 wide at y 190, ring 3; the icon (36) and the
// title on the first line, the track under it
#define IP_W 340
#define IP_H 104

LookInfoPopup::LookInfoPopup() :
	GuiWindow(IP_W, IP_H),
	panel(IP_W, IP_H, look.popup, 16),
	audioData(look_set_music_png),
	subsData(look_set_subs_png),
	fitData(look_set_aspect_png), // as the Format button's icon, at the size of the others
	icon(&audioData),
	title(NULL, 26, look.text),
	line(NULL, 20, look.text2),
	kind(PLAYER_TRACK_AUDIO),
	shownAt(0),
	refreshedAt(0)
{
	panel.SetRing(look.popupLine, 3);
	Append(&panel);
	icon.SetTint(look.accent);
	icon.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	Append(&icon);
	title.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	Append(&title);
	line.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	line.SetPosition(0, 64);
	line.SetMaxWidth(IP_W - 32);
	Append(&line);
	SetVisible(false);
}

// the track can change a moment after the key (the player does it in its
// thread): the line is read again while the window is up
void LookInfoPopup::Refresh()
{
	char buf[100];
	Player_GetTrackLine(kind, buf, sizeof(buf));
	line.SetMaxWidth(0);
	line.SetText(buf);
	// as wide as its line needs ("No top and bottom bands · 2 of 3" was cut
	// at 340, user 24/11), at least 340, at most the screen less 40 a side
	int w = line.GetTextWidth() + 48;
	if(w < IP_W) w = IP_W;
	if(w > screenwidth - 80) w = screenwidth - 80;
	w = (w + 3) & ~3;
	width = w;
	panel.SetSize(w, IP_H);
	line.SetMaxWidth(w - 32);
	// the icon and the title together in the middle
	int tw = 36 + 10 + title.GetTextWidth(), x = (w - tw) / 2;
	icon.SetPosition(x, 14);
	title.SetPosition(x + 46, 32 - IP_H / 2);
	SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	SetPosition((screenwidth - w) / 2, 190);
	refreshedAt = gettime();
}

void LookInfoPopup::ShowTrack(int k)
{
	kind = k;
	bool fit = k == PLAYER_INFO_FIT || k == PLAYER_INFO_ZOOM;
	icon.SetImage(k == PLAYER_TRACK_AUDIO ? &audioData : fit ? &fitData : &subsData);
	title.SetText(k == PLAYER_TRACK_AUDIO ? "Audio" : k == PLAYER_INFO_FIT ? "Picture format" :
		k == PLAYER_INFO_ZOOM ? "Video Zoom" : "Subtitles");
	Refresh(); // its width, the places of the icon and the title
	shownAt = gettime();
	SetVisible(true);
}

void LookInfoPopup::Draw()
{
	if(!IsVisible())
		return;
	u64 now = gettime();
	if(diff_usec(shownAt, now) > 2000000)
	{
		SetVisible(false); // 2 s after the key
		return;
	}
	if(diff_usec(refreshedAt, now) > 250000)
		Refresh();
	GuiWindow::Draw();
}
