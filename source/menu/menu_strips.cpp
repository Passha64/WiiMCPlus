/****************************************************************************
 * WiiMC+
 * menu_strips.cpp - the strip under a file list (docs/PLAYER-STATE.md)
 *
 * Under the lists of Videos, Music and Online Media there is the strip of
 * the video paused behind the menu, the music strip, or nothing; the list
 * has fewer rows when a strip is there. Before, MenuBrowse() swapped them in
 * five places, each with its own test (the size of the list, a flag, a
 * search in the window) and one of them was wrong (a radio after a TV
 * channel kept the channel's strip, fix352). Now the strip shown is read
 * from the window itself, which one is wanted comes from the player manager
 * (PlayerStripFor), and every change goes through Show().
 ***************************************************************************/
#include <stdio.h>

#include "menu_internal.h"
#include "menu.h"
#include "player_state.h"

void BrowseStrips::Begin(int m, GuiWindow *strip, bool pathLine)
{
	menu = m;
	videoStrip = strip;
	showPath = pathLine;
	list = NULL;
	initial = PlayerStripFor(menu);
	if(initial != STRIP_NONE)
		printf("browser: strip under the list at the start: %s\n", PlayerStripName(initial));
}

int BrowseStrips::RowsFor(PlayerStripKind s)
{
	if(s == STRIP_NONE)
		return 11;
	// 9 above a strip (fix197, fix287), one less for the line with the path (fix321)
	return showPath ? 8 : 9;
}

PlayerStripKind BrowseStrips::Shown()
{
	if(videoStrip && mainWindow->Find(videoStrip))
		return STRIP_VIDEO;
	if(mainWindow->Find(audiobar))
		return STRIP_MUSIC;
	return STRIP_NONE;
}

bool BrowseStrips::Show(PlayerStripKind want, bool guiHeld)
{
	PlayerStripKind now = Shown();
	if(now == want)
		return false;

	if(!guiHeld)
		SuspendGui();

	if(videoStrip)
		mainWindow->Remove(videoStrip); // a window: its buttons go with it
	// the Music area keeps its strip: it holds the playlist
	if(want != STRIP_MUSIC && menu != MENU_BROWSE_MUSIC)
		mainWindow->Remove(audiobar);

	if(want == STRIP_VIDEO && videoStrip)
		mainWindow->Append(videoStrip);
	else if(want == STRIP_MUSIC && !mainWindow->Find(audiobar))
		mainWindow->Append(audiobar);

	if(list)
		list->ChangeSize(RowsFor(want));

	if(!guiHeld)
		ResumeGui();

	printf("browser: strip under the list: %s -> %s\n", PlayerStripName(now), PlayerStripName(want));
	return true;
}

bool BrowseStrips::DropVideoIfGone(bool guiHeld)
{
	if(Shown() != STRIP_VIDEO || VideoImgVisible())
		return false;
	return Show(menu == MENU_BROWSE_MUSIC ? STRIP_MUSIC : STRIP_NONE, guiHeld);
}

void BrowseStrips::UpdatePlaylistButtons()
{
	if(menu == MENU_BROWSE_MUSIC || Shown() != STRIP_MUSIC)
		return;
	bool want = PlayerPlaylistPlaying();
	if(audiobarForwardBtn->IsVisible() == want) // read from the bar, never a copy (new look: the play order is not in the mini player, the next song is)
		return;
	SuspendGui();
	AudiobarPlaylistButtons(want);
	ResumeGui();
	printf("browser: playlist buttons on the strip: %s\n", want ? "shown" : "hidden");
}

void BrowseStrips::End()
{
	if(videoStrip)
		mainWindow->Remove(videoStrip); // a local of MenuBrowse (fix222: never left behind)
	// in every area: before fix363 a song started in Videos left the music
	// strip in the window after the list closed
	mainWindow->Remove(audiobar);
	videoStrip = NULL;
	list = NULL;
}
