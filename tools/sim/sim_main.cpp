/****************************************************************************
 * WiiMC+ simulator (tools/sim/README.md)
 *
 * sim_main.cpp: puts a screen together with WiiMC's own elements (the same
 * code as on the Wii) and writes what it draws to a PNG.
 *   wiimc-sim <screen> <out.png>
 * Screens: elenco (the list of the drafts: SMB > Video)
 ***************************************************************************/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <locale.h>
#include "libwiigui/gui.h"
#include "look/look.h"
#include "look/look_images.h" // SIM_THEME_DIR
#include "look/look_infopopup.h"
#include "player.h"
#include "menu_topbar.h"
#include "menu_pathline.h"
#include "menu_trackpanel.h"
#include "look/look_infopopup.h"
#include "menu.h"
#include "filebrowser.h"
#include "settings.h"
#include "filelist.h"
#include "sim.h"
#include "menu_letterjump.h"
#include "menu_settings.h"
#include "menu_screenarea.h"
#include <vector>
#include "utils/gettext.h"
#include "menu_internal.h"
#include "musicplaylist.h"
#include "wiimc.h"

extern GuiTrigger userInput[4];

// a list of entries for the browser (data, as the folder reading makes it)
static void FakeListIn(BROWSER *b, const char **names, const int *icons, int n, const char *dir)
{
	BROWSERENTRY *prev = NULL;
	b->first = NULL;
	for(int i = 0; i < n; i++)
	{
		BROWSERENTRY *e = (BROWSERENTRY *)calloc(1, sizeof(BROWSERENTRY));
		e->display = strdup(names[i]);
		char f[512];
		snprintf(f, sizeof(f), "%s%s", dir, names[i]);
		e->file = strdup(f);
		e->icon = icons[i];
		e->type = icons[i] == ICON_FOLDER ? TYPE_FOLDER : TYPE_FILE;
		e->pos = i;
		e->prior = prev;
		if(prev) prev->next = e; else b->first = e;
		prev = e;
	}
	b->numEntries = n;
	b->pageIndex = 0;
	b->selIndex = b->first;
}

static void FakeList(const char **names, const int *icons, int n) { FakeListIn(&browser, names, icons, n, ""); }

// SIM_FRAME (menu_internal.h): a screen's loop, each turn. The third turn
// draws mainWindow (the GUI thread on the Wii) and ends the loop
const char *simOut = "sim.png";
bool SimFrame()
{
	// the GUI thread: an update each turn (the callbacks, the fades); the
	// tenth turn is drawn, and the simulator ends there (a message's loop
	// would wait for its button)
	static int turns = 0;
	mainWindow->Update(&userInput[0]);
	SimClear(look.bg);
	mainWindow->Draw(); // every turn: the fades go on while drawing
	if(++turns < (getenv("SIM_TURNS") ? atoi(getenv("SIM_TURNS")) : 10))
		return false;
	SimSavePng(simOut);
	printf("-> %s\n", simOut);
	exit(0);
	return true;
}

int main(int argc, char **argv)
{
	const char *screen = argc > 1 ? argv[1] : "elenco";
	const char *out = argc > 2 ? argv[2] : "sim.png";

	setlocale(LC_CTYPE, "C.UTF-8"); // mbstowcs reads UTF-8, as newlib on the Wii
	if(getenv("SIM_WIDE")) screenwidth = 854; // 16:9 as video.cpp (the calibration on a 16:9 LCD, user 28/11)
	if(getenv("SIM_NOTE_STYLE")) lookNoteStyle = atoi(getenv("SIM_NOTE_STYLE")); // drafts of the note boxes
	if(getenv("SIM_NOTE_ALPHA")) lookNoteAlpha = atoi(getenv("SIM_NOTE_ALPHA"));
	WiiSettings.listRowSize = 1; // normal rows
	WiiSettings.scrollStyle = 5; // the defaults of settings_table.cpp that change the look
	WiiSettings.scrollShow = 0;
	// the drafts are in Italian: the same texts, the same widths
	if(getenv("SIM_ROWS")) WiiSettings.listRowSize = atoi(getenv("SIM_ROWS")); // 0 Compact, 1 Normal, 2 Medium
	// SIM_LANG: en, de, fr, es, pt, pt_br (Latin letters; the drafts are in Italian)
	{
		const char *l = getenv("SIM_LANG");
		WiiSettings.language = LANG_ITALIAN;
		static const struct { const char *code; int lang; } langs[] = {
			{ "en", LANG_ENGLISH }, { "de", LANG_GERMAN }, { "fr", LANG_FRENCH }, { "es", LANG_SPANISH },
			{ "pt", LANG_PORTUGUESE }, { "pt_br", LANG_BRAZILIAN_PORTUGUESE } };
		for(unsigned i = 0; l && i < sizeof(langs)/sizeof(langs[0]); i++)
			if(strcmp(l, langs[i].code) == 0) WiiSettings.language = langs[i].lang;
	}
	LoadLanguage();
	static WPADData noRemote;
	memset(&noRemote, 0, sizeof(noRemote));
	for(int i = 0; i < 4; i++) userInput[i].wpad = &noRemote;
	InitFreeType((u8 *)font_ttf, font_ttf_size);
	LookInit();
	// the theme of Settings as the app (ApplyTheme): SIM_THEME_VARIANT=n
	// (THEME_*), 0 the default (blue since 26/11)
	LookSetTheme(getenv("SIM_THEME_VARIANT") ? atoi(getenv("SIM_THEME_VARIANT")) : 0);
	// SIM_THEME=Wii: the colours of themes/<name>/theme.xml under SIM_THEME_DIR
	// (as on the SD: look_sdthemes.cpp)
	if(getenv("SIM_THEME_FILE"))
	{
		// the colours read by hand (no mxml here), the names of theme.xml in
		// the order of struct LookColors
		static const char *names[] = { "background", "bar", "barLine", "row", "rowAlt", "selection",
			"selectionRing", "text", "text2", "accent", "panel", "track", "fill", "logo1", "logo2", "bottomBar",
			"popup", "popupLine", "button", "buttonRing", "areaOn", "roundButton", "key", "keyOn", "field",
			"pill", "pillAlt", "pillRing", "pillOn", "pillRingOn",
			"roundOn", "mainRing", "mainRingOn", "capsule", "panelRing", "buttonAlt", "roundBg", "nextStrip", "nextRing", "stripHover" };
		FILE *f = fopen(getenv("SIM_THEME_FILE"), "rb");
		static char buf[8192];
		int n = f ? fread(buf, 1, sizeof(buf) - 1, f) : 0;
		if(f) fclose(f);
		buf[n] = 0;
		GXColor *c = (GXColor *)&look;
		unsigned long long given = 0;
		for(int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
		{
			char key[40];
			snprintf(key, sizeof(key), " %s=\"#", names[i]);
			char *p = strstr(buf, key);
			if(!p) { snprintf(key, sizeof(key), "\n%s=\"#", names[i]); p = strstr(buf, key); }
			if(!p) { snprintf(key, sizeof(key), "\t%s=\"#", names[i]); p = strstr(buf, key); }
			if(p)
			{
				// the value up to its quote, as look_sdthemes.cpp (a colour or two: 27/11)
				char val[64];
				const char *v = p + strlen(key) - 1;
				int k = 0;
				while(v[k] && v[k] != '"' && k < 63) { val[k] = v[k]; k++; }
				val[k] = 0;
				GXColor c2;
				u8 dir;
				if(!LookParseColour(val, &c[i], &c2, &dir))
					continue;
				lookGrad[i] = c2;
				lookGradDir[i] = dir;
				given |= 1ull << i;
			}
		}
		LookDeriveColours(c, given); // as look_sdthemes.cpp
		// SIM_THEME_DIR: the folder of that theme.xml, with its pictures, its
		// background (background.jpg), its corners and its bar (themes/classic)
		if(getenv("SIM_THEME_DIR"))
		{
			const char *dir = getenv("SIM_THEME_DIR");
			LookImagesUse(dir);
			char bg[1200];
			snprintf(bg, sizeof(bg), "%s/background.jpg", dir);
			LookBackgroundUse(bg);
			if(strstr(buf, "radius=\"0\""))
				lookRowRadius = 0;
			if(strstr(buf, "topBar=\"none\""))
				lookTopBarHidden = true;
		}
	}

	// SIM_DUMP_COLORS=file: the 16 colours of the theme, "name #rrggbb" a
	// line (tools/look/campionario.py)
	if(getenv("SIM_DUMP_COLORS"))
	{
		static const char *names[] = { "background", "bar", "barLine", "row", "rowAlt", "selection",
			"selectionRing", "text", "text2", "accent", "panel", "track", "fill", "logo1", "logo2", "bottomBar",
			"popup", "popupLine", "button", "buttonRing", "areaOn", "roundButton", "key", "keyOn", "field",
			"pill", "pillAlt", "pillRing", "pillOn", "pillRingOn",
			"roundOn", "mainRing", "mainRingOn", "capsule", "panelRing", "buttonAlt" };
		FILE *f = fopen(getenv("SIM_DUMP_COLORS"), "w");
		GXColor *c = (GXColor *)&look;
		for(int i = 0; f && i < 16; i++)
			fprintf(f, "%s #%02x%02x%02x\n", names[i], c[i].r, c[i].g, c[i].b);
		if(f) fclose(f);
	}

	GuiWindow w(screenwidth, screenheight);
	LookBox bg(screenwidth, screenheight, look.bg, 0);
	w.Append(&bg);
	// the picture of a theme of the SD over the colour, stretched to the
	// screen as ThemeBackgroundShow (menu_themes.cpp) does on the Wii
	GuiImage bgPic;
	if(LookBackground())
	{
		GuiImageData *d = LookBackground();
		bgPic.SetImage(d);
		bgPic.SetScaleX((screenwidth + 2 * LOOK_BG_OVER) / (float)d->GetWidth());
		bgPic.SetScaleY((screenheight + 2 * LOOK_BG_OVER) / (float)d->GetHeight());
		bgPic.SetPosition(-LOOK_BG_OVER, -LOOK_BG_OVER);
		w.Append(&bgPic);
	}
	TopBarSetupBackground(&w);
	GuiTrigger trigA;
	GuiButton *tabs[4] = {
		TopBarAddTab(look_area_video_png, "Video", MENU_BROWSE_VIDEOS, NULL, &trigA, NULL),
		TopBarAddTab(look_area_music_png, "Music", MENU_BROWSE_MUSIC, NULL, &trigA, NULL),
		TopBarAddTab(look_area_online_png, "Online Media", MENU_BROWSE_ONLINEMEDIA, NULL, &trigA, NULL),
		TopBarAddTab(look_area_settings_png, "Settings", MENU_SETTINGS, NULL, &trigA, NULL) };
	for(int i = 0; i < 4; i++) w.Append(tabs[i]);
	// SIM_HOVER=n: the pointer over the area n (0 Video .. 3 Settings)
	if(getenv("SIM_HOVER"))
		tabs[atoi(getenv("SIM_HOVER")) & 3]->SetState(STATE_SELECTED);
	logoBtn = TopBarLogo(); // as menu.cpp
	w.Append(logoBtn);

	simOut = out;
	// "cal-N": a page of Calibrate the TV (0 the start, 1 TV, 2 videos, 3
	// sound, 4 edges, 5 the end)
	if(strncmp(screen, "cal-", 4) == 0)
	{
		extern void CalibrateTV();
		setenv("SIM_CAL_PAGE", screen + 4, 1);
		if(getenv("SIM_CAL_SYSTEM")) WiiSettings.calAudio = 2; // the sound system chosen: the sync test shown
		if(getenv("SIM_CAL_CRT")) WiiSettings.calTv = 1; // a CRT chosen (with SIM_PROG=1: a CRT in 480p)
		SetupImages();
		mainWindow = &w;
		TopBarShowArea(MENU_SETTINGS);
		TopBarPlace();
		menuCurrent = MENU_SETTINGS_SCREEN;
		CalibrateTV(); // its loop draws (SIM_FRAME)
	}
	// "win-zoom", "win-pos", "win-area": the windows of the manual settings
	if(strncmp(screen, "win-", 4) == 0)
	{
		SetupImages();
		mainWindow = &w;
		TopBarShowArea(MENU_SETTINGS);
		TopBarPlace();
		WiiSettings.videoZoomHor = WiiSettings.videoZoomVert = 1;
		if(strcmp(screen + 4, "zoom") == 0) ScreenZoomWindow();
		else if(strcmp(screen + 4, "pos") == 0) ScreenPositionWindow();
		else ScreenAreaWindow();
	}
	// "imp-<section>": any page of the settings (user 28/11: the new pages)
	if(strncmp(screen, "imp-", 4) == 0)
	{
		static const struct { const char *n; int m; } pages[] = {
			{ "generale", MENU_SETTINGS_GLOBAL }, { "aspetto", MENU_SETTINGS_LOOK }, { "puntatore", MENU_SETTINGS_POINTER },
			{ "schermo", MENU_SETTINGS_SCREEN }, { "video", MENU_SETTINGS_VIDEOS }, { "musica", MENU_SETTINGS_MUSIC },
			{ "sottotitoli", MENU_SETTINGS_SUBTITLES }, { "salvaschermo", MENU_SETTINGS_ARTWORK }, { "online", MENU_SETTINGS_ONLINEMEDIA },
			{ "cartelle", MENU_SETTINGS_FOLDERS }, { "dvd", MENU_SETTINGS_DVD } };
		for(unsigned k = 0; k < sizeof(pages) / sizeof(pages[0]); k++)
			if(strcmp(screen + 4, pages[k].n) == 0)
			{
				SetupImages();
				mainWindow = &w;
				TopBarShowArea(MENU_SETTINGS);
				TopBarPlace();
				menuCurrent = pages[k].m;
				MenuSettingsSection(pages[k].m);
			}
	}
	if(strcmp(screen, "bozza-impostazioni") == 0 || strcmp(screen, "bozza-imp-video") == 0)
	{
		// the settings (the drafts: tema-Impostazioni, tema-ImpVideo): the
		// Wii's own screens, their loops draw (SIM_FRAME)
		SetupImages();
		mainWindow = &w;
		TopBarShowArea(MENU_SETTINGS);
		TopBarPlace();
		if(strcmp(screen, "bozza-impostazioni") == 0)
		{
			menuCurrent = MENU_SETTINGS;
			MenuSettings();
		}
		else
		{
			menuCurrent = MENU_SETTINGS_VIDEOS;
			MenuSettingsSection(MENU_SETTINGS_VIDEOS);
		}
	}
	if(strcmp(screen, "bozza-video") == 0 || strcmp(screen, "bozza-tv") == 0)
	{
		bool tv = strcmp(screen, "bozza-tv") == 0; // pl-TV: channel 3 of a list of 12, live
		// the draft pl-Video: Golden Boy 04 at 12:41 of 24:12, over a frame
		// of a video (tools/sim/dati/tramonto.png, the draft's sunset)
		static std::vector<unsigned char> frame;
		FILE *f = fopen(SIM_DIR "/dati/tramonto.png", "rb");
		if(f)
		{
			unsigned char buf[65536];
			size_t n;
			while((n = fread(buf, 1, sizeof(buf), f)) > 0)
				frame.insert(frame.end(), buf, buf + n);
			fclose(f);
		}
		// over the video only the bar: a window of its own
		static GuiWindow vw(screenwidth, screenheight);
		GuiImage *video = new GuiImage(new GuiImageData(frame.data()));
		vw.Append(video);
		if(tv)
		{
			static char names[12][32];
			static const char *np[12];
			static int icons[12];
			for(int i = 0; i < 12; i++)
			{
				snprintf(names[i], 32, "canale%d.m3u8", i + 1);
				np[i] = names[i];
				icons[i] = ICON_VIDEO;
			}
			FakeListIn(&browser, np, icons, 12, "http://tv.prova/");
			strcpy(loadedFile, "http://tv.prova/canale3.m3u8");
			strcpy(loadedFileDisplay, "Canale di prova");
			simPath = "Media online \xe2\x80\xba Canali TV";
			simSong = (SimSong){ 0, 0, false, 0, 0 };
		}
		else
		{
			strcpy(loadedFile, "smb1:/Anime/Golden Boy/Golden Boy 04.mkv");
			strcpy(loadedFileDisplay, "Golden Boy 04.mkv");
			simPath = "SMB prova \xe2\x80\xba Anime \xe2\x80\xba Golden Boy";
			simSong = (SimSong){ 761, 1452, false, 0, 0 };
			if(getenv("SIM_VIDEO_LEN")) { simSong.length = atoi(getenv("SIM_VIDEO_LEN")); simSong.pos = getenv("SIM_VIDEO_POS") ? atoi(getenv("SIM_VIDEO_POS")) : simSong.length / 2; } // a long video (user 29/11)
		}
		SetupImages();
		SetupVideobar();
		PrepareVideobar();
		vw.Append(videobar);
		vw.Append(trackPanel); // as menu.cpp (menu_trackpanel.cpp)
		mainWindow = &vw;
		// as menu.cpp when the video's GUI comes: the window shown (every
		// element visible), then what the layout hides hidden again
		vw.SetVisible(false);
		vw.SetVisible(true);
		VideobarShown();
		if(getenv("SIM_PANEL")) // the panel "Audio and subtitles" open, cursor on the subtitles
		{
			trackPanel->Open();
			// SIM_PANEL=giu:N: N times down in the languages (the column
			// scrolls); otherwise to the subtitles
			int downs = strncmp(getenv("SIM_PANEL"), "giu:", 4) == 0 ? atoi(getenv("SIM_PANEL") + 4) : -1;
			for(int i = 0; i < (downs < 0 ? 1 : downs); i++)
			{
				userInput[0].wpad->btns_d = downs < 0 ? WPAD_BUTTON_RIGHT : WPAD_BUTTON_DOWN;
				trackPanel->Update(&userInput[0]);
			}
			userInput[0].wpad->btns_d = 0;
		}
		vw.Update(&userInput[0]); // the callbacks (the line, the times)
		SimClear(look.bg);
		vw.Draw();
		if(getenv("SIM_FIT")) // the window of the Format button (Fill)
		{
			Player_NextFit();
			infoPopup = new LookInfoPopup();
			infoPopup->ShowTrack(PLAYER_INFO_FIT);
			infoPopup->Draw();
		}
		SimSavePng(out);
		printf("%s -> %s\n", screen, out);
		return 0;
	}
	else if(strcmp(screen, "bozza-musica") == 0 || strcmp(screen, "bozza-radio") == 0 || strcmp(screen, "bozza-coda") == 0)
	{
		bool queue = strcmp(screen, "bozza-coda") == 0; // mu-Compatto: the player on top, the queue under it
		bool radio = strcmp(screen, "bozza-radio") == 0; // pl-Radio: a live station from Online Media
		// the draft pl-Musica: Prove WiiMC, 12 songs in the playlist, the
		// first playing at 0:07 of 0:30; the player screen is the Wii's own
		// (MenuPlayer), its loop draws through SIM_FRAME
		static char names[12][64];
		static const char *np[12];
		static int icons[12];
		strcpy(names[0], "Tono 440 Hz.mp3");
		strcpy(names[1], "Tono di prova 2.mp3");
		for(int i = 2; i < 12; i++) snprintf(names[i], 64, "Tono di prova %d.mp3", i + 1);
		strcpy(names[3], "Sigla finale.mp3"); strcpy(names[4], "Ballo di gruppo.mp3"); // mu-Compatto
		// the names shown: without the extension, as the file list makes them
		for(int i = 0; i < 12; i++) { np[i] = names[i]; icons[i] = ICON_NONE; }
		int songs = getenv("SIM_SONGS") ? atoi(getenv("SIM_SONGS")) : 12; // a short queue: the Non-stop row shows
		if(songs < 1 || songs > 12) songs = 12;
		FakeListIn(&browserMusic, np, icons, songs, "smb1:/Prove WiiMC/");
		for(BROWSERENTRY *e = browserMusic.first; e; e = e->next)
			if(strrchr(e->display, '.')) *strrchr(e->display, '.') = 0;
		strcpy(loadedFile, "smb1:/Prove WiiMC/Tono 440 Hz.mp3");
		strcpy(loadedFileDisplay, "Tono 440 Hz");
		simSong = (SimSong){ 7, 30, false, 320, 0 };
		simCodec = "MP3";
		WiiSettings.playerQueue = queue ? 1 : 0; // pl-Musica: big cover, the next song at the bottom
		WiiSettings.playOrder = PLAY_CONTINUOUS; // "Repeat: all"
		SetupImages();
		SetupAudiobar();
		if(radio)
		{
			strcpy(loadedFile, "http://radio.prova/diretta");
			strcpy(loadedFileDisplay, "Radio dal vivo");
			simSong = (SimSong){ 0, 0, false, 64, -1 };
			simCodec = "AAC";
			simPath = "Media online \xe2\x80\xba Radio";
			menuPrevious = MENU_BROWSE_ONLINEMEDIA;
			SetNowPlayingLine(1, "Prove WiiMC - Tono di prova 3"); // as the stream writes it
			SetNowPlayingLine(2, "Radio dal vivo");
		}
		else
		{
			SetNowPlayingLine(1, "Tono 440 Hz");
			SetNowPlayingLine(2, "Prove WiiMC");
			SetNowPlayingLine(3, "Album di prova \xc2\xb7 2026");
		}
		mainWindow = &w;
		TopBarShowArea(MENU_PLAYER);
		TopBarPlace();
		menuCurrent = MENU_PLAYER;
		MenuPlayer();
		printf("%s -> %s\n", screen, out);
		return 0;
	}
	if(strcmp(screen, "bozza-sorgenti") == 0)
	{
		// the draft tema-Sorgenti: the sources, no Sort, rows to the margin
		static const char *np[5] = { "Scheda SD", "Chiavetta USB", "SMB prova", "FTP prova", "DLNA / UPnP" };
		static int icons[5] = { ICON_SD, ICON_USB, ICON_SMB, ICON_FTP, ICON_SMB };
		FakeList(np, icons, 5);
		browser.dir[0] = 0;
		TopBarShowArea(MENU_BROWSE_VIDEOS);
		TopBarPlace();
		PathLine *pl = new PathLine(MENU_BROWSE_VIDEOS);
		pl->SetPath("Sorgenti", false);
		pl->AppendTo(&w, false);
		GuiFileBrowser *fb = new GuiFileBrowser(screenwidth, 10);
		fb->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		fb->SetPosition(0, PATHBAR_Y + PATHBAR_H + 10);
		fb->TriggerUpdate();
		fb->Update(&userInput[0]);
		w.Append(fb);
	}
	else if(strcmp(screen, "bozza-online") == 0)
	{
		// Online Media > My Lists: folders, a .m3u, the streams (pref-Online)
		static const char *np[5] = { "..", "Radio", "Anime and game radio.m3u", "Radio col logo", "Video di prova" };
		static int icons[5] = { ICON_FOLDER, ICON_FOLDER, ICON_NONE, ICON_NONE, ICON_NONE };
		FakeList(np, icons, 5);
		BROWSERENTRY *e = browser.first->next->next;
		e->type = TYPE_PLAYLIST;
		e->next->file = (char *)"http://192.0.2.2:8090/live";
		e->next->next->file = (char *)"http://192.0.2.2:8080/prova.mp4";
		TopBarShowArea(MENU_BROWSE_ONLINEMEDIA);
		TopBarPlace();
		PathLine *pl = new PathLine(MENU_BROWSE_ONLINEMEDIA);
		pl->SetPath("Online Media \xe2\x80\xba My Lists", true);
		pl->AppendTo(&w, false);
		GuiFileBrowser *fb = new GuiFileBrowser(screenwidth - 200, 10);
		fb->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		fb->SetPosition(0, PATHBAR_Y + PATHBAR_H + 10);
		fb->TriggerUpdate();
		fb->Update(&userInput[0]);
		w.Append(fb);
	}
	else if(strcmp(screen, "rete") == 0)
	{
		// Settings > Network: DLNA, a share, an FTP site (menu_settings_network.cpp)
		extern void MenuSettingsNetwork();
		strcpy(WiiSettings.smbConf[0].share, "Video"); strcpy(WiiSettings.smbConf[0].ip, "192.168.1.10"); WiiSettings.ftpConf[0].port = 21;
		strcpy(WiiSettings.smbConf[0].displayname, "SMB prova");
		strcpy(WiiSettings.ftpConf[0].ip, "192.168.1.10");
		strcpy(WiiSettings.ftpConf[0].displayname, "FTP prova");
		SetupImages();
		mainWindow = &w;
		menuCurrent = MENU_SETTINGS_NETWORK;
		MenuSettingsNetwork();
	}
	else if(strcmp(screen, "crediti") == 0)
	{
		// the credits: the logo on the bar opens them (menu_credits.cpp)
		extern void SimCreditsWindow();
		extern GuiImageData *logo;
		SetupImages();
		logo = new GuiImageData(look_logo_png); // ThemeLogo(): the new logo in every theme
		mainWindow = &w;
		SimCreditsWindow();
	}
	else if(strcmp(screen, "bozza-elenco") == 0 || strcmp(screen, "bozza-mini") == 0 || strcmp(screen, "bozza-messaggio") == 0 || strcmp(screen, "bozza-attesa") == 0 || strcmp(screen, "bozza-lettere") == 0 || strcmp(screen, "bozza-volume") == 0 || strcmp(screen, "traccia") == 0 || strcmp(screen, "tastiera") == 0 || strcmp(screen, "tastierino") == 0)
	{
		// the list of the draft sub-Riposo: SMB prova > Anime > Golden Boy, 32 entries
		static char names[32][32];
		static const char *np[32];
		static int icons[32];
		bool mini = strcmp(screen, "bozza-mini") == 0; // pl-Mini: a song plays, the strip under the list
		strcpy(names[0], ".."); strcpy(names[1], "Anime"); strcpy(names[2], "Film");
		icons[0] = icons[1] = icons[2] = ICON_FOLDER;
		for(int i = 3; i < 32; i++)
		{
			snprintf(names[i], 32, "Golden Boy %02d.mkv", i - 2);
			icons[i] = (i == 3) ? ICON_CHECK : ICON_VIDEO; // the first one watched
		}
		for(int i = 0; i < 32; i++) np[i] = names[i];
		// SIM_LONG: the 4th file with a long name (compare with WiiMC-SS, 01/12)
		if(getenv("SIM_LONG"))
			np[4] = "Golden Boy - Episodio speciale con un titolo molto lungo.mkv";
		FakeList(np, icons, 32);
		browser.selIndex = browser.first->next->next->next; // Golden Boy 01 chosen
		TopBarShowArea(MENU_BROWSE_VIDEOS);
		TopBarPlace();
		PathLine *pl = new PathLine(MENU_BROWSE_VIDEOS);
		pl->SetPath("SMB prova \xe2\x80\xba Anime \xe2\x80\xba Golden Boy", true);
		pl->SetPage("1/5");
		pl->AppendTo(&w, true);
		// the rows: as BrowseStrips::RowsFor (menu_strips.cpp), with the path line
		GuiFileBrowser *fb = new GuiFileBrowser(screenwidth, mini ? 8 : 10);
		fb->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		fb->SetPosition(0, PATHBAR_Y + PATHBAR_H + 10);
		fb->TriggerUpdate();
		fb->Update(&userInput[0]);
		w.Append(fb);
		if(strcmp(screen, "bozza-lettere") == 0)
		{
			// the draft sub-Lettere: "Go to..." over the list (its loop draws)
			SetupImages();
			mainWindow = &w;
			LetterJumpAsk(10);
		}
		if(strcmp(screen, "tastiera") == 0 || strcmp(screen, "tastierino") == 0)
		{
			// the keyboard of Search / the keypad of the numbers (their loops draw)
			SetupImages();
			mainWindow = &w;
			static char q[101] = "golden";
			if(strcmp(screen, "tastiera") == 0)
				OnScreenKeyboard(q, 100);
			else
				OnScreenKeypad(q, 8);
		}
		if(strcmp(screen, "traccia") == 0)
		{
			// Down during a video: the window of the audio track
			infoPopup = new LookInfoPopup();
			infoPopup->ShowTrack(PLAYER_TRACK_AUDIO);
			w.Append(infoPopup);
		}
		if(strcmp(screen, "bozza-volume") == 0)
		{
			// the draft vol-Finestra: + pressed over the list, 60%
			volumePopup = new LookVolumePopup();
			volumePopup->Show(60);
			w.Append(volumePopup);
		}
		if(strcmp(screen, "bozza-attesa") == 0)
		{
			// the wait window (ProgressWindow): loading, the throbber, the state
			SetupImages();
			mainWindow = &w;
			showProgress = 2;
			snprintf(progressMsg, sizeof(progressMsg), "Loading...");
			extern void SimProgressWindow(char *, char *);
			SimProgressWindow((char *)"Please Wait", (char *)"Loading...");
		}
		if(strcmp(screen, "bozza-messaggio") == 0)
		{
			// the draft viola-tema-Messaggio: the connection lost while a
			// video plays, over the list; WindowPrompt's loop draws (SIM_FRAME)
			SetupImages();
			mainWindow = &w;
			WindowPrompt("Connessione persa", "In attesa che torni\xe2\x80\xa6\nIl video riprende da solo da 12:41.", "Annulla", NULL);
		}
		if(mini)
		{
			// the song of pl-Mini, the strip as MenuBrowse makes it (Videos)
			strcpy(loadedFile, "smb1:/Prove WiiMC/Tono 440 Hz.mp3");
			simSong = (SimSong){ 7, 30, false, 0, 0 };
			SetupImages();
			SetupAudiobar();
			SetNowPlayingLine(1, "Tono 440 Hz");
			SetNowPlayingLine(2, "Prove WiiMC");
			mainWindow = &w;
			audiobar->SetState(STATE_DEFAULT);
			AudiobarPlaylistButtons(true); // a song of the playlist: |<< and >>| (the draft)
			w.Append(audiobar);
			SetAudiobarWide(false);
			int play = -1;
			UpdateAudiobarPlay(MENU_BROWSE_VIDEOS, &play);
			UpdateAudiobarSong();
			w.Update(&userInput[0]); // the callbacks (the progress line)
		}
	}
	else if(strcmp(screen, "elenco") == 0)
	{
		static const char *names[] = { "..", "contatore", "contatore", "zz-larghezza-628", "zz-larghezza-640", "zz-lungo" };
		static const int icons[] = { ICON_FOLDER, ICON_VIDEO, ICON_VIDEO, ICON_VIDEO, ICON_VIDEO, ICON_VIDEO };
		FakeList(names, icons, 6);
		TopBarShowArea(MENU_BROWSE_VIDEOS);
		TopBarPlace();
		PathLine *pl = new PathLine(MENU_BROWSE_VIDEOS);
		pl->SetPath("SMB prova \xe2\x80\xba Video", true);
		pl->AppendTo(&w, true);
		GuiFileBrowser *fb = new GuiFileBrowser(screenwidth, 10);
		fb->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		fb->SetPosition(0, PATHBAR_Y + PATHBAR_H + 10);
		fb->TriggerUpdate();
		fb->Update(&userInput[0]); // fills the rows, as the GUI thread's first turn
		w.Append(fb);
	}

	SimClear(look.bg);
	w.Draw();
	SimSavePng(out);
	printf("%s -> %s\n", screen, out);
	return 0;
}
