/****************************************************************************
 * WiiMC
 *
 * menu_musicsaver.cpp
 * The screensaver while a song is loaded (fix190, user's request)
 *
 * The usual screensaver (menu_screensaver.cpp) moves the logo with the song's
 * title every 6 s. With a song loaded this one is used instead. Two things
 * only (user's choice), one after the other (dimmed by the Wii), each time in a new
 * place with a slow fade, so nothing burns into a CRT left on for hours:
 *
 * - the album: cover (or a note), album name (the title if it has none),
 *   artist, for ALBUM_SECS;
 * - the time, for CLOCK_SECS.
 *
 * With no song any more (the playlist ended) only the time is shown. A new
 * song shows up at the next turn of the album. Any input wakes it up as
 * before (the GUI thread sets screensaverThreadHalt): no fade on the way out.
 *
 * Runs in the screensaver thread (ScreensaverThread calls RunMusicSaver).
 * Its elements are its own: it takes mainWindow under SuspendGui and gives
 * it back the same way; the shared music bar is not touched.
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <ogc/lwp_watchdog.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "wiimc.h"
#include "settings.h"
#include "player.h"
#include "fileop.h"     // StripExt
#include "filelist.h"   // nav_music_png
#include "menu_screenarea.h" // ScreenAreaSaverEdges

#define ALBUM_SECS   90        // the album is shown...
#define CLOCK_SECS   30        // ...then the time
#define SHOW_ALPHA   255       // full: the dimming is the Wii's own (screen burn-in
                               // reduction in the Wii settings, HW_VIDIM): ours on top
                               // of it left almost nothing to see (fix192/193)
#define COVER_SIZE   240       // multiple of 4 (blocks of the texture)
#define ALBUM_W      300       // the album view: cover, album, artist
#define ALBUM_H      (COVER_SIZE + 76)
#define CLOCK_W      320       // the clock view
#define CLOCK_H      100

bool MusicSaverWanted()
{
	// Online Media keeps its own screensaver (radio artwork, banners)
	return Player_IsPlaying() && Player_IsAudioOnly() && menuCurrent != MENU_BROWSE_ONLINEMEDIA;
}

// tag text without the spaces at the end (as AudioNowPlayingCallback)
static void TagText(char *tag, char *out, int outlen)
{
	out[0] = 0;
	if(!tag)
		return;
	int i = strlen(tag) - 1;
	while(i >= 0 && tag[i] == ' ')
		tag[i--] = 0;
	snprintf(out, outlen, "%s", tag);
	free(tag);
}

// a place for a view of w x h, far enough from the last one, inside the
// edges of every screensaver (ScreenAreaSaverEdges, user 26/11)
static void NewPlace(int w, int h, int *x, int *y)
{
	float l, t, r, b;
	ScreenAreaSaverEdges(&l, &t, &r, &b);
	int minX = (int)l, minY = (int)t;
	int maxX = (int)r - w, maxY = (int)b - h;
	int nx = minX, ny = minY;
	for(int tries = 0; tries < 10; tries++)
	{
		nx = minX + (maxX > minX ? rand() % (maxX - minX + 1) : 0);
		ny = minY + (maxY > minY ? rand() % (maxY - minY + 1) : 0);
		if(abs(nx - *x) + abs(ny - *y) >= 120)
			break;
	}
	*x = nx;
	*y = ny;
}

// fades a view in or out in about 0.6 s; false if woken up meanwhile.
// The alpha is one int read by the GUI thread: no need to stop the drawing
static bool Fade(GuiWindow *v, int from, int to)
{
	for(int i = 1; i <= 15; i++)
	{
		if(screensaverThreadHalt)
			return false;
		v->SetAlpha(from + (to - from) * i / 15);
		usleep(40*1000);
	}
	return true;
}

// the time on the Wii's clock (as set in the Wii Menu), "21:47"
static void ClockText(char *out, int outlen, int *minute)
{
	time_t tt = time(NULL);
	struct tm tmv;
	localtime_r(&tt, &tmv);
	snprintf(out, outlen, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
	*minute = tmv.tm_min;
}

void RunMusicSaver()
{
	GuiWindow root(screenwidth, screenheight);

	// the album: cover (or a note on a dark square), album name, artist
	GuiWindow albumView(ALBUM_W, ALBUM_H);
	albumView.SetVisible(false);
	GuiImage coverBox(COVER_SIZE, COVER_SIZE, (GXColor){40, 40, 40, 255});
	coverBox.SetPosition((ALBUM_W - COVER_SIZE)/2, 0);
	GuiImageData noteData(nav_music_png);
	GuiImage note(&noteData);
	note.SetPosition((ALBUM_W - note.GetWidth())/2, (COVER_SIZE - note.GetHeight())/2);
	GuiImage cover;
	cover.SetVisible(false);
	GuiText album(NULL, 22, (GXColor){255, 255, 255, 255});
	album.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	album.SetPosition(0, COVER_SIZE + 14);
	album.SetMaxWidth(ALBUM_W);
	GuiText artist(NULL, 18, (GXColor){200, 200, 200, 255});
	artist.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	artist.SetPosition(0, COVER_SIZE + 44);
	artist.SetMaxWidth(ALBUM_W);
	albumView.Append(&coverBox);
	albumView.Append(&note);
	albumView.Append(&cover);
	albumView.Append(&album);
	albumView.Append(&artist);

	// the time
	GuiWindow clockView(CLOCK_W, CLOCK_H);
	clockView.SetVisible(false);
	GuiText clock(NULL, 80, (GXColor){255, 255, 255, 255});
	clock.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	clockView.Append(&clock);

	root.Append(&albumView);
	root.Append(&clockView);

	SuspendGui();
	GuiWindow *oldWindow = mainWindow;
	mainWindow = &root;
	ResumeGui();

	GuiImageData *coverData = NULL;
	u32 coverShown = 0;     // SongCoverVersion() of the cover on screen
	GuiWindow *view = NULL; // the view on screen
	int x = -1000, y = -1000, minuteShown = -1;
	u64 viewStart = 0;

	while(!screensaverThreadHalt)
	{
		bool song = Player_IsPlaying() && Player_IsAudioOnly();
		SongCoverPoll(); // the player screen does it too: it has its own lock

		// time for the other view
		if(!view || diff_sec(viewStart, gettime()) >= (u32)(view == &albumView ? ALBUM_SECS : CLOCK_SECS))
		{
			GuiWindow *next = (view == &albumView || !song) ? &clockView : &albumView;

			if(view && !Fade(view, view->GetAlpha(), 0))
				break;

			char a[1024], b[256], hm[8]; // a file name in UTF-8 can pass 255 bytes
			// a radio (no length): as the player shows it, the station (the
			// name in the user's list) and the song on air under it. It has
			// no tags: the end of its address came out ("80sexitos", user 25/11)
			bool radio = next == &albumView && IsWebAddress(loadedFile) && Player_GetDuration() <= 0;
			if(radio)
			{
				// nowPlayingLine (menu.cpp): 1 song, 2 artist, 3 station; with
				// no title 1 is the station itself
				const char *station = loadedFileDisplay[0] && !IsWebAddress(loadedFileDisplay) ?
					loadedFileDisplay : nowPlayingLine[3][0] ? nowPlayingLine[3] : nowPlayingLine[1];
				snprintf(a, sizeof(a), "%s", station);
				b[0] = 0;
				// no title on air: line 1 is the server's name, line 2 "Internet Stream"
				bool hasSong = nowPlayingLine[1][0] && strcmp(nowPlayingLine[1], station) != 0 &&
					strcmp(nowPlayingLine[2], "Internet Stream") != 0;
				if(hasSong && nowPlayingLine[3][0] && nowPlayingLine[2][0])
					snprintf(b, sizeof(b), "%s \xc2\xb7 %s", nowPlayingLine[2], nowPlayingLine[1]);
				else if(hasSong)
					snprintf(b, sizeof(b), "%s", nowPlayingLine[1]);
			}
			else if(next == &albumView)
			{
				TagText(Player_GetAlbum(), a, sizeof(a));
				if(!a[0])
					TagText(Player_GetTitle(), a, sizeof(a));
				if(!a[0]) // no tags: the file name, as the music bar
				{
					char *s = strrchr(loadedFile, '/');
					snprintf(a, sizeof(a), "%s", s ? s + 1 : loadedFile);
					StripExt(a);
				}
				TagText(Player_GetArtist(), b, sizeof(b));
			}
			else
				ClockText(hm, sizeof(hm), &minuteShown);

			GuiImageData *oldCover = NULL;
			SuspendGui();
			if(view)
				view->SetVisible(false);
			if(next == &albumView)
			{
				album.SetText(a);
				artist.SetText(b);
				if(SongCoverVersion() != coverShown)
				{
					coverShown = SongCoverVersion();
					oldCover = coverData;
					coverData = SongCoverDecode();
					cover.SetImage(coverData);
					if(coverData)
					{
						// scaled around the centre of its own size (as menu_player.cpp)
						cover.SetScale(COVER_SIZE, COVER_SIZE);
						int sw = (int)(coverData->GetWidth() * cover.GetScaleX());
						int sh = (int)(coverData->GetHeight() * cover.GetScaleY());
						cover.SetPosition((ALBUM_W - sw)/2, (COVER_SIZE - sh)/2);
					}
					cover.SetVisible(coverData != NULL);
					note.SetVisible(coverData == NULL);
				}
				NewPlace(ALBUM_W, ALBUM_H, &x, &y);
			}
			else
			{
				clock.SetText(hm);
				NewPlace(CLOCK_W, CLOCK_H, &x, &y);
			}
			next->SetPosition(x, y);
			next->SetAlpha(0);
			next->SetVisible(true);
			ResumeGui();
			delete oldCover; // off the screen now

			view = next;
			viewStart = gettime();
			if(!Fade(view, 0, SHOW_ALPHA))
				break;
		}

		// the time shown changes with the minute
		if(view == &clockView)
		{
			char hm[8];
			int minute;
			ClockText(hm, sizeof(hm), &minute);
			if(minute != minuteShown)
			{
				clock.SetText(hm); // texts have their own lock
				minuteShown = minute;
			}
		}

		// as the usual screensaver: shut down after long inactivity, but
		// not while music plays
		if(WiiSettings.inactivityShutdown > 0 &&
			!(Player_IsAudioOnly() && !Player_IsPaused()) &&
			diff_sec(ssTimer, gettime()) > (u32)(WiiSettings.inactivityShutdown*3600))
		{
			ExitRequested = true;
			ShutdownRequested = true;
		}

		usleep(100*1000);
	}

	// woken up: give the screen back at once
	SuspendGui();
	mainWindow = oldWindow;
	if(WiiSettings.screenDim == 1)
		*HW_VIDIM &= ~1 << 7; // the dimming the GUI thread may have turned on
	dontdim = false;
	ssIsActive = false;
	ResumeGui();
	delete coverData;
}
