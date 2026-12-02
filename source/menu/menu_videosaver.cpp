/****************************************************************************
 * WiiMC+ menu_videosaver.cpp
 * The logo bouncing on the edges of the screen, as on the old DVD players:
 * at every bounce only "WII" takes another colour (bozza rimbalzo C: MC and
 * + keep theirs). A theme with its own logo: that picture bounces as it is.
 *
 * Used (user 25/11 and 26/11, scelta A) when a video is paused behind the
 * menu and when nothing plays at all; a song or a radio has its own
 * screensaver (menu_musicsaver.cpp). Slow and always moving: no point of a
 * CRT lit for long. Any input wakes it up (the GUI thread sets
 * screensaverThreadHalt), as the others.
 *
 * Two places, one bounce (LogoBounce):
 * - behind the menu: the screensaver thread (ScreensaverThread calls
 *   RunLogoSaver); it takes mainWindow under SuspendGui and gives it back
 *   the same way, as the music screensaver (menu_musicsaver.cpp);
 * - inside the player (user 25/11, instead of the black screen of fix191):
 *   the MPlayer thread draws it over the paused picture, VideoSaverPlayer*
 *   (video.cpp, PausedVideoBlank). The Wii's dimming stays as it is.
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <ogc/lwp_watchdog.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "wiimc.h"
#include "settings.h"
#include "player.h"
#include "filelist.h"
#include "utils/mem2_manager.h" // mem2_size: in the log
#include "look/look_logo.h"
#include "menu_screenarea.h"
#include "menu_videosaver.h"
#include "video.h" // Menu_DrawImgColor, Menu_DrawRectangle

#define STEP_MS    33      // a move every ... (30 a second)
#define SPEED_X    1.6f    // points a move: about 48 a second
#define SPEED_Y    1.2f
#define LOGO_SCALE 1.25f   // the built-in logo, 244x48, drawn at about 305x60

// the colours of WII, one per bounce: bright on black and not red or yellow,
// which are MC and + (bozza rimbalzo-C-colori)
static const GXColor wiiColours[] = {
	{255, 255, 255, 255}, // white
	{ 90, 200, 255, 255}, // light blue
	{120, 230, 140, 255}, // green
	{190, 140, 255, 255}, // violet
	{ 80, 230, 210, 255}, // turquoise
	{255, 150, 220, 255}, // pink
};
#define WII_COLOURS (int)(sizeof(wiiColours) / sizeof(wiiColours[0]))

// where the logo is and where it goes; the same in both places
struct LogoBounce
{
	float x, y, dx, dy;
	float minX, maxX, minY, maxY;
	int colour;

	// lw x lh: the logo as drawn. The edges it bounces on: those of the
	// visible area (user 25/11: it turned back before them), the Interface
	// Zoom taken away (ScreenAreaSaverEdges, the same for every screensaver)
	void Start(int lw, int lh)
	{
		float l, t, r, b;
		ScreenAreaSaverEdges(&l, &t, &r, &b);
		minX = l; maxX = r - lw;
		minY = t; maxY = b - lh;
		if(maxX <= minX) maxX = minX + 1;
		if(maxY <= minY) maxY = minY + 1;
		// somewhere inside, going down and to the right or left
		x = minX + rand() % (int)(maxX - minX);
		y = minY + rand() % (int)(maxY - minY);
		dx = (rand() & 1) ? SPEED_X : -SPEED_X;
		dy = SPEED_Y;
		colour = 0;
	}

	// one move; true if it bounced (WII takes the next colour)
	bool Step()
	{
		x += dx;
		y += dy;
		bool bounced = false;
		if(x <= minX || x >= maxX)
		{
			dx = -dx;
			x = x <= minX ? minX : maxX;
			bounced = true;
		}
		if(y <= minY || y >= maxY)
		{
			dy = -dy;
			y = y <= minY ? minY : maxY;
			bounced = true;
		}
		if(bounced)
			colour = (colour + 1) % WII_COLOURS;
		return bounced;
	}
};

// the scale of the logo: the built-in one at LOGO_SCALE; a theme's as tall
// as that, at most 360 wide
static float LogoScale(GuiImageData *themePic)
{
	if(!themePic)
		return LOGO_SCALE;
	float s1 = (48 * LOGO_SCALE) / themePic->GetHeight();
	if(themePic->GetWidth() * s1 > 360) s1 = 360.0f / themePic->GetWidth();
	return s1;
}

bool LogoSaverWanted()
{
	if(VideoImgVisible())
		return true; // a video paused, its picture behind the menu
	// nothing plays (user 26/11, scelta A); the banners of the Videos area
	// (bannerLimit) keep their own screensaver
	return !Player_IsPlaying() && !(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0);
}

void RunLogoSaver()
{
	bool paused = VideoImgVisible(); // for the log
	// nothing behind the logo: the screen is black by itself, as in the music
	// screensaver (a 640x480 picture of black took 1.2 MB of the GUI's memory,
	// already full with the paused video's picture: on the Wii the screen
	// stayed black, user 25/11)
	GuiWindow root(screenwidth, screenheight);

	// the logo: the theme's picture, or the built-in one in its two parts
	GuiImageData *themePic = LookLogoThemePicture();
	GuiImageData wiiData(look_logo_wii_png), restData(look_logo_mcplus_png);
	GuiImage wii(themePic ? themePic : &wiiData), rest(&restData);
	float scale = LogoScale(themePic);
	if(themePic)
		rest.SetVisible(false);
	int lw = (int)(wii.GetWidth() * scale);
	int lh = (int)(wii.GetHeight() * scale);
	wii.SetScale(scale);
	rest.SetScale(scale);
	if(!themePic)
		wii.SetTint(wiiColours[0]);
	GuiWindow logo(lw, lh);
	// a scaled GuiImage aligned left/top is drawn from its own position
	// (GuiElement::GetLeft corrects the scale around the middle): at 0,0 the
	// drawn logo fills the window exactly. Before (fix460-478) it was moved by
	// half the growth, 30 x 6 points: past the right edge of a calibrated
	// area, short of the left one (user 26/11, banco salvaschermo-area-vuoto)
	wii.SetPosition(0, 0);
	rest.SetPosition(0, 0);
	logo.Append(&wii);
	logo.Append(&rest);
	root.Append(&logo);

	LogoBounce b;
	b.Start(lw, lh);
	logo.SetPosition((int)b.x, (int)b.y);

	SuspendGui();
	GuiWindow *oldWindow = mainWindow;
	mainWindow = &root;
	ssIsActive = true;
	ResumeGui();
	printf("screensaver: %s, the logo bounces (%s logo, pictures %s, GUI memory free %u KB, "
		"edges %d,%d - %d,%d)\n", paused ? "a video is paused" : "nothing plays",
		themePic ? "the theme's" : "the built-in",
		(themePic || (wiiData.GetImage() && restData.GetImage())) ? "ready" : "MISSING",
		(unsigned)(mem2_size(MEM2_GUI) / 1024), (int)b.minX, (int)b.minY, (int)(b.maxX + lw), (int)(b.maxY + lh));

	u64 ssTimer = gettime();
	while(!screensaverThreadHalt)
	{
		usleep(STEP_MS * 1000);
		if(b.Step() && !themePic)
			wii.SetTint(wiiColours[b.colour]);
		logo.SetPosition((int)b.x, (int)b.y); // ints read by the GUI thread: no lock needed

		// as the other screensavers: shut down after long inactivity
		if(WiiSettings.inactivityShutdown > 0 &&
			diff_sec(ssTimer, gettime()) > (u32)(WiiSettings.inactivityShutdown*3600))
		{
			ExitRequested = true;
			ShutdownRequested = true;
		}
	}

	// woken up: give the screen back at once
	SuspendGui();
	mainWindow = oldWindow;
	if(WiiSettings.screenDim == 1)
		*HW_VIDIM &= ~1 << 7; // the dimming the GUI thread may have turned on
	dontdim = false;
	ssIsActive = false;
	ResumeGui();
}

/****************************************************************************
 * Inside the player (user 25/11): the paused video, after the screensaver
 * delay, the logo bounces over a black screen instead of the screen going
 * black (fix191). The MPlayer thread draws it, in the menu's units
 * (ResetVideo_Menu done by the caller); the video stays paused and the
 * first key only brings its picture back (PausedVideoBlank, video.cpp)
 ***************************************************************************/
static bool playerOn = false;
static LogoBounce playerBounce;
static u64 playerLastStep = 0;
static u64 playerStartedAt = 0;
#define DIM_AFTER_MS 4000  // as the menu: dimmed 4 s after the screensaver starts
#define DIM_VEIL_MAX 128   // about half brightness (menu.cpp DIM_VEIL_ALPHA)
static GuiImageData *playerWii = NULL, *playerRest = NULL; // kept: made once

static GuiImageData *PlayerPicture(GuiImageData **rest)
{
	GuiImageData *themePic = NULL; // the built-in one always (see RunLogoSaver)
	if(themePic)
	{
		*rest = NULL;
		return themePic;
	}
	*rest = playerRest;
	return playerWii; // made by VideoSaverPlayerPrepare (fix550)
}

// fix550: the logo's pictures made in the menu's thread, before a file
// opens (LoadNewFile). Made at the first screensaver they came from the
// GUI's memory in the MPlayer thread, while the GUI's threads are stopped:
// one stopped holding that memory's lock left MPlayer waiting for ever, the
// paused picture frozen (user 01/12, Slam Dunk, 2 min of pause)
void VideoSaverPlayerPrepare()
{
	if(playerWii)
		return;
	playerWii = new GuiImageData(look_logo_wii_png);
	playerRest = new GuiImageData(look_logo_mcplus_png);
}

void VideoSaverPlayerStart()
{
	GuiImageData *rest, *pic = PlayerPicture(&rest);
	if(!pic)
	{
		static bool told = false;
		if(!told)
			printf("screensaver: the player's logo was not made before the video, none\n");
		told = true;
		return;
	}
	float s = LogoScale(rest ? NULL : pic);
	int lw = (int)(pic->GetWidth() * s), lh = (int)(pic->GetHeight() * s);
	playerBounce.Start(lw, lh);
	playerLastStep = gettime();
	playerStartedAt = playerLastStep;
	playerOn = true;
	printf("screensaver: the video is paused in the player, the logo bounces (%s logo, edges %d,%d - %d,%d)\n",
		rest ? "the built-in" : "the theme's", (int)playerBounce.minX, (int)playerBounce.minY,
		(int)(playerBounce.maxX + lw), (int)(playerBounce.maxY + lh));
}

void VideoSaverPlayerStop()
{
	if(playerOn)
		printf("screensaver: the player's logo stops, the paused picture again\n");
	playerOn = false;
}

bool VideoSaverPlayerOn()
{
	return playerOn;
}

void VideoSaverPlayerDraw()
{
	if(!playerOn)
		return;
	// moved by the time, not by the calls: drawn twice a frame with the
	// tiled rendering
	u64 now = gettime();
	while(diff_msec(playerLastStep, now) >= STEP_MS)
	{
		playerLastStep += millisecs_to_ticks(STEP_MS);
		playerBounce.Step();
	}

	// black over the paused picture, past the edges of the menu's area
	// (a calibrated area is smaller than the picture)
	Menu_DrawRectangle(-screenwidth, -screenheight, screenwidth * 3, screenheight * 3, (GXColor){0, 0, 0, 255}, 1);

	GuiImageData *rest, *pic = PlayerPicture(&rest);
	if(!pic || !pic->GetImage())
		return;
	float s = LogoScale(rest ? NULL : pic);
	int w = pic->GetWidth(), h = pic->GetHeight();
	// Menu_DrawImgColor scales around the middle of the picture
	f32 x = playerBounce.x - (w - w * s) / 2.0f, y = playerBounce.y - (h - h * s) / 2.0f;
	GXColor white = {255, 255, 255, 255};
	Menu_DrawImgColor(x, y, w, h, pic->GetImage(), 0, s, s, rest ? wiiColours[playerBounce.colour] : white, GX_TF_RGBA8);
	if(rest && rest->GetImage())
		Menu_DrawImgColor(x, y, w, h, rest->GetImage(), 0, s, s, white, GX_TF_RGBA8);

	// dimmed as the menu's screensaver (Burn-in Reduction of the Wii, user
	// 26/11: "it does not get darker"): a black veil fading in over a second
	if(WiiSettings.screenDim == 1)
	{
		u32 on = diff_msec(playerStartedAt, now);
		if(on > DIM_AFTER_MS)
		{
			u32 a = (on - DIM_AFTER_MS) * DIM_VEIL_MAX / 1000;
			if(a > DIM_VEIL_MAX) a = DIM_VEIL_MAX;
			Menu_DrawRectangle(-screenwidth, -screenheight, screenwidth * 3, screenheight * 3, (GXColor){0, 0, 0, (u8)a}, 1);
		}
	}
}
