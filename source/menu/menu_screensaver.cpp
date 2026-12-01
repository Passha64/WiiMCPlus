/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * menu_screensaver.cpp
 * Split from menu.cpp: the screensaver thread and the artwork it shows
 ***************************************************************************/

#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <wiiuse/wpad.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "player_state.h"
#include "wiimc.h"
#include "settings.h"
#include "player.h"
#include "filebrowser.h"
#include "fileop.h"      // FindFile, selectLoadedFile, foundArt
#include "filelist.h"

extern "C" {
extern unsigned int *xfb[2];
}

extern bool isDynamic;
extern char curTheme[];

bool ssFirst = true;
int lessPos = 0;
bool changeDirection = true;
bool bannerSSactive = false;
bool ssIsActive = false; // for tiled rendering in ss
bool doneSafe = true;
//testing overlay

GuiImage *thumbImg;
int thumbHeight = 188;

// random number in [lo, hi]; lo when the range is empty
static int RandRange(int lo, int hi)
{
	if(hi <= lo)
		return lo;
	return lo + rand() % (hi - lo + 1);
}

void *ScreensaverThread(void *arg)
{
	GuiWindow *oldWindow;

	GuiImageData logoLarge(ThemeLogoLarge()); // the theme may change: set again below (fix245)
	GuiImage logoLargeImg(&logoLarge);
	logoLargeImg.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	static int logoReset;

	// This isn't really needed, it also brings a small problem if one changes the style from the gui.
	//GuiWindow w(WiiSettings.screensaverArt == ART_SIDE ? logoLargeImg.GetWidth()-140 : logoLargeImg.GetWidth(),
		//		logoLargeImg.GetHeight()+100);
	//GuiWindow w(logoLargeImg.GetWidth()-140, logoLargeImg.GetHeight()+100);
	GuiWindow w(logoLargeImg.GetWidth(), logoLargeImg.GetHeight()+100);
	if((menuCurrent == MENU_BROWSE_MUSIC && WiiSettings.screensaverArt < ART_FULL) || (menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit == 0))
		w.Append(&logoLargeImg);
	w.SetPosition(screenwidth/2-w.GetWidth()/2, screenheight/2-w.GetHeight()/2);

	int threadsleep;

	while(1)
	{
		LWP_SuspendThread (screensaverthread);

		if(screensaverThreadHalt == 2)
			break;

		// a song is loaded: the music screensaver (menu_musicsaver.cpp, fix190)
		if(MusicSaverWanted())
		{
			RunMusicSaver();
			if(screensaverThreadHalt == 2)
				break;
			continue;
		}

		// a video paused behind the menu, or nothing plays: the logo bounces
		// (menu_videosaver.cpp, user 25/11 and 26/11)
		if(LogoSaverWanted())
		{
			RunLogoSaver();
			if(screensaverThreadHalt == 2)
				break;
			continue;
		}

		oldWindow = mainWindow;

		SuspendGui();
		logoLarge.SetImage(ThemeLogoLarge(), 0); // same size in every theme
		audiobar->Remove(audiobarNowPlayingBtn);
		NowPlayingLinesFull(); // hidden in the music player's bar (fix278)

		for(int i=1; i < 4; i++)
			audiobarNowPlaying[i]->SetMaxWidth(logoLargeImg.GetWidth());

		w.Append(audiobarNowPlayingBtn);
		audiobarNowPlayingBtn->SetPosition(-8, logoLargeImg.GetHeight()+20);

		static bool correctss;
		oldWindow->Remove(thumbImg);
		if(thumbImg != NULL && audiobarNowPlayingBtn->IsVisible() && WiiSettings.screensaverArt) {
			selectLoadedFile = true;
			FindFile();
			if(foundArt) { // found the file
				w.Append(thumbImg);
				thumbImg->SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
				switch(WiiSettings.screensaverArt) {
					case ART_TOP:
						//thumbImg->SetPosition(4, -96); // Type Top
						thumbImg->SetPosition(4, -80);
						
						//banner ss
						//hide text info
						if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0) {
							if(audiobarNowPlayingBtn->IsVisible())
								audiobarNowPlayingBtn->SetVisible(false);
						}
					/*	if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0) {
							thumbImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
							thumbImg->SetPosition(((thumbImg->GetWidth()*thumbImg->GetScaleX())-screenwidth)/2, (448-screenheight)/2);
							thumbImg->SetScale(448, screenheight-32);
							if(audiobarNowPlayingBtn->IsVisible())
								audiobarNowPlayingBtn->SetVisible(false);
							if (CONF_GetAspectRatio() == CONF_ASPECT_16_9) {
								w.SetPosition(586, 170);
							} else
							w.SetPosition(372, 170);
						} */
						break;
					case ART_SIDE:
						//thumbImg->SetPosition(-189, -16); // Type Side
						thumbImg->SetPosition(-189, -2);
						
						// Only do this once per run?
						w.SetPosition(208, 170);
						
						//banner ss
						//hide text info
						if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0) {
							if(audiobarNowPlayingBtn->IsVisible())
								audiobarNowPlayingBtn->SetVisible(false);
						}
						break;
					case ART_FULL:
						thumbImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
						thumbImg->SetPosition(((thumbImg->GetWidth()*thumbImg->GetScaleX())-screenwidth)/2, (448-screenheight)/2);
						thumbImg->SetScale(448, screenheight-32);
						//hide text info
						if(audiobarNowPlayingBtn->IsVisible())
							audiobarNowPlayingBtn->SetVisible(false);
						
						if (CONF_GetAspectRatio() == CONF_ASPECT_16_9) {
							w.SetPosition(586, 170);
						} else
						w.SetPosition(372, 170);
						break;
					case ART_FULL_ALT:
						thumbImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
						thumbImg->SetPosition(((thumbImg->GetWidth()*thumbImg->GetScaleX())-screenwidth)/2, (448-screenheight)/2);
						thumbImg->SetScale(448, screenheight-32);
						//hide text info
						if(audiobarNowPlayingBtn->IsVisible())
							audiobarNowPlayingBtn->SetVisible(false);
						
						if (CONF_GetAspectRatio() == CONF_ASPECT_16_9) {
							w.SetPosition(586, 170);
						} else
						w.SetPosition(372, 170);
						break;
				} // 16:9 messes up width, og 0=T -170=S
				w.Remove(&logoLargeImg);
				dontdim = true;
				correctss = true;
				foundArt = false;
			} else if(menuCurrent == MENU_BROWSE_ONLINEMEDIA && audiobarNowPlayingBtn->IsVisible()) {
				selectLoadedFile = true;
				FindFile();
				//This code only hits if the playing file is not highlighted.
				
				w.Append(thumbImg);
				thumbImg->SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM); // should be bottom, for poster art being of inconsistent size
				switch(WiiSettings.screensaverArt) {
					case ART_TOP:
						//thumbImg->SetPosition(4, -96); // Type Top
						thumbImg->SetPosition(4, -80);
						
						break;
					case ART_SIDE:
						//thumbImg->SetPosition(-189, -16); // Type Side
						thumbImg->SetPosition(-189, -2);
						
						// Only do this once per run?
						w.SetPosition(208, 170);
						break;
					case ART_FULL:
						thumbImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
						thumbImg->SetPosition(((thumbImg->GetWidth()*thumbImg->GetScaleX())-screenwidth)/2, (448-screenheight)/2);
						thumbImg->SetScale(448, screenheight-32);
						//hide text info
						if(audiobarNowPlayingBtn->IsVisible())
							audiobarNowPlayingBtn->SetVisible(false);
						
						if (CONF_GetAspectRatio() == CONF_ASPECT_16_9) {
							w.SetPosition(586, 170);
						} else
						w.SetPosition(372, 170);
						break;
					case ART_FULL_ALT:
						thumbImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
						thumbImg->SetPosition(((thumbImg->GetWidth()*thumbImg->GetScaleX())-screenwidth)/2, (448-screenheight)/2);
						thumbImg->SetScale(448, screenheight-32);
						//hide text info
						if(audiobarNowPlayingBtn->IsVisible())
							audiobarNowPlayingBtn->SetVisible(false);
						
						if (CONF_GetAspectRatio() == CONF_ASPECT_16_9) {
							w.SetPosition(586, 170);
						} else
						w.SetPosition(372, 170);
						break;
				} // 16:9 messes up width, og 0=T -170=S
				w.Remove(&logoLargeImg);
				dontdim = true;
				correctss = true;
				foundArt = false;
			} else if (menuCurrent != MENU_BROWSE_VIDEOS){
				w.Remove(thumbImg);
				if(WiiSettings.screensaverArt < ART_FULL)
					w.Append(&logoLargeImg);
				correctss = false;
			}
		}
		
		if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0 && thumbImg) {
			// Prevent file thumbs from appearing in the ss
			thumbImg->SetVisible(false);
			
			// If you select 'no' for cover art in ss, you'll get the logo stuck in the BG.
			w.Remove(&logoLargeImg);
			
			// NOTE: when using this variant of the screensaver, it may be best to disable burn-in reduction.
			
			w.Append(thumbImg);
			thumbImg->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
			thumbImg->SetPosition(((thumbImg->GetWidth()*thumbImg->GetScaleX())-screenwidth)/2, (448-screenheight)/2);
			thumbImg->SetScale(978, 550);
			// Hide text info
			if(audiobarNowPlayingBtn->IsVisible())
				audiobarNowPlayingBtn->SetVisible(false);
		}
		
		if((menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit == 0 && (!thumbImg || !thumbImg->IsVisible()) && !audiobarNowPlayingBtn->IsVisible() && WiiSettings.screensaverArt < ART_FULL)
			 || !WiiSettings.screensaverArt) {
			if(thumbImg) w.Remove(thumbImg);
			w.Append(&logoLargeImg);
			correctss = false;
		}
		
		// fix191: the full-screen cover is dimmed (the dimming of the Wii
		// settings is off while a cover is shown: dontdim)
		w.SetAlpha(WiiSettings.screensaverArt >= ART_FULL ? 170 : 255);
		mainWindow = &w;
		ResumeGui();

		while(1)
		{
			//hack for reconnecting audio streams
		/*	if(waitReload && reloadTimer == 0)
				reloadTimer = gettime();
			if(waitReload && loadedFile[0] != 0 && diff_sec(reloadTimer, gettime()) > 6) {
				waitReload = 0;
				reloadTimer = 0;
				
				FindNextFile(true);
				
				//LoadNewFile();
				//it keeps crashing but works sometimes.
				
				//wiiLoadFile(loadedFile, NULL);
			}*/
			//if I could just test with a fake button press
			
			
			threadsleep = 1000*1000*6; // 6 sec
			if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0) {
				//VIDEO_WaitVSync();
			//	threadsleep = 1000*100; //works well, but skippy
				threadsleep = CONF_GetAspectRatio() == CONF_ASPECT_4_3 ? 1000*56 : 1000*100;
				//threadsleep = 0;
			}
		/*	static vu16* const _vigReg = (vu16*)0xCC002030;
			if(*_vigReg == 0x120E || *_vigReg == 0x1107) {
				*_vigReg = 0x1001; //0x1001(30fps), 0x120E(480p60fps) 0x1107(480i60fps)
			}*/
		//	thumbImg->Draw();
		//	Menu_Render();

			while(threadsleep > 0)
			{
				if(screensaverThreadHalt != 0 && doneSafe)
					goto done;
				usleep(THREAD_SLEEP);
				threadsleep -= THREAD_SLEEP;
				
				// For video showcase
			/*	if(userInput[0].pad.btns_d & PAD_TRIGGER_Z) {
					Player_Stop(); // end this song
					Player_WaitStopped();
					musicSkipRequested = true; // next song also in "single" mode
					FindNextFile(true); // find next song
				} */
			/*	if(ssUpdateArt) {
					streamtitle_changed = 1;
					//update_art = true;
					ssUpdateArt = false;
				} */
			}

		//	for(j=1;j<4;++j)
			//	audiobarNowPlaying[j]->GetTextWidth();
			int al;
			int max = 188;
		/*	for(j=1;j<4;++j) {
				if(audiobarNowPlaying[j]->GetTextWidth() > 185) {
					max = audiobarNowPlaying[j]->GetTextWidth();
					break;
				} else {
					max = 185;
					continue;
				}
			}*/
			if(MAX(audiobarNowPlaying[1]->GetTextWidth(), audiobarNowPlaying[2]->GetTextWidth()) > audiobarNowPlaying[3]->GetTextWidth())
				al = MAX(audiobarNowPlaying[1]->GetTextWidth(), audiobarNowPlaying[2]->GetTextWidth());
			else
				al = audiobarNowPlaying[3]->GetTextWidth(); // really grasping at straws here.
			
			// Detect really long titles/artists/albums
			for(int j=1;j<4;++j) {
				if(audiobarNowPlaying[j]->GetTextWidth() > 347)
					al = 336;
			}
			// Current: give me size: 430,507 // Amadeus
			// Limit:   give me size: 340,347
			
			if(al > max)
				max = al;
			
			int x=0,y=0;
/*
			while(x < 30 || x > (screenwidth-w.GetWidth()-30))
				x = (int)(((double)rand() / double(RAND_MAX + 1.0)) * screenwidth);
			while(y < 30 || y > (screenheight-w.GetHeight()-30))
				y = (int)(((double)rand() / double(RAND_MAX + 1.0)) * screenheight);
*/
			if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0) {
				;
			} else {
			// these were rand() loops that never ended when the range was empty
			// (tall covers, long titles): the screensaver froze
			if(correctss && WiiSettings.screensaverArt == ART_TOP) {
				x = RandRange(30, screenwidth-max-30);
				y = RandRange(thumbHeight-72, screenheight-w.GetHeight()-30);
			} else if(correctss && WiiSettings.screensaverArt == ART_SIDE) {
				x = RandRange(210, screenwidth-max-30);
				y = RandRange(thumbHeight-172+30, screenheight-w.GetHeight()-30);
			} else {
				x = RandRange(30, screenwidth-w.GetWidth()-30);
				y = RandRange(30, screenheight-w.GetHeight()-30);
			}
			}
			
			// Sometimes this happens when it shouldn't, fixit
			if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit == 0 && !audiobarNowPlayingBtn->IsVisible() && WiiSettings.screensaverArt < ART_FULL) {
				++logoReset;
				if(logoReset > 1) {
					if(thumbImg) w.Remove(thumbImg);
				//	if(WiiSettings.screensaverArt != ART_FULL)
						w.Append(&logoLargeImg);
					correctss = false;
					logoReset = 0;
				}
			} else
				logoReset = 0; //check if this fixes it.

			if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0) {
				if (CONF_GetAspectRatio() == CONF_ASPECT_16_9) {
					x = 530;
					y = 170;
				} else {
					x = 420;
					y = 170;
				}
			} else if(WiiSettings.screensaverArt >= ART_FULL && thumbImg != NULL) {
				x = CONF_GetAspectRatio() == CONF_ASPECT_16_9 ? 586 : 372;
				y = 170;
				
				if(WiiSettings.screensaverArt == ART_FULL_ALT)
					x = CONF_GetAspectRatio() == CONF_ASPECT_16_9 ? rand() % (750 + 1 - 422) + 422 :
							rand() % (440 + 1 - 300) + 300;
				else
					x += RandRange(-80, 80); // fix191: the full cover stood still for hours (CRT burn-in)
				y += RandRange(-16, 16); // the cover is 448 high: 32 lines to spare
			}

			if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0) {
				if(!changeDirection)
					++lessPos;
				else
					--lessPos;
				
				if(audiobarNowPlayingBtn->IsVisible())
					audiobarNowPlayingBtn->SetVisible(false);
					//w.Remove(audiobarNowPlayingBtn);
				
				// Hey! This should be a setting
			//	lessPos = 160;
				
				//if(lessPos > 2)
				if(thumbImg)
					thumbImg->SetVisible(true);
				w.SetPosition(x-lessPos, y);
			} else
				w.SetPosition(x, y);

			if(WiiSettings.inactivityShutdown > 0 && 
				!(Player_IsAudioOnly() && !Player_IsPaused()) &&
				diff_sec(ssTimer, gettime()) > (u32)(WiiSettings.inactivityShutdown*3600))
			{
				ExitRequested = true;
				ShutdownRequested = true;
			}
		}
done:
		SuspendGui();
		w.Remove(audiobarNowPlayingBtn);

		//artwork
		if(thumbImg) w.Remove(thumbImg);

		// To fix cover art appearing in the credits screen, exit immediately.
		if(creditsThreadHalt == 0)
			creditsThreadHalt = 1;
		// thumbImg only exists in areas with artwork (or Online Media); putting
		// back a missing/deleted image hung or crashed the GUI on wake-up
		if(thumbImg) {
			oldWindow->Append(thumbImg);
			ArtworkPanelRestore(); // back in the panel, under the line with the path (menu_artwork.cpp)
		}
		dontdim = false;
		foundArt = false; // doing this in the loop doesn't work right.
		
		//For video tab ss (banner shift)
		ssFirst = true;
		changeDirection = true;
		lessPos = 0;
		bannerSSactive = false;
		ssIsActive = false;
		if(menuCurrent == MENU_BROWSE_VIDEOS && WiiSettings.bannerLimit != 0 && thumbImg) {
			thumbImg->SetVisible(false);
		}
		if(!audiobarNowPlayingBtn->IsVisible())
			audiobarNowPlayingBtn->SetVisible(true);

		if(WiiSettings.screensaverArt >= ART_FULL && thumbImg) {
			if (thumbImg->GetWidth() == 256)
				thumbImg->SetScale(256, screenheight-100);
			else
				thumbImg->SetScale(188, screenheight-100);
			
			if(!audiobarNowPlayingBtn->IsVisible() && Player_IsAudioOnly())
				audiobarNowPlayingBtn->SetVisible(true);
		}

		// Fixes volume bar covered by artwork.
		if(menuCurrent == MENU_BROWSE_MUSIC || ((menuCurrent == MENU_BROWSE_ONLINEMEDIA || menuCurrent == MENU_BROWSE_VIDEOS) &&
				audiobarNowPlayingBtn->IsVisible() && Player_IsAudioOnly())) {
			if(creditsThreadHalt != 0)
				oldWindow->Append(audiobar);
		}

		// Check layer order, dolphin fails disconnecting remote in real-time.
		//ShowAudioVolumeLevelBar();

		//dynamic themes
		if(isDynamic) {
			ApplyTheme(); // theme=dynamic: another theme
		}

		if(WiiSettings.screenDim == 1)
			*HW_VIDIM &= ~1 << 7;

		audiobar->Append(audiobarNowPlayingBtn);
		AudiobarNowPlayingLayout(); // back in the music bar's place (fix197)
		mainWindow = oldWindow;
		ResumeGui();
		if(screensaverThreadHalt == 2)
			break;
	}
	return NULL;
}

//for debug
//int test_if_work = 0;


// Prevent hang if loading a file.

void ResumeScreensaverThread()
{
	if(screensaverthread == LWP_THREAD_NULL || guiShutdown)
		return;
	//else if(menuCurrent > MENU_BROWSE_ONLINEMEDIA)
	//	return;
	else if(PlayerIsOpening()) // player_state.cpp
		return;

	// quick fade for ss
	if(screensaverThreadHalt) {
		for(int i = 0; i <= 255; i += 25)
		{
			mainWindow->Draw();
			Menu_DrawRectangle(0,0,screenwidth,screenheight,(GXColor){0, 0, 0, i},1);
			Menu_Render();
		}
		for(int j=0;j < 2;++j)
			VIDEO_ClearFrameBuffer (vmode, xfb[j], COLOR_BLACK);
		// Solution for screensaverThreadHalt not always being accurate.
		ssIsActive = true;
		// Avoid undefined behavior by forcing setting off.
		if(!WiiSettings.screensaverArt)
			WiiSettings.bannerLimit = 0;
	}

	screensaverThreadHalt = 0;
	LWP_ResumeThread(screensaverthread);
}
