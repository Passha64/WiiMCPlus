/****************************************************************************
 * menu_internal.h - names shared by the parts of the menu (menu.cpp and the
 * menu_*.cpp files split out of it). Not for the rest of WiiMC: use menu.h.
 ***************************************************************************/
#ifndef _MENU_INTERNAL_H_
#define _MENU_INTERNAL_H_

#include "libwiigui/gui.h"
#include "filebrowser.h" // BROWSERENTRY

#define THREAD_SLEEP 200 // us: how long screen loops sleep between turns

// the window being drawn (menu.cpp).
// LINKS: mainWindow->SetState(X) gives state X to EVERY element inside it,
// the bars and the top-line buttons included. After SetState(STATE_DEFAULT)
// (end of every prompt, PlaySong, ...) a button that was DISABLED on purpose
// is enabled again: whoever keeps one disabled must disable it again
// afterwards (menu_player.cpp does it at every turn of its loop). Hidden
// buttons are safe: GuiButton::Update ignores invisible buttons.
extern GuiWindow *mainWindow;

// images and trigger shared by the bars (menu.cpp)
extern GuiImageData *actionbarBackward;
extern GuiImageData *actionbarClose;
extern GuiImageData *actionbarContinuous;
extern GuiImageData *actionbarForward;
extern GuiImageData *actionbarLeft;
extern GuiImageData *actionbarLoop;
extern GuiImageData *actionbarMid;
extern GuiImageData *actionbarPause;
extern GuiImageData *actionbarPlay;
extern GuiImageData *actionbarPlaylist;
extern GuiImageData *actionbarRight;
extern GuiImageData *actionbarShuffle;
extern GuiImageData *actionbarSingle;
extern GuiImageData *actionbarThrough;
extern GuiImageData *actionbarVolume;
extern GuiImageData *progressEmpty;
extern GuiImageData *progressLeft;
extern GuiImageData *progressLine;
extern GuiImageData *progressMid;
extern GuiImageData *progressRight;
extern GuiTrigger *trigA;
extern GuiImageData *volumeBottom;
extern GuiImageData *volumeEmpty;
extern GuiImageData *volumeLine;
extern GuiImageData *volumeMid;
extern GuiImageData *volumeTop;

// music bar (menu_audiobar.cpp)
// LINKS: the bar is shared by MenuBrowse() and MenuPlayer(). Who changes it:
// - audiobarModeBtn/BackwardBtn/ForwardBtn: only through
//   AudiobarPlaylistButtons(): shown in Music; in Online Media and Videos
//   only while a song of the playlist plays (BrowseStrips, fix364) (then SetAudiobarWide(false)
//   packs the buttons shown on the right of the strip)
// - (fix197: no playlist button and no X any more)
// - audiobarNowPlayingBtn (song title): shown/hidden by
//   AudioNowPlayingCallback() (menu.cpp), hidden in the player screen; its
//   callback runs while hidden too (SetUpdateWhenHidden): it fills the
//   title/artist/album lines that the player screen shows
// - audiobarProgressBtn: enabled only while a song plays (UpdateAudiobarPlay)
// - SetAudiobarWide(): the strip of the file list or the wide bar of the
//   player: size and place of the bar, its buttons, the title lines and the
//   progress line. The screensaver borrows the title lines and gives them
//   back with AudiobarNowPlayingLayout()
// - in the file lists the bar itself (in mainWindow or not) is put and taken
//   only by BrowseStrips (menu_strips.cpp; MenuBrowse puts it at the start);
//   MenuPlayer puts it and takes it for its own screen; the screensaver puts
//   it back in the window it borrowed
extern GuiWindow *audiobar;
extern GuiWindow *audiobar2;
extern GuiImage *audiobarLeftImg;
extern GuiImage *audiobarMidImg;
extern GuiImage *audiobarRightImg;
extern GuiImage *audiobarProgressImg;
extern GuiImage *audiobarProgressLeftImg;
extern GuiImage *audiobarProgressMidImg;
extern GuiImage *audiobarProgressLineImg;
extern GuiImage *audiobarProgressRightImg;
extern GuiImage *audiobarBackwardImg;
extern GuiImage *audiobarPauseImg;
extern GuiImage *audiobarForwardImg;
extern GuiImage *audiobarModeImg;
extern GuiImage *audiobarVolumeImg;
extern GuiImage *audiobarVolumeLevelImg;
extern GuiImage *audiobarVolumeLevelTopImg;
extern GuiImage *audiobarVolumeLevelMidImg;
extern GuiImage *audiobarVolumeLevelLineImg;
extern GuiImage *audiobarVolumeLevelBottomImg;
extern GuiTooltip *audiobarBackwardTip;
extern GuiTooltip *audiobarPauseTip;
extern GuiTooltip *audiobarForwardTip;
extern GuiTooltip *audiobarModeTip;
extern GuiTooltip *audiobarVolumeTip;
extern GuiButton *audiobarProgressBtn;
extern GuiButton *audiobarBackwardBtn;
extern GuiButton *audiobarPauseBtn;
extern GuiButton *audiobarForwardBtn;
extern GuiButton *audiobarModeBtn;
extern GuiButton *audiobarVolumeBtn;
extern GuiButton *audiobarVolumeLevelBtn; // shown/hidden by the volume button, MenuBrowse,
	// MenuPlayer, and by its own callback on a click elsewhere (fix260)
extern GuiText *audiobarNowPlaying[4];
extern GuiButton *audiobarNowPlayingBtn;

void SetupImages();           // menu_images.cpp: the images shared by the screens and bars (called by SetupGui)
void SetupAudiobar();          // creates the music bar (called by SetupGui)
void UpdateAudiobarModeBtn();  // icon and name of the play order button
void AudioNowPlayingCallback(void *ptr); // menu.cpp: title, artist, album
void ShowAudioVolumeLevelBar();
void HideAudioVolumeLevelBar();
bool PressedOutside(GuiElement *a, GuiElement *b); // A pressed away from both (fix260)
void UpdateAudiobarPlay(int menu, int *play); // play/pause button, progress bar
void UpdateAudiobarSong();     // back, next, play order buttons
bool StationStep(int dir);
bool StartStation(const char *url, const char *name, bool nameWins); // a station from elsewhere (menu_browse.cpp)     // a radio of a list: the station before (-1) / after (1) (menu_browse.cpp, user 25/11)
void AudioNextSong();          // next song, as the "next" button (also key 1 of the player)
// the wide bar of the music player (the drafts, pl-Musica): from y `top`,
// the line (8 px) at top + WIDEBAR_LINE_Y from x WIDEBAR_LINE_X, the five
// round buttons under it (repeat, |<<, play, >>|, volume)
#define WIDEBAR_TOP     288
#define WIDEBAR_H       92
// as wide as the screen less the margins: 36-604 in 4:3, 36-818 in 16:9
// (screenwidth 854; before, 568 in both: the line stopped short of the
// time on its right, user 26/11)
#define WIDEBAR_X       36    // LOOK_MARGIN
#define WIDEBAR_W       (screenwidth - 2 * WIDEBAR_X)
#define WIDEBAR_LINE_X  85    // the times left and right of it
#define WIDEBAR_LINE_W  (WIDEBAR_W - 100) // 468 in 4:3
#define WIDEBAR_LINE_Y  5
// noOrder: a radio (pl-Radio): no play order button, |<< play >>| volume
void SetAudiobarWide(bool wide, int top = WIDEBAR_TOP, bool noOrder = false); // player screen: the wide bar; file list: the strip (fix197)
// the player with the queue (mu-Compatto): the buttons and the line on the song's card
void SetAudiobarCard(int x, int y, int w, int h, int lineX, int lineY, int lineW);
// the wide bar's / card's line shortened at its ends, for longer times ("1:02:10")
void AudiobarLineInset(int left, int right);
void AudiobarPlayerLink(bool leads); // the strip lit under the pointer, "Open the player", the enlarge button (user 25/11)
bool AudiobarPlayerAsked();          // cover, title or enlarge pressed where the strip leads to the player
void AudiobarPlaylistButtons(bool show); // Restart, Next, play order in the strip (fix364)
void AudiobarNowPlayingLayout(); // puts the title lines back in place (the screensaver borrows them)
void NowPlayingLinesFull();       // the four title lines, all shown (how the screensaver borrows them, fix278)
void SetNowPlayingLine(int n, const char *t); // 1 title, 2 artist, 3 album
extern char nowPlayingLine[4][256];  // the same lines as plain text
extern volatile u32 nowPlayingVersion; // changes when one of them changes

// video bar (menu_videobar.cpp)
extern GuiWindow *videobar;    // appended to mplayerWindow by SetupGui
extern GuiImageData *actionbarPrev;
extern GuiImageData *actionbarNext;
extern GuiImageData *progressLongEmpty;
void SetupVideobar();          // creates the video bar (called by SetupGui)
void PrepareVideobar();        // buttons for the file about to play (MPlayerMenu)
void VideobarShown();          // the video GUI shown again: what the layout hides, hidden again (menu.cpp)
bool VideobarStarAsked();      // the star of a TV channel pressed (taken: once); MPlayerMenu opens the panel
void VideobarStarSet(bool full); // the star full (the channel in a list) or empty
void SetVideobarPaused(bool paused); // icon of the pause button
void UpdateDebugPanel(const char *frames, const char *fps, const char *mem); // menu.cpp

// menu.cpp
void SuspendGui();             // stops the GUI thread drawing (change elements safely)
void ResumeGui();
extern bool guiShutdown;       // the menu is giving the screen to a video
extern GuiTrigger *trigB;      // B button (back)
extern GuiTrigger *trigLeft;   // d-pad left, right, up, down: the zoom and
extern GuiTrigger *trigRight;  // position windows (menu_settings_video.cpp)
extern GuiTrigger *trigUp;
extern GuiTrigger *trigDown;
extern GuiImageData *btnBottom;     // image of the buttons at the bottom of the screen
extern GuiImageData *btnBottomOver; // the same, while the pointer is on it
extern GuiImageData *arrowRightSmall; // arrow on the right of the "Go back" text
void ChangeMenuNoHistory(int menu); // change screen without keeping this one in the history
bool OnScreenKeypad(char *var, u32 maxlen, bool enableNegative = false); // text entry with a numeric keypad
u32 getipbyname(char *domain); // IP of a host name, 0 if it does not resolve
extern GuiImageData *bg;          // background image data of the current theme
extern GuiImageData *navDivider;  // divider between the navigation areas
// themes (menu_themes.cpp, fix245): bg, navDivider, btnBottom, btnBottomOver,
// arrowRightSmall and logo get the pictures of the theme in ApplyTheme()
const u8 *ThemeLogo();      // small logo of the theme on the screen
const u8 *ThemeLogoLarge(); // large logo (screensaver)
const char *ThemeName(int t); // for Settings: "Default", ... "Random"
void ThemeBaseThisTime();      // B held at the start: the basic look until another theme is chosen (menu_bootscreen.cpp)
bool ThemeIsBase();
void ThemeChoose();           // the list of the themes (Settings > General > Theme, user 26/11)
bool ThemeOffered(int t);      // a theme of Settings still offered (Blue, Red: user 26/11)            // the settings give the basic look (no wait for B at the start)
// the colour of a button drawn without pictures (Sources on the path line) in
// the theme on the screen: normal or pointed
GXColor ThemeButtonColor(bool over);
extern GuiImage *bgImg;           // the background on screen
extern GuiImage *bgPic;           // over it, the picture of a theme of the SD (hidden without)
void ThemeBackgroundShow();        // bgPic as the theme now (menu_themes.cpp)
const char *ThemeSdTitle();        // the name of the theme of the SD shown (theme.xml), or its folder
extern GuiImageData *logo;        // WiiMC logo, shown in the credits window
extern GuiImageData *throbber;    // spinner of the progress window (a quarter of a ring, white)
extern GuiImageData *throbberRing; // the ring it turns on (white)
extern GuiImageData *dialogBoxData; // the 556x244 dialog box, decoded once in SetupGui (fix244):
                                  // status popup, progress window, WindowPrompt, SettingWindow.
                                  // Read only, never freed: decoding it at every dialog asked
                                  // ~540 KB of MEM2_GUI each time and could fail (box missing)
extern GuiText *fileYear;         // year of the cover being shown
extern GuiText *fileInfo;         // description of the cover being shown
extern lwp_t progressthread;      // the progress window thread (StartGuiThreads)
extern lwp_t screensaverthread;   // the screensaver thread
extern lwp_t creditsthread;       // the credits thread
extern int progressThreadHalt;    // stops the progress thread
extern int screensaverThreadHalt; // 2: the screensaver thread must end
extern int creditsThreadHalt;     // 2: the credits thread must end
extern int thumbThreadHalt;       // 1: the cover thread must end
extern int showProgress;          // 0 none, 1 progress bar, 2 activity indicator
extern char progressTitle[100];   // title of the progress window
extern char progressMsg[200];     // message of the progress window
extern int progressDone;          // progress bar: done
extern int progressTotal;         // progress bar: total
extern u64 ssTimer;               // screensaver idle timer
extern vu32 *HW_VIDIM;            // video interface dimmer
extern bool dontdim;              // do not dim the screen this turn
extern bool thumbLoad;            // a cover is being loaded
extern int banner_pic;            // a banner is being shown
extern char banner_path[1024];    // path of the banner being shown
extern u16 cnt_tes;               // banner counter
// WiiMC logo, top right; its update callback DisplayCredits() opens the
// credits. LINKS: menu_player.cpp hides and disables it (its "Back to list"
// button is in the same place) and gives it back on exit; any
// mainWindow->SetState() enables it again (see above)
extern GuiButton *logoBtn;
// area buttons on the top line, made by SetupGui(). LINKS: WiiMenu() and
// DvdLeave() (menu_settings_items.cpp, leaving the DVD settings) hide dvdBtn
// when WiiSettings.dvdDisabled and show it again otherwise; then
// PlaceTopIcons() puts onlineBtn, the separator and settingsBtn after the
// areas shown (fix203: settings on the left for good; nobody else moves it)
extern GuiButton *dvdBtn;
extern GuiButton *onlineBtn;
extern GuiButton *settingsBtn;
void PlaceTopIcons();
extern bool hide_onlinemediafolder; // the online media folder is not shown in the browser
extern bool ssIsActive;        // the screensaver is on
void CheckFontLevel();         // loads the CJK font when a text needs it
extern GuiImage *disabled;     // dims the screen while something loads
int LoadNewFile();             // plays loadedFile; 1 if a video took the screen
// title of the file that plays, top left; made by SetupGui(). LINKS:
// MenuBrowse() (menu_browse.cpp) puts it on its resume bar, shows it and
// changes its width, and takes it off on exit; WiiMenu() hides it
extern GuiText *nowPlaying;
extern u64 browseEnterTime;    // when the browser was entered: ignore Home right after a video
extern int menuPrevious;       // the screen before this one (ChangeMenu, UndoChangeMenu)
extern lwp_t thumbthread;      // the cover thread (MenuBrowse starts it, StopGuiThreads stops it)
void SaveFolder();             // remembers the folder of the current screen
void ChangeMenu(int menu);     // changes screen, keeping the history

// cover of the song that is playing (menu_songcover.cpp)
void SongCoverPoll();               // takes a new cover, forgets it when another file loads
u32 SongCoverVersion();             // changes whenever the cover changes
bool SongCoverAvailable();          // a cover is there
GuiImageData *SongCoverDecode();    // a new image of it (the caller deletes it), or NULL

// picture of the radio playing (menu_radiocover.cpp, fix266): cover of the
// song from the iTunes catalogue, or the station's logo
void RadioCoverStation(const char *file, const char *logo); // a radio starts (NULL: not a radio)
u8 *RadioCoverTakeFor(const char *file, int *len);           // MEM2_OTHER bytes for the song cover, or NULL
// the radio playing was started from one of the user's lists: its name
// there is shown instead of the server's (LoadNewFile, menu_browse.cpp)
extern bool loadedNameFromList;
void NowPlayingRenamed(const char *url, const char *name); // the station playing renamed in its list
void RadioCoverLogo(char *out, int len);                    // the logo of the station playing ("" none)

// menu_browse.cpp
void MenuBrowse(int menu);     // the file browser: videos, music, online media
void MenuDVD();                // the DVD screen

// menu_settings_network.cpp
void MenuSettingsNetwork();    // list of the SMB shares and FTP sites
void MenuSettingsNetworkSMB(); // editor of one SMB share
void MenuSettingsNetworkFTP(); // editor of one FTP site

// the other settings screens: menu_settings.h (fix200)

// menu_player.cpp
void MenuPlayer();             // the music player screen

// wiimc.cpp
extern char curTheme[];        // "blue", "green", ... "random", "dynamic"

// playback.cpp
extern volatile bool musicSkipRequested; // >> pressed: next song even in single mode

// menu_errors.cpp
bool ShowVideoError();         // explains wii_error in a window, clears it; true if it showed one
void ShowVideoCodecError();    // the video codec of the file is not supported (only audio would play)
extern char lastLoadFile[1024]; // the file of the last load: loadedFile is cleared when nothing plays

// menu_screensaver.cpp
extern bool ssFirst;                // first turn of the screensaver
extern int lessPos;                 // position in the banner list
extern bool changeDirection;        // the banner list is walked backwards
extern bool doneSafe;               // the screensaver finished cleanly
extern bool bannerSSactive;         // the screensaver is showing a banner
extern int thumbHeight;             // height of the cover being shown
extern GuiImage *thumbImg;          // the cover shown by the screensaver
void ArtworkPanelPlace(int right, int top); // the cover panel's top right corner (menu_artwork.cpp)
void ArtworkPanelRestore();                // the cover back in its panel (after the screensaver)
void *ScreensaverThread(void *arg); // the screensaver thread
void ResumeScreensaverThread();     // wakes it up

// menu_musicsaver.cpp (fix190)
bool MusicSaverWanted();            // a song is loaded (not in Online Media): use the music screensaver
void RunMusicSaver();               // album and time, one after the other, until woken; screensaver thread only
bool LogoSaverWanted();             // a video is paused behind the menu, or nothing plays: the bouncing logo
void RunLogoSaver();                // the logo bouncing on the edges (menu_videosaver.cpp); screensaver thread only

// menu_credits.cpp
void *CreditsThread(void *arg);     // the credits thread
void DisplayCredits(void *ptr);     // logo callback: opens the credits

// menu_artwork.cpp
extern BROWSERENTRY *thumbIndex;    // the entry whose cover is being loaded
void *ThumbThread(void *arg);       // the cover thread

// menu_dialogs.cpp
void *ProgressThread(void *arg);    // the progress window thread
int SettingWindow(const char *title, GuiWindow *w); // a window with one setting inside
// a line of text that goes away by itself, above the audio bar (fix173).
// Main thread only: the screen's loop calls UpdateNotice() at every turn
// (it takes the notice down when its time is over) and HideNotice() when
// it leaves. Used by: MenuBrowse ("+" held)
void ShowNotice(const char *msg);
void FitTextWidth(GuiText *t, int maxWidth); // smaller letters until the text fits (fix202)

// menu_sortmenu.cpp (fix203): the Sort icon of the file list and its menu
bool SortMenu(int menu, GuiButton *anchor); // true if the order changed
void SortPillLabel(int menu, char *out, int len); // the text of the Sort pill (new look)
void UpdateSortButton(int menu, GuiImage *img, GuiImage *imgOver, GuiTooltip *tip,
	GuiImageData *asc, GuiImageData *ascOver, GuiImageData *desc, GuiImageData *descOver);
void UpdateNotice();
void HideNotice();
// B in the "Please wait" window (fix206/207): 0 off, 1 stops our web
// requests (http_cancel), 2 stops the player opening a file, 3 stops the
// reading of a network folder (NetCancel, fix299; see ShowNetWait() in
// menu.h). The progress thread reads B and shows "Press B to cancel" /
// "Cancelling...". A phase other than 0 forgets an earlier B
void SetLoadingCancelable(int phase);
bool LoadingCancelled();            // B was pressed in this window
extern "C" {
void HideLoadingAction(void);       // closes the activity indicator
void ShowLoadingAction(const char *msg); // activity indicator for C code (MPlayer)
}

// the strip under a file list: paused video, music or none (menu_strips.cpp,
// docs/PLAYER-STATE.md). One per MenuBrowse(); the only place that adds or
// removes the video strip (resumeBar) and, in the lists, the music strip
#include "player_state.h" // PlayerStripKind
class BrowseStrips
{
	public:
		// at the start of MenuBrowse: which strip it begins with (Initial())
		void Begin(int menu, GuiWindow *videoStrip, bool showPath);
		void SetList(GuiFileBrowser *l) { list = l; }
		PlayerStripKind Initial() { return initial; }
		int RowsFor(PlayerStripKind s); // rows of the list above that strip
		PlayerStripKind Shown();        // read from the window, never a copy
		// put that strip (true if it changed); guiHeld: the caller has
		// already called SuspendGui()
		bool Show(PlayerStripKind want, bool guiHeld);
		// the video strip while no video is loaded any more -> away
		bool DropVideoIfGone(bool guiHeld);
		// outside Music: the playlist buttons of the music strip while a
		// song of the playlist plays (every turn of the list's loop)
		void UpdatePlaylistButtons();
		void End(); // both strips out of the window
	private:
		int menu;
		GuiWindow *videoStrip;
		GuiFileBrowser *list;
		bool showPath;
		PlayerStripKind initial;
};

// the simulator (tools/sim): a screen's loop gives it a turn to draw the
// screen; true when the picture is taken (the loop ends). Nothing on the Wii
#ifdef WIIMC_SIM
bool SimFrame();
#define SIM_FRAME() if(SimFrame()) break
#else
#define SIM_FRAME() do {} while(0)
#endif

#endif
