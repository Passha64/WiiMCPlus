/*
 * This file is part of MPlayer.
 *
 * MPlayer is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * MPlayer is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with MPlayer; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "config.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <assert.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>

#if defined(__MINGW32__) || defined(__CYGWIN__)
#define _UWIN 1  /*disable Non-underscored versions of non-ANSI functions as otherwise int eof would conflict with eof()*/
#include <windows.h>
#endif

#if !defined(__MINGW32__) && !defined(GEKKO)
#include <sys/ioctl.h>
#include <sys/wait.h>
#else
#define SIGHUP  1       /* hangup */
#define SIGQUIT 3       /* quit */
#define SIGKILL 9       /* kill (cannot be caught or ignored) */
#define SIGBUS  10      /* bus error */
#define SIGPIPE 13      /* broken pipe */
#endif

#ifdef HAVE_RTC
#ifdef __linux__
#include <linux/rtc.h>
#else
#include <rtc.h>
#define RTC_IRQP_SET RTCIO_IRQP_SET
#define RTC_PIE_ON   RTCIO_PIE_ON
#endif /* __linux__ */
#endif /* HAVE_RTC */

/*
 * In Mac OS X the SDL-lib is built upon Cocoa. The easiest way to
 * make it all work is to use the builtin SDL-bootstrap code, which
 * will be done automatically by replacing our main() if we include SDL.h.
 */
#if defined(__APPLE__) && defined(CONFIG_SDL)
#ifdef CONFIG_SDL_SDL_H
#include <SDL/SDL.h>
#else
#include <SDL.h>
#endif
#endif

#include "gui/interface.h"
#include "input/input.h"
#include "libao2/audio_out.h"
#include "libavutil/avstring.h"
#include "libavutil/intreadwrite.h"
#include "libmenu/menu.h"
#include "libmpcodecs/dec_audio.h"
#include "libmpcodecs/dec_video.h"
#include "libmpcodecs/mp_image.h"
#include "libmpcodecs/vd.h"
#include "libmpcodecs/vf.h"
#include "libmpdemux/demuxer.h"
#include "libmpdemux/wii_cellpts.h"
#include "libmpdemux/stheader.h"
#include "sub/font_load.h"
#include "sub/sub.h"
#include "libvo/video_out.h"
#include "stream/cache2.h"
#include "stream/stream.h"
#include "stream/stream_bd.h"
#include "stream/stream_dvdnav.h"
#include "stream/stream_radio.h"
#include "stream/tv.h"
#include "access_mpcontext.h"
#include "sub/ass_mp.h"
#include "cfg-mplayer-def.h"
#include "codec-cfg.h"
#include "command.h"
#include "edl.h"
#include "help_mp.h"
#include "m_config.h"
#include "m_option.h"
#include "m_property.h"
#include "m_struct.h"
#include "metadata.h"
#include "mixer.h"
#include "mp_core.h"
#include "mp_fifo.h"
#include "mp_msg.h"
#include "mp_strings.h"
#include "mpcommon.h"
#include "mplayer.h"
#include "osdep/getch2.h"
#include "osdep/timer.h"
#include "parser-cfg.h"
#include "parser-mpcmd.h"
#include "path.h"
#include "playtree.h"
#include "playtreeparser.h"
#include "sub/spudec.h"
#include "sub/subreader.h"
#include "sub/vobsub.h"
#include "sub/eosd.h"
#include "osdep/getch2.h"
#include "osdep/timer.h"
#ifndef GEKKO
#include "udp_sync.h"
#endif
#ifdef CONFIG_X11
#include "libvo/x11_common.h"
#endif
#ifdef CONFIG_DVBIN
#include "stream/dvbin.h"
#endif
#ifdef CONFIG_DVDREAD
#include "stream/stream_dvd.h"
#endif

#ifdef GEKKO

#ifndef MAXPATHLEN
#define MAXPATHLEN 1024
#endif

#include <malloc.h>
#include "osdep/gx_supp.h"
#include "../utils/mem2_manager.h"
#include "../video.h"

// debug_30fps if debug is used 30fps videos will only correct pts every 2 minutes for ~6 seconds.
// purpose originally was to improve smoothness, but now it's helpful to find a bug that happens to
// cause a/v desync randomly. *This is hopefully fixed in the latest code, by using bits of nocorrect-pts.
bool debug_30fps;

int http_hack = 1;
double seek_2_sec = 0;
bool http_block = false;

//bool delay_load = true;

//Improve pacing/sync issues in 30fps videos
bool halve_fps = true;

extern int prev_dxs, prev_dys;
extern int stop_cache_thread;

int monospaced = 0;
int alt_font = 0;

void wiiPause();
void SetBufferingStatus(int s);
void ShowStatusPopup(const char *title, const char *msg);
extern bool menuMode;
void wii_show_loading(void);
int HeapCheck(const char *phase);
static void wii_hide_loading(void);
static volatile int wii_anim_run;
static void wii_anim_stop(void);
static volatile int wii_last_was_video;
static int wii_loading_shown;
bool ftpReconnectPath(const char* path);
void ftpCloseConnections(const char* path);
void ftpGetStats(char *buf, int len);
void ftpResetStats(void);
void PauseAndGotoGUI();
bool FindNextFile(bool load);
void SetMPlayerSettings();
bool StartDVDMotor();
void SetLastDVDMotorTime();
bool WakeupUSB();
void ResumeCacheThread();
bool CacheThreadSuspended();
bool DisableVideoImg();

void reinit_video();
void reinit_audio();
void load_builtin_codecs();
static void low_cache_loop(void);
static void wii_resume_network(unsigned int paused_ms);
static int wii_is_network_file(void);
static float timing_sleep(float time_frame);
static void delete_restore_point(char *_filename, char *_partitionlabel);
static void save_restore_point(char *_filename, char *_partitionlabel);
static int load_restore_point(char *_filename, char *_partitionlabel);
static void remove_subtitles();
static void reload_subtitles();

int controlledbygui=1;
int pause_gui=0;
int wii_error = 0;
int wii_error_w = 0; // video size reported with wii_error
int wii_error_h = 0;
int wii_error_errno = 0; // errno of a failed open (WII_ERROR_OPEN)
// fourcc of a video stream whose codec could not be initialized; audio may
// still play. Not an error by itself (music files can carry cover art).
unsigned int wii_vcodec_fail_fourcc = 0;
#include "../main/errors.h" // WII_ERROR_*: the catalogue of the playback errors (docs/ERRORS.md)
#include "../devices/netmanager.h" // a lost connection: what is missing, how long to wait (netretry.cpp)

// an http or https address: web servers get the bigger cache, the shorter
// read-through on seeks, no resume points... (fix224: before, "http:" only)
static int wii_is_web(const char *f)
{
	return f && (!strncmp(f, "http:", 5) || !strncmp(f, "https:", 6));
}

#include <network.h> // inet_aton (fix317)

// a web address on the home network (10.x, 172.16-31.x, 192.168.x, 169.254.x
// as the server): DLNA files (dlna.c gives their http address) and LAN web
// servers. Fast and steady like an SMB share, so they get its cache rules
// (8 MB, restart after a seek with a small reserve) instead of the big ones
// of Internet streams: a seek in a DLNA video waited for about 3.2 MB, four
// times SMB, from the same router and disk (fix317)
static int wii_is_lan_web(const char *f)
{
	const char *h;
	char host[64];
	int n = 0;

	if(!wii_is_web(f))
		return 0;
	h = strstr(f, "://");
	if(!h)
		return 0;
	h += 3;
	while(h[n] && h[n] != ':' && h[n] != '/' && n < (int)sizeof(host) - 1)
	{
		host[n] = h[n];
		n++;
	}
	host[n] = 0;
	// home or internet: one rule, the network manager's (netretry.cpp;
	// 192.0.2.x, the test servers, is home)
	return NetIsHomeHost(host);
}

// a web stream from the Internet (not the home network)
static int wii_is_internet(const char *f)
{
	return wii_is_web(f) && !wii_is_lan_web(f);
}
volatile int wii_supervisor_stop = 0; // player.cpp: that stop; no next file after it
volatile int wii_test_hang = 0;       // test build ("video-bloccato"): MPlayer waits as in a stuck read
// set by the audio decoder and filters when an allocation fails (fix296):
// the player stops with WII_ERROR_NOMEM instead of crashing
int wii_nomem = 0;

#ifdef GEKKO
// playback guard (fix297): stop cleanly, with a message, before the player
// freezes or crashes on a file the Wii can't handle (wii_guard() below)
volatile int wii_vbuf_fail = 0;  // "get_buffer() failed" from the video decoder (av_helpers.c)
static int wii_vbuf_fail_mark;   // its value at the last picture shown
static int wii_pictures;         // pictures shown in this file
#endif
extern int wii_net_error;   // stream/tcp.c
extern int wii_http_status;
#define WII_MAX_VIDEO_W 1280   // must match MAX_WIDTH/MAX_HEIGHT in video.h
#define WII_MAX_VIDEO_H 1024
// watchdog: stop if video stays this many seconds behind audio ...
#define WII_SLOW_LAG_SEC   2.0f
// ... for this long (ms, wall clock, not counting pause)
#define WII_SLOW_TIME_MS   8000
static unsigned int wii_slow_since = 0;
// 0 = a channel of Online Media the user lets lag instead of stopping it
// (Settings - Stop Channels Too Heavy, set by playback.cpp, fix216)
int wii_stop_if_slow = 1;
static int pause_low_cache=0;
// reserves in seconds (Settings, docs/NETWORK.md): video files from the home
// network or a device, web videos, live radios
static int wii_video_reserve_sec = 5;
static int wii_online_reserve_sec = 60;
static int wii_radio_reserve_sec = 4;
static int wii_radio = 0;          // the file is a live radio (web, no length, no picture)
static int wii_radio_wait = 0;     // the reserve to wait for before playing on, s (0: none)
static float wii_radio_rate = 0;   // bytes/s of its sound
// the music player shows it (new look, the drafts: "128 kbit/s"); 0 before a radio starts
int wiiRadioKbps(void) { return (int)(wii_radio_rate * 8 / 1000); }
// the sound of the file playing (set when it starts): its bit rate and a
// short name of its codec ("MP3", "AAC"; "" when unknown)
static volatile int wii_audio_kbps = 0;
static const char * volatile wii_audio_codec = "";
int wiiAudioKbps(void) { return wii_audio_kbps; }
const char *wiiAudioCodec(void) { return wii_audio_codec; }
static const char *WiiCodecName(unsigned int f)
{
	switch(f)
	{
		case 0x55: return "MP3";
		case 0x50: return "MP2";
		case 0xff: case 0x706d: case 0x4134504d: case 0x6134706d: return "AAC"; // MP4A, mp4a
		case 0x2000: return "AC3";
		case 0x566f: case 0x73696f56: return "OGG"; // Vorbis
		case 0x43614c66: case 0xf1ac: return "FLAC";
		case 0x1: case 0x3: return "WAV";
		case 0x160: case 0x161: case 0x162: return "WMA";
	}
	return "";
}

// the reserve of a radio, % of its seconds (the drafts: "Reserve 100%");
// -1: none (not a radio, no cache yet). Read by the music player
int wiiRadioReservePercent(void)
{
	if(!wii_radio || wii_radio_rate <= 0 || cache_fill_status < 0 || wii_radio_reserve_sec <= 0)
		return -1;
	float secs = cache_fill_status * stream_cache_size * 1024.0f / 100.0f / wii_radio_rate;
	int p = (int)(secs * 100 / wii_radio_reserve_sec);
	return p < 0 ? 0 : (p > 100 ? 100 : p);
}
static bool thp_vid = false;
unsigned timerFadeBlack = 0; // not an actual fade.

char fileplaying[MAXPATHLEN];
static char *partitionlabel=NULL;
static char partitionlabelplaying[50];

static int enable_restore_points=1;
static int end_film_error=0;
static volatile int wii_skip_request = 0; // 2: next/previous asked by the user, 1: the pictures are over
static unsigned wii_end_film_ms = 0; // when the last file ended (0 = none), see playing_file // next/previous video asked from the GUI (wiiSkipFile)

static float online_stream_cache_min_percent=20;
static float orig_stream_cache_min_percent=-1;
static float orig_stream_cache_seek_min_percent=-1;
static int orig_stream_cache_size=-1;
static bool playing_file=false;
static int force_frame_dropping=-1;
#endif

int slave_mode;
int player_idle_mode;
int quiet;
int enable_mouse_movements;
float start_volume = -1;
double start_pts   = MP_NOPTS_VALUE;
char *heartbeat_cmd;
static int max_framesize;

int noconsolecontrols;
//**************************************************************************//

// Not all functions in mplayer.c take the context as an argument yet
static MPContext mpctx_s = {
    .osd_function   = OSD_PLAY,
    .begin_skip     = MP_NOPTS_VALUE,
    .play_tree_step = 1,
    .global_sub_pos = -1,
    .set_of_sub_pos = -1,
    .file_format    = DEMUXER_TYPE_UNKNOWN,
    .loop_times     = -1,
#ifdef CONFIG_DVBIN
    .last_dvb_step  = 1,
#endif
};

static MPContext *mpctx = &mpctx_s;

// MPlayer draws only when it owns the screen, that is while a video shows.
// With music the GUI thread keeps drawing (music player, strip): a draw from
// this thread mixes the GX commands and GX state of the two threads and the
// graphics chip stops (black screen, remote rumbling, GUI stuck in
// GX_DrawDone; DLNA/FTP music resumed after a long pause, fix284).
static int wii_mplayer_draws(void)
{
	return mpctx->sh_video && mpctx->video_out && vo_config_count;
}

// MPlayer waits inside a read for a lost connection (cache2.c, the network
// manager's rule): every 0.1 s the picture with "Connection lost" or
// "Reconnecting" is drawn again, so the screen says why and the supervisor
// sees MPlayer alive. 1: a command of the user waits (Home, stop, menu): the
// read gives up so the main loop takes it
static int wii_net_popup_up = 0; // the wait of wii_net_wait_tick is shown (popup, music state)

int wii_net_wait_tick(void)
{
	static unsigned last = 0;
	unsigned now = GetTimerMS();
	mp_cmd_t *c;
	if(now - last < 100)
		return 0;
	last = now;
	{
		static int told = 0; // once per wait, for the log
		if(!told)
			printf("player: waiting inside a read, shows %s\n",
				NetRetryShowing() == NET_WAIT_NETWORK ? "\"Connection lost\"" : "\"Reconnecting to server\"");
		told = NetRetryShowing() != NET_WAIT_NONE;
	}
	// music: the GUI draws the strip and the music player; they read this
	// (before: they showed the time as if it played, bench 19/11)
	PlayerNetState(NetRetryShowing() == NET_WAIT_NETWORK ? PLAYER_NET_WAITING_NETWORK : PLAYER_NET_RECONNECTING, 0);
	wii_net_popup_up = 1; // the main loop takes the wait's state away when it is over
	if(wii_mplayer_draws())
	{
		NetWaitKind w = NetRetryShowing();
		ShowStatusPopup(w == NET_WAIT_NETWORK ? "Connection lost" : "Reconnecting to server...",
			w == NET_WAIT_NETWORK ? "Waiting for it to come back..." : NULL);
		DrawMPlayer();
	}
	c = mp_input_get_cmd(0, 0, 1); // only a look: the main loop runs it
	return c && (c->id == MP_CMD_QUIT || c->id == MP_CMD_PAUSE);
}

int fixed_vo;

// benchmark:
double video_time_usage;
double vout_time_usage;
static double audio_time_usage;
static int total_time_usage_start;
static int total_frame_cnt;
unsigned long long wii_read_us; // time in video_read_frame (the DVD menus' log)
static int drop_frame_cnt; // total number of dropped frames
int benchmark;

//int find_prob;
bool wiiTiledRender;
bool wiiTiledAuto;
extern int mplayerwidth;
//int ext_lang = 0;
extern int sync_interlace;

extern int use_lavf;

// options:
#define DEFAULT_STARTUP_DECODE_RETRY 4
int auto_quality;
static int output_quality;

float playback_speed = 1.0;

int use_gui;

#ifdef CONFIG_GUI
int enqueue;
#endif

static int list_properties;

int osd_level = 1;
// if nonzero, hide current OSD contents when GetTimerMS() reaches this
unsigned int osd_visible;
int osd_duration = 1000;
int osd_fractions; // determines how fractions of seconds are displayed
                   // on OSD

int term_osd = 1;
static char *term_osd_esc = "\x1b[A\r\x1b[K";
static char *playing_msg;
// seek:
static double seek_to_sec;
static off_t seek_to_byte;
static off_t step_sec;
static int loop_seek;
//ADX/BRSTM/OGGVORBIS LOOP INFO
double loop_st_point = 0;
double loop_ed_point = 0;
static int loop_tm = 0;

static m_time_size_t end_at = { .type = END_AT_NONE, .pos = 0 };

// A/V sync:
int autosync;        // 30 might be a good default value.

//float update_audio_rate = 1.0;

bool new_load = true;

// may be changed by GUI:  (FIXME!)
float rel_seek_secs;
int abs_seek_pos;

// codecs:
char **audio_codec_list; // override audio codec
char **video_codec_list; // override video codec
char **audio_fm_list;    // override audio codec family
char **video_fm_list;    // override video codec family

// streaming:
int audio_id  = -1;
int video_id  = -1;
int dvdsub_id = -1;
// this dvdsub_id was selected via slang
// use this to allow dvdnav to follow -slang across stream resets,
// in particular the subtitle ID for a language changes
int dvdsub_lang_id;
int vobsub_id = -1;
char *audio_lang;
char *dvdsub_lang;
char *filename;
int file_filter = 1;

// cache2:
#ifdef GEKKO
int stream_cache_size=8*1024; // 8MB cache
#else
int stream_cache_size=-1;
#endif
#ifdef CONFIG_STREAM_CACHE
float stream_cache_min_percent      = 20.0;
float stream_cache_seek_min_percent = 50.0;
#endif

// dump:
char *stream_dump_name = "stream.dump";
int stream_dump_type;
uint64_t stream_dump_count;
unsigned stream_dump_start_time;
unsigned stream_dump_last_print_time;
int capture_dump;

// A-V sync:
static float default_max_pts_correction = -1;
static float max_pts_correction; //default_max_pts_correction;
//test smooth
//int dup_frames;
int pts_counter;

static float c_total;
float audio_delay;
static int ignore_start;

static int softsleep;

double force_fps;
//double first_fps;
char styleChanges[128] = {0};
char boxStyle[16] = {0x20};
char outlineStyle[16] = {0x20};
char shadowStyle[16] = {0x20};
char boldStyle[8] = {0x20};

unsigned guiDelay = 1;

static int force_srate;
static int audio_output_format = AF_FORMAT_UNKNOWN;
int frame_dropping = 1;        // option  0=no drop  1= drop vo  2= drop decode
static int play_n_frames    = -1;
static int play_n_frames_mf = -1;

// screen info:
char **video_driver_list;
char **audio_driver_list;

// sub:
char *font_name = NULL;
char *sub_font_name = NULL;
float font_factor = 0.75;
char **sub_name;
char **sub_paths;
float sub_delay;
float sub_fps;
int sub_auto = 1;
char *vobsub_name;
int subcc_enabled;
int suboverlap_enabled = 1;

char *current_module; // for debugging

#ifdef CONFIG_MENU
static const vf_info_t *const libmenu_vfs[] = {
    &vf_info_menu,
    NULL
};
static vf_instance_t *vf_menu;
int use_menu;
static char *menu_cfg;
static char *menu_root = "main";
#endif

#ifdef HAVE_RTC
static int nortc = 1;
static char *rtc_device;
#endif

edl_record_ptr edl_records;     ///< EDL entries memory area
edl_record_ptr next_edl_record; ///< only for traversing edl_records
short edl_decision;             ///< 1 when an EDL operation has been made.
short edl_needs_reset;          ///< 1 if we need to reset EDL next pointer
short edl_backward;             ///< 1 if we need to skip to the beginning of the next EDL record
FILE *edl_fd;                   ///< fd to write to when in -edlout mode.
// Number of seconds to add to the seek when jumping out
// of EDL scene in backward direction. This is needed to
// have some time after the seek to decide what to do next
// (next seek, pause,...), otherwise after the seek it will
// enter the same scene again and skip forward immediately
float edl_backward_delay = 2;
int edl_start_pts;              ///< Automatically add/sub this from EDL start/stop pos
int use_filedir_conf;
int use_filename_title;

static unsigned int initialized_flags;

int volstep = 3; ///< step size of mixer changes

#ifdef CONFIG_CRASH_DEBUG
static char *prog_path;
static int crash_debug;
#endif

/* This header requires all the global variable declarations. */
#include "cfg-mplayer.h"

const void *mpctx_get_video_out(MPContext *mpctx)
{
    return mpctx->video_out;
}

const void *mpctx_get_audio_out(MPContext *mpctx)
{
    return mpctx->audio_out;
}

void *mpctx_get_demuxer(MPContext *mpctx)
{
    return mpctx->demuxer;
}

void *mpctx_get_playtree_iter(MPContext *mpctx)
{
    return mpctx->playtree_iter;
}

void *mpctx_get_mixer(MPContext *mpctx)
{
    return &mpctx->mixer;
}

int mpctx_get_global_sub_size(MPContext *mpctx)
{
    return mpctx->global_sub_size;
}

int mpctx_get_osd_function(MPContext *mpctx)
{
    return mpctx->osd_function;
}

static int is_valid_metadata_type(metadata_t type)
{
    switch (type) {
    /* check for valid video stream */
    case META_VIDEO_CODEC:
    case META_VIDEO_BITRATE:
    case META_VIDEO_RESOLUTION:
        if (!mpctx->sh_video)
            return 0;
        break;

    /* check for valid audio stream */
    case META_AUDIO_CODEC:
    case META_AUDIO_BITRATE:
    case META_AUDIO_SAMPLES:
        if (!mpctx->sh_audio)
            return 0;
        break;

    /* check for valid demuxer */
    case META_INFO_TITLE:
    case META_INFO_ARTIST:
    case META_INFO_ALBUM:
    case META_INFO_YEAR:
    case META_INFO_COMMENT:
    case META_INFO_TRACK:
    case META_INFO_GENRE:
        if (!mpctx->demuxer)
            return 0;
        break;

    default:
        break;
    }

    return 1;
}

static char *get_demuxer_info(char *tag)
{
    char **info = mpctx->demuxer->info;
    int n;

    if (!info || !tag)
        return NULL;

    for (n = 0; info[2 * n] != NULL; n++)
        if (!strcasecmp(info[2 * n], tag))
            break;

    return info[2 * n + 1] ? strdup(info[2 * n + 1]) : NULL;
}

char *get_metadata(metadata_t type)
{
    sh_audio_t *const sh_audio = mpctx->sh_audio;
    sh_video_t *const sh_video = mpctx->sh_video;

    if (!is_valid_metadata_type(type))
        return NULL;

    switch (type) {
    case META_NAME:
        return strdup(mp_basename(filename));

    case META_VIDEO_CODEC:
        if (sh_video->format == 0x10000001)
            return strdup("mpeg1");
        else if (sh_video->format == 0x10000002)
            return strdup("mpeg2");
        else if (sh_video->format == 0x10000004)
            return strdup("mpeg4");
        else if (sh_video->format == 0x10000005)
            return strdup("h264");
        else if (sh_video->format >= 0x20202020)
            return mp_asprintf("%.4s", (char *)&sh_video->format);
        return mp_asprintf("0x%08X", sh_video->format);

    case META_VIDEO_BITRATE:
        return mp_asprintf("%d kbps", (int)(sh_video->i_bps * 8 / 1024));

    case META_VIDEO_RESOLUTION:
        return mp_asprintf("%d x %d", sh_video->disp_w, sh_video->disp_h);

    case META_AUDIO_CODEC:
        if (sh_audio->codec && sh_audio->codec->name)
            return strdup(sh_audio->codec->name);
        break;

    case META_AUDIO_BITRATE:
        return mp_asprintf("%d kbps", (int)(sh_audio->i_bps * 8 / 1000));

    case META_AUDIO_SAMPLES:
        return mp_asprintf("%d Hz, %d ch.", sh_audio->samplerate, sh_audio->channels);

    /* check for valid demuxer */
    case META_INFO_TITLE:
        return get_demuxer_info("Title");

    case META_INFO_ARTIST:
        return get_demuxer_info("Artist");

    case META_INFO_ALBUM:
        return get_demuxer_info("Album");

    case META_INFO_YEAR:
        return get_demuxer_info("Year");

    case META_INFO_COMMENT:
        return get_demuxer_info("Comment");

    case META_INFO_TRACK:
        return get_demuxer_info("Track");

    case META_INFO_GENRE:
        return get_demuxer_info("Genre");

    default:
        break;
    }

    return NULL;
}

static void print_file_properties(const MPContext *mpctx, const char *filename)
{
    double video_start_pts = MP_NOPTS_VALUE;
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_FILENAME=%s\n",
           filename_recode(filename));
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_DEMUXER=%s\n", mpctx->demuxer->desc->name);
    if (mpctx->sh_video) {
        /* Assume FOURCC if all bytes >= 0x20 (' ') */
        if (mpctx->sh_video->format >= 0x20202020)
            mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_VIDEO_FORMAT=%.4s\n", (char *)&mpctx->sh_video->format);
        else
            mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_VIDEO_FORMAT=0x%08X\n", mpctx->sh_video->format);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_VIDEO_BITRATE=%d\n",   mpctx->sh_video->i_bps * 8);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_VIDEO_WIDTH=%d\n",     mpctx->sh_video->disp_w);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_VIDEO_HEIGHT=%d\n",    mpctx->sh_video->disp_h);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_VIDEO_FPS=%5.3f\n",    mpctx->sh_video->fps);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_VIDEO_ASPECT=%1.4f\n", mpctx->sh_video->aspect);
        video_start_pts = ds_get_next_pts(mpctx->d_video);
    }
    if (mpctx->sh_audio) {
        /* Assume FOURCC if all bytes >= 0x20 (' ') */
        if (mpctx->sh_audio->format >= 0x20202020)
            mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_AUDIO_FORMAT=%.4s\n", (char *)&mpctx->sh_audio->format);
        else
            mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_AUDIO_FORMAT=%d\n", mpctx->sh_audio->format);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_AUDIO_BITRATE=%d\n", mpctx->sh_audio->i_bps * 8);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_AUDIO_RATE=%d\n",    mpctx->sh_audio->samplerate);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_AUDIO_NCH=%d\n",     mpctx->sh_audio->channels);
        start_pts = ds_get_next_pts(mpctx->d_audio);
    }
    if (video_start_pts != MP_NOPTS_VALUE) {
        if (start_pts == MP_NOPTS_VALUE || !mpctx->sh_audio ||
            (mpctx->sh_video && video_start_pts < start_pts))
            start_pts = video_start_pts;
    }
    if (start_pts != MP_NOPTS_VALUE)
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_START_TIME=%.2f\n", start_pts);
    else
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_START_TIME=unknown\n");
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_LENGTH=%.2f\n", demuxer_get_time_length(mpctx->demuxer));
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_SEEKABLE=%d\n",
           mpctx->stream->seek && (!mpctx->demuxer || mpctx->demuxer->seekable));
    if (mpctx->demuxer) {
        if (mpctx->demuxer->num_chapters == 0)
            stream_control(mpctx->demuxer->stream, STREAM_CTRL_GET_NUM_CHAPTERS, &mpctx->demuxer->num_chapters);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_CHAPTERS=%d\n", mpctx->demuxer->num_chapters);
    }
}

#ifdef CONFIG_DVDNAV
static void mp_dvdnav_context_free(MPContext *ctx)
{
    if (ctx->nav_smpi)
        free_mp_image(ctx->nav_smpi);
    ctx->nav_smpi = NULL;
    free(ctx->nav_buffer);
    ctx->nav_buffer  = NULL;
    ctx->nav_start   = NULL;
    ctx->nav_in_size = 0;
}

#endif

void uninit_player(unsigned int mask)
{
    mask &= initialized_flags;

    mp_msg(MSGT_CPLAYER, MSGL_DBG2, "\n*** uninit(0x%X)\n", mask);

    if (mask & INITIALIZED_ACODEC) {
        initialized_flags &= ~INITIALIZED_ACODEC;
        current_module     = "uninit_acodec";
        if (mpctx->sh_audio)
            uninit_audio(mpctx->sh_audio);
#ifdef CONFIG_GUI
        if (use_gui)
            gui(GUI_SET_AFILTER, NULL);
#endif
        mpctx->sh_audio      = NULL;
        mpctx->mixer.afilter = NULL;
    }

    if (mask & INITIALIZED_VCODEC) {
        initialized_flags &= ~INITIALIZED_VCODEC;
        current_module     = "uninit_vcodec";
        if (mpctx->sh_video)
            uninit_video(mpctx->sh_video);
        mpctx->sh_video = NULL;
#ifdef CONFIG_MENU
        vf_menu = NULL;
#endif
    }

    if (mask & INITIALIZED_DEMUXER) {
        initialized_flags &= ~INITIALIZED_DEMUXER;
        current_module     = "free_demuxer";
        if (mpctx->demuxer)
            free_demuxer(mpctx->demuxer);
        mpctx->demuxer = NULL;
    }

    // kill the cache process:
    if (mask & INITIALIZED_STREAM) {
        initialized_flags &= ~INITIALIZED_STREAM;
        current_module     = "uninit_stream";
        if (mpctx->stream)
            free_stream(mpctx->stream);
        mpctx->stream = NULL;
    }

    if (mask & INITIALIZED_VO) {
        initialized_flags &= ~INITIALIZED_VO;
        current_module     = "uninit_vo";
        mpctx->video_out->uninit();
        mpctx->video_out = NULL;
#ifdef CONFIG_DVDNAV
        mp_dvdnav_context_free(mpctx);
#endif
        if (vo_spudec) {
            current_module = "uninit_spudec";
            spudec_free(vo_spudec);
            vo_spudec = NULL;
        }
    }

    // Must be after libvo uninit, as few vo drivers (svgalib) have tty code.
    if (mask & INITIALIZED_GETCH2) {
        initialized_flags &= ~INITIALIZED_GETCH2;
        current_module     = "uninit_getch2";
        mp_msg(MSGT_CPLAYER, MSGL_DBG2, "\n[[[uninit getch2]]]\n");
        // restore terminal:
        getch2_disable();
    }

    if (mask & INITIALIZED_SUBS) {
        initialized_flags &= ~INITIALIZED_SUBS;
        if (mpctx->set_of_sub_size > 0) {
            int i;
            current_module = "sub_free";
            for (i = 0; i < mpctx->set_of_sub_size; ++i) {
                sub_free(mpctx->set_of_subtitles[i]);
                mpctx->set_of_subtitles[i] = NULL;
#ifdef CONFIG_ASS
                if (mpctx->set_of_ass_tracks[i])
                    ass_free_track(mpctx->set_of_ass_tracks[i]);
                mpctx->set_of_ass_tracks[i] = NULL;
#endif
            }
            mpctx->set_of_sub_size = 0;
            mpctx->set_of_sub_pos = -1;
        }
        vo_sub_last = vo_sub = NULL;
        subdata     = NULL;
#ifdef CONFIG_ASS
        ass_track = NULL;
        if (ass_library)
            ass_clear_fonts(ass_library);
#endif
    }

    if (mask & INITIALIZED_VOBSUB) {
        initialized_flags &= ~INITIALIZED_VOBSUB;
        current_module     = "uninit_vobsub";
        if (vo_vobsub)
            vobsub_close(vo_vobsub);
        vo_vobsub = NULL;
    }

    if (mask & INITIALIZED_AO) {
        initialized_flags &= ~INITIALIZED_AO;
        current_module     = "uninit_ao";
        if (mpctx->edl_muted)
            mixer_mute(&mpctx->mixer);
        if (mpctx->audio_out)
            mpctx->audio_out->uninit(mpctx->eof ? 0 : 1);
        mpctx->audio_out = NULL;
    }

#ifdef CONFIG_GUI
    if (mask & INITIALIZED_GUI) {
        initialized_flags &= ~INITIALIZED_GUI;
        current_module     = "uninit_gui";
        guiDone();
    }
#endif

    if (mask & INITIALIZED_INPUT) {
        initialized_flags &= ~INITIALIZED_INPUT;
        current_module     = "uninit_input";
        mp_input_uninit();
#ifdef CONFIG_MENU
        if (use_menu)
            menu_uninit();
#endif
    }

    current_module = NULL;
}

void exit_player_with_rc(enum exit_reason how, int rc)
{
#ifndef GEKKO
#ifdef CONFIG_NETWORKING
    if (udp_master)
        send_udp(udp_ip, udp_port, "bye");
#endif /* CONFIG_NETWORKING */
#endif
    if (mpctx->user_muted && !mpctx->edl_muted)
        mixer_mute(&mpctx->mixer);
    uninit_player(INITIALIZED_ALL);
#if defined(__MINGW32__) || defined(__CYGWIN__)
    timeEndPeriod(1);
#endif
#ifdef CONFIG_X11
#ifdef CONFIG_GUI
    if (!use_gui)
#endif
    vo_uninit(); // Close the X11 connection (if any is open).
#endif

#ifdef CONFIG_FREETYPE
    current_module = "uninit_font";
    if (sub_font && sub_font != vo_font)
        free_font_desc(sub_font);
    sub_font = NULL;
    if (vo_font)
        free_font_desc(vo_font);
    vo_font = NULL;
    done_freetype();
#endif
    free_osd_list();

#ifdef CONFIG_ASS
    ass_library_done(ass_library);
    ass_library = NULL;
#endif

    current_module = "exit_player";

    if (mpctx->playtree_iter)
        play_tree_iter_free(mpctx->playtree_iter);
    mpctx->playtree_iter = NULL;
    if (mpctx->playtree)
        play_tree_free(mpctx->playtree, 1);
    mpctx->playtree = NULL;

    free(edl_records); // free mem allocated for EDL
    edl_records = NULL;
    switch (how) {
    case EXIT_QUIT:
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_ExitingHow, MSGTR_Exit_quit);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_EXIT=QUIT\n");
        break;
    case EXIT_EOF:
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_ExitingHow, MSGTR_Exit_eof);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_EXIT=EOF\n");
        break;
    case EXIT_ERROR:
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_ExitingHow, MSGTR_Exit_error);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_EXIT=ERROR\n");
        break;
    default:
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_EXIT=NONE\n");
    }
    mp_msg(MSGT_CPLAYER, MSGL_DBG2, "max framesize was %d bytes\n", max_framesize);

    // must be last since e.g. mp_msg uses option values
    // that will be freed by this.
    if (mconfig)
        m_config_free(mconfig);
    mconfig = NULL;

    exit(rc);
}

void exit_player(enum exit_reason how)
{
    exit_player_with_rc(how, 1);
}

#if !defined(__MINGW32__) && !defined(GEKKO)
static void child_sighandler(int x)
{
    pid_t pid;
    do {
        pid = waitpid(-1, NULL, WNOHANG);
    } while (pid > 0);
}

#endif

#ifndef GEKKO
static void exit_sighandler(int x)
{
    static int sig_count;
#ifdef CONFIG_CRASH_DEBUG
    if (!crash_debug || x != SIGTRAP)
#endif
    ++sig_count;
    if (initialized_flags == 0 && sig_count > 1)
        exit(1);
    if (sig_count == 5) {
        /* We're crashing bad and can't uninit cleanly :(
         * by popular request, we make one last (dirty)
         * effort to restore the user's
         * terminal. */
        getch2_disable();
        exit(1);
    }
    if (sig_count == 6)
        exit(1);
    if (sig_count > 6) {
        // can't stop :(
#ifndef __MINGW32__
        kill(getpid(), SIGKILL);
#endif
    }
    mp_msg(MSGT_CPLAYER, MSGL_FATAL, "\n" MSGTR_IntBySignal, x,
           current_module ? current_module : MSGTR_Unknown
           );
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_SIGNAL=%d\n", x);
    if (sig_count <= 1)
        switch (x) {
        case SIGINT:
        case SIGPIPE:
        case SIGQUIT:
        case SIGTERM:
        case SIGKILL:
            async_quit_request = 1;
            return; // killed from keyboard (^C) or killed [-9]
        case SIGILL:
#if CONFIG_RUNTIME_CPUDETECT
            mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_Exit_SIGILL_RTCpuSel);
#else
            mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_Exit_SIGILL);
#endif
        case SIGFPE:
        case SIGSEGV:
            mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_Exit_SIGSEGV_SIGFPE);
        default:
            mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_Exit_SIGCRASH);
#ifdef CONFIG_CRASH_DEBUG
            if (crash_debug) {
                int gdb_pid;
                mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_Forking);
                gdb_pid = fork();
                mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_Forked);
                if (gdb_pid == 0) { // We are the child
                    char spid[20];
                    snprintf(spid, sizeof(spid), "%i", getppid());
                    getch2_disable(); // allow terminal to work properly with gdb
                    if (execlp("gdb", "gdb", prog_path, spid, "-ex", "bt", NULL) == -1)
                        mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_CouldntStartGdb);
                } else if (gdb_pid < 0)
                    mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_CouldntFork);
                else {
                    waitpid(gdb_pid, NULL, 0);
                }
                if (x == SIGTRAP)
                    return;
            }
#endif
        }
    getch2_disable();
    exit(1);
}
#endif

static void parse_cfgfiles(m_config_t *conf)
{
#ifndef GEKKO
    char *conffile;
    int conffile_fd;
    if (!disable_system_conf &&
        m_config_parse_config_file(conf, MPLAYER_CONFDIR "/mplayer.conf", 1) < 0)
        exit_player(EXIT_NONE);
    if ((conffile = get_path("")) == NULL) {
        mp_msg(MSGT_CPLAYER, MSGL_WARN, MSGTR_NoHomeDir);
    } else {
#ifdef __MINGW32__
        mkdir(conffile);
#else
        mkdir(conffile, 0777);
#endif
        free(conffile);
        if ((conffile = get_path("config")) == NULL) {
            mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_GetpathProblem);
        } else {
            if ((conffile_fd = open(conffile, O_CREAT | O_EXCL | O_WRONLY, 0666)) != -1) {
                mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_CreatingCfgFile, conffile);
                write(conffile_fd, default_config, strlen(default_config));
                close(conffile_fd);
            }
            if (!disable_user_conf &&
                m_config_parse_config_file(conf, conffile, 1) < 0)
                exit_player(EXIT_NONE);
            free(conffile);
        }
    }
#endif
}

#define PROFILE_CFG_PROTOCOL "protocol."

static void load_per_protocol_config(m_config_t *conf, const char *const file)
{
    char *str;
    char protocol[strlen(PROFILE_CFG_PROTOCOL) + strlen(file) + 1];
    m_profile_t *p;

    /* does filename actually use a protocol ? */
    str = strstr(file, "://");
    if (!str)
        return;

    sprintf(protocol, "%s%s", PROFILE_CFG_PROTOCOL, file);
    protocol[strlen(PROFILE_CFG_PROTOCOL) + strlen(file) - strlen(str)] = '\0';
    p = m_config_get_profile(conf, protocol);
    if (p) {
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_LoadingProtocolProfile, protocol);
        m_config_set_profile(conf, p);
    }
}

#define PROFILE_CFG_EXTENSION "extension."

static void load_per_extension_config(m_config_t *conf, const char *const file)
{
    char *str;
    char extension[strlen(PROFILE_CFG_EXTENSION) + 8];
    m_profile_t *p;

    /* does filename actually have an extension ? */
    str = strrchr(filename, '.');
    if (!str)
        return;

    sprintf(extension, PROFILE_CFG_EXTENSION);
    strncat(extension, ++str, 7);
    p = m_config_get_profile(conf, extension);
    if (p) {
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_LoadingExtensionProfile, extension);
        m_config_set_profile(conf, p);
    }
}

#define PROFILE_CFG_VO "vo."
#define PROFILE_CFG_AO "ao."

static void load_per_output_config(m_config_t *conf, char *cfg, char *out)
{
    char profile[strlen(cfg) + strlen(out) + 1];
    m_profile_t *p;

    sprintf(profile, "%s%s", cfg, out);
    p = m_config_get_profile(conf, profile);
    if (p) {
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_LoadingExtensionProfile, profile);
        m_config_set_profile(conf, p);
    }
}

/**
 * @brief Tries to load a config file.
 * @return 0 if file was not found, 1 otherwise
 */
static int try_load_config(m_config_t *conf, const char *file)
{
    struct stat st;
    if (stat(file, &st))
        return 0;
    mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_LoadingConfig, file);
    m_config_parse_config_file(conf, file, 0);
    return 1;
}

static void load_per_file_config(m_config_t *conf, const char *const file)
{
    char *confpath;
    char cfg[PATH_MAX];
    const char *name;

    if (strlen(file) > PATH_MAX - 14) {
    	mp_msg(MSGT_CPLAYER, MSGL_WARN, MSGTR_FilenameTooLong);
        return;
    }
    sprintf(cfg, "%s.conf", file);

    name = mp_basename(cfg);
    if (use_filedir_conf) {
        char dircfg[PATH_MAX];
        strcpy(dircfg, cfg);
        strcpy(dircfg + (name - cfg), "mplayer.conf");
        try_load_config(conf, dircfg);

        if (try_load_config(conf, cfg))
            return;
    }

    if ((confpath = get_path(name)) != NULL) {
        try_load_config(conf, confpath);

        free(confpath);
    }
}

static int load_profile_config(m_config_t *conf, const char *const file)
{
    if (file) {
        load_per_protocol_config(conf, file);
        load_per_extension_config(conf, file);
        load_per_file_config(conf, file);
    }

    return file != NULL;
}

/* When libmpdemux performs a blocking operation (network connection or
 * cache filling) if the operation fails we use this function to check
 * if it was interrupted by the user.
 * The function returns a new value for eof. */
static int libmpdemux_was_interrupted(int eof)
{
    mp_cmd_t *cmd;
    if ((cmd = mp_input_get_cmd(0, 0, 0)) != NULL) {
        switch (cmd->id) {
        case MP_CMD_QUIT:
            run_command(mpctx, cmd);
        case MP_CMD_PLAY_TREE_STEP:
            eof = (cmd->args[0].v.i > 0) ? PT_NEXT_ENTRY : PT_PREV_ENTRY;
            mpctx->play_tree_step = (cmd->args[0].v.i == 0) ? 1 : cmd->args[0].v.i;
            break;
        case MP_CMD_PLAY_TREE_UP_STEP:
            eof = (cmd->args[0].v.i > 0) ? PT_UP_NEXT : PT_UP_PREV;
            break;
        case MP_CMD_PLAY_ALT_SRC_STEP:
            eof = (cmd->args[0].v.i > 0) ? PT_NEXT_SRC : PT_PREV_SRC;
            break;
        }
        mp_cmd_free(cmd);
    }
    return eof;
}

static int playtree_add_playlist(play_tree_t *entry)
{
#ifdef GEKKO
    // WiiMC+ plays one file at a time, without MPlayer's play tree: a file
    // that turns out to be a list (an address of Online Media opened as a
    // video) crashed here on playtree_iter NULL (DSI, user 01/12, the list of
    // Dragon Ball Z). The list is dropped and the file ends: "cannot play"
    if (!mpctx->playtree_iter) {
        mp_msg(MSGT_CPLAYER, MSGL_ERR, "wii: a list inside the file, not played (no play tree)\n");
        if (entry)
            play_tree_free_list(entry, 1);
        return PT_NEXT_ENTRY;
    }
#endif
    play_tree_add_bpf(entry, filename);

#ifdef CONFIG_GUI
    if (use_gui) {
        if (entry) {
            guiPlaylistAdd(entry, mconfig);
            play_tree_free_list(entry, 1);
        }
    } else
#endif
    {
        if (!entry) {
            entry = mpctx->playtree_iter->tree;
            if (play_tree_iter_step(mpctx->playtree_iter, 1, 0) != PLAY_TREE_ITER_ENTRY)
                return PT_NEXT_ENTRY;
            // Loop with a single file
            if (mpctx->playtree_iter->tree == entry &&
                play_tree_iter_up_step(mpctx->playtree_iter, 1, 0) != PLAY_TREE_ITER_ENTRY)
                return PT_NEXT_ENTRY;
            play_tree_remove(entry, 1, 1);
            return PT_NEXT_SRC;
        }
        play_tree_insert_entry(mpctx->playtree_iter->tree, entry);
        play_tree_set_params_from(entry, mpctx->playtree_iter->tree);
        entry = mpctx->playtree_iter->tree;
        if (play_tree_iter_step(mpctx->playtree_iter, 1, 0) != PLAY_TREE_ITER_ENTRY)
            return PT_NEXT_ENTRY;
        play_tree_remove(entry, 1, 1);
    }
    return PT_NEXT_SRC;
}

void add_subtitles(char *filename, float fps, int noerr)
{
    sub_data *subd;
#ifdef CONFIG_ASS
    ASS_Track *asst = 0;
#endif

    if (filename == NULL || mpctx->set_of_sub_size >= MAX_SUBTITLE_FILES)
        return;

    subd = sub_read_file(filename, fps);
#ifdef CONFIG_ASS
    if (ass_enabled)
#ifdef CONFIG_ICONV
        asst = ass_read_stream(ass_library, filename, sub_cp);
#else
        asst = ass_read_stream(ass_library, filename, 0);
#endif
    if (ass_enabled && subd && !asst)
        asst = ass_read_subdata(ass_library, subd, fps);

    if (!asst && !subd)
#else
    if (!subd)
#endif
        mp_msg(MSGT_CPLAYER, noerr ? MSGL_WARN : MSGL_ERR, MSGTR_CantLoadSub,
               filename_recode(filename));

#ifdef CONFIG_ASS
    if (!asst && !subd)
        return;
    mpctx->set_of_ass_tracks[mpctx->set_of_sub_size] = asst;
#else
    if (!subd)
        return;
#endif
    mpctx->set_of_subtitles[mpctx->set_of_sub_size] = subd;
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_FILE_SUB_ID=%d\n", mpctx->set_of_sub_size);
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_FILE_SUB_FILENAME=%s\n",
           filename_recode(filename));
    ++mpctx->set_of_sub_size;
    mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_AddedSubtitleFile, mpctx->set_of_sub_size,
           filename_recode(filename));
}

static int add_vob_subtitle(const char *vobname, const char *const ifo, int force, void *spu)
{
    if (!vobname)
        return 0;
#ifdef GEKKO
    if(vo_vobsub)
    	return 0;
#else
    assert(!vo_vobsub);
#endif
    vo_vobsub = vobsub_open(vobname, ifo, force, spu);

    if (!vo_vobsub && force)
        mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_CantLoadSub,
               filename_recode(vobname));

    return !!vo_vobsub;
}

// FIXME: if/when the GUI calls this, global sub numbering gets (potentially) broken.
void update_set_of_subtitles(void)
{
    // subdata was changed, set_of_sub... have to be updated.
    sub_data **const set_of_subtitles = mpctx->set_of_subtitles;
    int i;
    if (mpctx->set_of_sub_size > 0 && subdata == NULL) { // *subdata was deleted
        for (i = mpctx->set_of_sub_pos + 1; i < mpctx->set_of_sub_size; ++i)
            set_of_subtitles[i - 1] = set_of_subtitles[i];
        set_of_subtitles[mpctx->set_of_sub_size - 1] = NULL;
        --mpctx->set_of_sub_size;
        if (mpctx->set_of_sub_size > 0)
            subdata = set_of_subtitles[mpctx->set_of_sub_pos = 0];
    } else if (mpctx->set_of_sub_size > 0 && subdata != NULL) { // *subdata was changed
        set_of_subtitles[mpctx->set_of_sub_pos] = subdata;
    } else if (mpctx->set_of_sub_size <= 0 && subdata != NULL) { // *subdata was added
        set_of_subtitles[mpctx->set_of_sub_pos = mpctx->set_of_sub_size] = subdata;
        ++mpctx->set_of_sub_size;
    }
}

/**
 * @brief Append a formatted string.
 * @param buf buffer to print into
 * @param pos position of terminating 0 in buf
 * @param len maximum number of characters in buf, not including terminating 0
 * @param format printf format string
 */
static void saddf(char *buf, unsigned *pos, int len, const char *format, ...)
{
    va_list va;
    va_start(va, format);
    *pos += vsnprintf(&buf[*pos], len - *pos, format, va);
    va_end(va);
    if (*pos >= len) {
        buf[len] = 0;
        *pos     = len;
    }
}

/**
 * @brief Append time in the hh:mm:ss.f format.
 * @param buf buffer to print into
 * @param pos position of terminating 0 in buf
 * @param len maximum number of characters in buf, not including terminating 0
 * @param time time value to convert/append
 */
static void sadd_hhmmssf(char *buf, unsigned *pos, int len, float time)
{
    int64_t tenths = 10 * time;
    int f1 = tenths % 10;
    int ss = (tenths / 10) % 60;
    int mm = (tenths / 600) % 60;
    int hh = tenths / 36000;
    if (time <= 0) {
        saddf(buf, pos, len, "unknown");
        return;
    }
    if (hh > 0)
        saddf(buf, pos, len, "%2d:", hh);
    if (hh > 0 || mm > 0)
        saddf(buf, pos, len, "%02d:", mm);
    saddf(buf, pos, len, "%02d.%1d", ss, f1);
}

/**
 * @brief Print the status line.
 * @param a_pos audio position
 * @param a_v A-V desynchronization
 * @param corr amount out A-V synchronization
 */
static void print_status(float a_pos, float a_v, float corr)
{
#ifndef GEKKO
    sh_video_t *const sh_video = mpctx->sh_video;
    int width;
    char *line;
    unsigned pos = 0;
    get_screen_size();
    if (screen_width > 0)
        width = screen_width;
    else
        width = 80;
#if defined(__MINGW32__) || defined(__CYGWIN__) || defined(__OS2__)
    /* Windows command line is broken (MinGW's rxvt works, but we
     * should not depend on that). */
    width--;
#endif
    line = malloc(width + 1); // one additional char for the terminating null

    // Audio time
    if (mpctx->sh_audio) {
        saddf(line, &pos, width, "A:%6.1f ", a_pos);
        if (!sh_video) {
            float len = demuxer_get_time_length(mpctx->demuxer);
            saddf(line, &pos, width, "(");
            sadd_hhmmssf(line, &pos, width, a_pos);
            saddf(line, &pos, width, ") of %.1f (", len);
            sadd_hhmmssf(line, &pos, width, len);
            saddf(line, &pos, width, ") ");
        }
    }

    // Video time
    if (sh_video)
        saddf(line, &pos, width, "V:%6.1f ", sh_video->pts);

    // A-V sync
    if (mpctx->sh_audio && sh_video)
        saddf(line, &pos, width, "A-V:%7.3f ct:%7.3f ", a_v, corr);

    // Video stats
    if (sh_video)
        saddf(line, &pos, width, "%3d/%3d ",
              (int)sh_video->num_frames,
              (int)sh_video->num_frames_decoded);

    // CPU usage
    if (sh_video) {
        if (sh_video->timer > 0.5)
            saddf(line, &pos, width, "%2d%% %2d%% %4.1f%% ",
                  (int)(100.0 * video_time_usage * playback_speed / (double)sh_video->timer),
                  (int)(100.0 * vout_time_usage * playback_speed / (double)sh_video->timer),
                  (100.0 * audio_time_usage * playback_speed / (double)sh_video->timer));
        else
            saddf(line, &pos, width, "??%% ??%% ??,?%% ");
    } else if (mpctx->sh_audio) {
        if (mpctx->delay > 0.5)
            saddf(line, &pos, width, "%4.1f%% ",
                  100.0 * audio_time_usage / (double)mpctx->delay);
        else
            saddf(line, &pos, width, "??,?%% ");
    }

    // VO stats
    if (sh_video)
        saddf(line, &pos, width, "%d %d ", drop_frame_cnt, output_quality);

#ifdef CONFIG_STREAM_CACHE
    // cache stats
    if (stream_cache_size > 0)
        saddf(line, &pos, width, "%d%% ", cache_fill_status(mpctx->stream));
#endif

    // other
    if (playback_speed != 1)
        saddf(line, &pos, width, "%4.2fx ", playback_speed);

    // end
    if (erase_to_end_of_line) {
        line[pos] = 0;
        mp_msg(MSGT_STATUSLINE, MSGL_STATUS, "%s%s\r", line, erase_to_end_of_line);
    } else {
        memset(&line[pos], ' ', width - pos);
        line[width] = 0;
        mp_msg(MSGT_STATUSLINE, MSGL_STATUS, "%s\r", line);
    }
    free(line);
#endif
}

static void stream_dump_progress_start(void)
{
    stream_dump_start_time = stream_dump_last_print_time = GetTimerMS();
}

static void stream_dump_progress(uint64_t len, stream_t *stream)
{
    unsigned t = GetTimerMS();
    uint64_t start = stream->start_pos;
    uint64_t end   = stream->end_pos;
    uint64_t pos   = stream->pos;

    stream_dump_count += len;
    if (t - stream_dump_last_print_time - 1000 > UINT_MAX / 2)
        return;
    stream_dump_last_print_time = t;
    /* TODO: pretty print sizes; ETA */
    if (end > start && pos >= start && pos <= end) {
        mp_msg(MSGT_STATUSLINE, MSGL_STATUS, MSGTR_DumpBytesWrittenPercent,
               stream_dump_count, 100.0 * (pos - start) / (end - start));
    } else {
        mp_msg(MSGT_STATUSLINE, MSGL_STATUS, MSGTR_DumpBytesWritten,
               stream_dump_count);
    }
}

static void stream_dump_progress_end(void)
{
    mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_DumpBytesWrittenTo,
           stream_dump_count, stream_dump_name);
}

/**
 * @brief Build a chain of audio filters that converts the input format.
 * to the ao's format, taking into account the current playback_speed.
 * @param sh_audio describes the requested input format of the chain.
 * @param ao_data describes the requested output format of the chain.
 */

//extern int wiim_inf;
/* static double audioSampleRate = 60.0 / 1.001;
static double audioSampleRateDS = 90.0 / 1.50436;
float AudioCalculateRatio(float inputSampleRate, float desiredFPS, float desiredSampleRate) {
	return desiredSampleRate * 729000000 / (12162162 * desiredFPS * inputSampleRate);
}
*/
static int build_afilter_chain(sh_audio_t *sh_audio, ao_data_t *ao_data)
{
    int new_srate;
    int result;
    if (!sh_audio) {
#ifdef CONFIG_GUI
        if (use_gui)
            gui(GUI_SET_AFILTER, NULL);
#endif
        mpctx->mixer.afilter = NULL;
        return 0;
    }
    if (af_control_any_rev(sh_audio->afilter,
                           AF_CONTROL_PLAYBACK_SPEED | AF_CONTROL_SET,
                           &playback_speed)) {
        new_srate = sh_audio->samplerate;
    } else {
		/* Audio playback speed */
        new_srate = sh_audio->samplerate * playback_speed;
        if (new_srate != ao_data->samplerate) {
            // limits are taken from libaf/af_resample.c
            if (new_srate < 8000)
                new_srate = 8000;
            if (new_srate > 192000)
                new_srate = 192000;
            playback_speed = (float)new_srate / (float)sh_audio->samplerate;
        }
    }
	//Works but the rate is not correct, it still stutters rarely.
	//double up_rate;
	//up_rate = ((float)60.0 / 1.001) / ((float)90.0 / 1.50436);
	//up_rate = ((float)90.0 / 1.50436) / ((float)60.0 / 1.001);
//	if(vmode->xfbHeight < 480)
		//ao_data->samplerate = 48000 * up_rate; //48091
//		ao_data->samplerate = 48001; //48091
//	else
//		ao_data->samplerate = 48000;
/*	if(vmode->xfbHeight < 480)
		ao_data->samplerate = 48091; //try 47909
	else
		ao_data->samplerate = 48000; */
	//wiim_inf = ao_data->samplerate;

    result = init_audio_filters(sh_audio, new_srate,
                                &ao_data->samplerate, &ao_data->channels, &ao_data->format);
    mpctx->mixer.afilter = sh_audio->afilter;
#ifdef CONFIG_GUI
    if (use_gui)
        gui(GUI_SET_AFILTER, sh_audio->afilter);
#endif
    return result;
}
/*
static int adjust_samplerate(sh_audio_t *sh_audio, ao_data_t *ao_data)
{
	int result;
	result = update_srate(sh_audio, sh_audio->samplerate * update_audio_rate,
                                &ao_data->samplerate);
	return result;
}*/

typedef struct mp_osd_msg mp_osd_msg_t;
struct mp_osd_msg {
    mp_osd_msg_t *prev; ///< Previous message on the stack
    char msg[128];      ///< Message text
    int id, level, started;
    unsigned time;      ///< Display duration in ms
};

static mp_osd_msg_t *osd_msg_stack; ///< OSD message stack

/**
 * @brief Add a message on the OSD message stack.
 *
 * If a message with the same id is already present in the stack
 * it is pulled on top of the stack, otherwise a new message is created.
 */
void set_osd_msg(int id, int level, int time, const char *fmt, ...)
{
    mp_osd_msg_t *msg, *last = NULL;
    va_list va;
    int r;

    // look if the id is already in the stack
    for (msg = osd_msg_stack; msg && msg->id != id;
         last = msg, msg = msg->prev) ;
    // not found: alloc it
    if (!msg) {
        msg           = calloc(1, sizeof(mp_osd_msg_t));
        msg->prev     = osd_msg_stack;
        osd_msg_stack = msg;
    } else if (last) { // found, but it's not on top of the stack
        last->prev    = msg->prev;
        msg->prev     = osd_msg_stack;
        osd_msg_stack = msg;
    }
    // write the msg
    va_start(va, fmt);
    r = vsnprintf(msg->msg, 128, fmt, va);
    va_end(va);
    if (r >= 128)
        msg->msg[127] = 0;
    // set id and time
    msg->id    = id;
    msg->level = level;
    msg->time  = time;
}

/**
 * @brief Remove a message from the OSD stack.
 *
 * This function can be used to get rid of a message right away.
 */
void rm_osd_msg(int id)
{
    mp_osd_msg_t *msg, *last = NULL;

    // Search for the msg
    for (msg = osd_msg_stack; msg && msg->id != id;
         last = msg, msg = msg->prev) ;
    if (!msg)
        return;

    // Detach it from the stack and free it
    if (last)
        last->prev = msg->prev;
    else
        osd_msg_stack = msg->prev;
    free(msg);
}

/**
 * @brief Remove all messages from the OSD stack.
 */
static void clear_osd_msgs(void)
{
    mp_osd_msg_t *msg = osd_msg_stack, *prev = NULL;
    while (msg) {
        prev = msg->prev;
        free(msg);
        msg = prev;
    }
    osd_msg_stack = NULL;
}

/**
 * @brief Get the current message from the OSD stack.
 *
 * This function decrements the message timer and destroys the old ones.
 * The message that should be displayed is returned (if any).
 */
static mp_osd_msg_t *get_osd_msg(void)
{
    mp_osd_msg_t *msg, *prev, *last = NULL;
    static unsigned last_update;
    unsigned now = GetTimerMS();
    unsigned diff;
    char hidden_dec_done = 0;

    if (osd_visible) {
        // 36000000 means max timed visibility is 1 hour into the future, if
        // the difference is greater assume it's wrapped around from below 0
        if (osd_visible - now > 36000000) {
            osd_visible = 0;
            vo_osd_progbar_type = -1; // disable
            vo_osd_changed(OSDTYPE_PROGBAR);
            if (mpctx->osd_function != OSD_PAUSE)
                mpctx->osd_function = OSD_PLAY;
        }
    }

    if (!last_update)
        last_update = now;
    diff = now >= last_update ? now - last_update : 0;

    last_update = now;

    // Look for the first message in the stack with high enough level.
    for (msg = osd_msg_stack; msg; last = msg, msg = prev) {
        prev = msg->prev;
        if (msg->level > osd_level && hidden_dec_done)
            continue;
        // The message has a high enough level or it is the first hidden one
        // in both cases we decrement the timer or kill it.
        if (!msg->started || msg->time > diff) {
            if (msg->started)
                msg->time -= diff;
            else
                msg->started = 1;
            // display it
            if (msg->level <= osd_level)
                return msg;
            hidden_dec_done = 1;
            continue;
        }
        // kill the message
        free(msg);
        if (last) {
            last->prev = prev;
            msg = last;
        } else {
            osd_msg_stack = prev;
            msg = NULL;
        }
    }
    // Nothing found
    return NULL;
}

/**
 * @brief Display the OSD bar.
 *
 * Display the OSD bar or fall back on a simple message.
 */
void set_osd_bar(int type, const char *name, double min, double max, double val)
{
    if (osd_level < 1)
        return;

    if (mpctx->sh_video) {
        osd_visible = (GetTimerMS() + 1000) | 1;
        vo_osd_progbar_type  = type;
        vo_osd_progbar_value = 256 * (val - min) / (max - min);
        vo_osd_changed(OSDTYPE_PROGBAR);
        return;
    }

    set_osd_msg(OSD_MSG_BAR, 1, osd_duration, "%s: %d %%",
                name, ROUND(100 * (val - min) / (max - min)));
}

/**
 * @brief Display text subtitles on the OSD.
 */
void set_osd_subtitle(subtitle *subs)
{
    int i;
    vo_sub = subs;
    vo_osd_changed(OSDTYPE_SUBTITLE);
    if (!mpctx->sh_video) {
        // reverse order, since newest set_osd_msg is displayed first
        for (i = SUB_MAX_TEXT - 1; i >= 0; i--) {
            if (!subs || i >= subs->lines || !subs->text[i])
                rm_osd_msg(OSD_MSG_SUB_BASE + i);
            else {
                // HACK: currently display time for each sub line except the last is set to 2 seconds.
                int display_time = i == subs->lines - 1 ? 180000 : 2000;
                set_osd_msg(OSD_MSG_SUB_BASE + i, 1, display_time, "%s", subs->text[i]);
            }
        }
    }
}

/**
 * @brief Update the OSD message line.
 *
 * This function displays the current message on the vo OSD or on the term.
 * If the stack is empty and the OSD level is high enough the timer
 * is displayed (only on the vo OSD).
 */
static void update_osd_msg(void)
{
    mp_osd_msg_t *msg;
    static char osd_text[128] = "";
    static char osd_text_timer[128];

    // we need some mem for vo_osd_text
    vo_osd_text = (unsigned char *)osd_text;

    // Look if we have a msg
    if ((msg = get_osd_msg())) {
        if (strcmp(osd_text, msg->msg)) {
            strncpy((char *)osd_text, msg->msg, 127);
            if (mpctx->sh_video)
                vo_osd_changed(OSDTYPE_OSD);
            else if (term_osd)
                mp_msg(MSGT_CPLAYER, MSGL_STATUS, "%s%s\n", term_osd_esc, msg->msg);
        }
        return;
    }

    if (mpctx->sh_video) {
        // fallback on the timer
        if (osd_level >= 2) {
            int len = demuxer_get_time_length(mpctx->demuxer);
            int percentage = -1;
            char percentage_text[10];
            char fractions_text[4];
            double pts = demuxer_get_current_time(mpctx->demuxer);
            int pts_seconds = pts;

            if (mpctx->osd_show_percentage)
                percentage = demuxer_get_percent_pos(mpctx->demuxer);

            if (percentage >= 0)
                snprintf(percentage_text, 9, " (%d%%)", percentage);
            else
                percentage_text[0] = 0;

            if (osd_fractions == 1) {
                // print fractions as sub-second timestamp
                snprintf(fractions_text, sizeof(fractions_text), ".%02d",
                         (int)((pts - pts_seconds) * 100) % 100);
            } else if (osd_fractions == 2) {
                // print fractions by estimating the frame count within the
                // second

                // rounding or cutting off numbers after the decimal point
                // causes problems because of float's precision and movies,
                // whose first frame is not exactly at timestamp 0. Therefore,
                // we add 0.2 and cut off at the decimal point, which proved
                // as good heuristic
                snprintf(fractions_text, sizeof(fractions_text), ".%02d",
                         (int)((pts - pts_seconds) *
                               mpctx->sh_video->fps + 0.2));
            } else {
                // do not print fractions
                fractions_text[0] = 0;
            }

            if (osd_level == 3)
                snprintf(osd_text_timer, 63,
                         "%c %02d:%02d:%02d%s / %02d:%02d:%02d%s",
                         mpctx->osd_function, pts_seconds / 3600, (pts_seconds / 60) % 60, pts_seconds % 60,
                         fractions_text, len / 3600, (len / 60) % 60, len % 60,
                         percentage_text);
            else
                snprintf(osd_text_timer, 63, "%c %02d:%02d:%02d%s%s",
                         mpctx->osd_function, pts_seconds / 3600, (pts_seconds / 60) % 60,
                         pts_seconds % 60, fractions_text, percentage_text);
        } else
            osd_text_timer[0] = 0;

        // always decrement the percentage timer
        if (mpctx->osd_show_percentage)
            mpctx->osd_show_percentage--;

        if (strcmp(osd_text, osd_text_timer)) {
            strncpy(osd_text, osd_text_timer, 63);
            vo_osd_changed(OSDTYPE_OSD);
        }
        return;
    }

    // Clear the term osd line
    if (term_osd && osd_text[0]) {
        osd_text[0] = 0;
        printf("%s\n", term_osd_esc);
    }
}

void reinit_audio_chain(void)
{
    if (!mpctx->sh_audio)
        return;
    if (!(initialized_flags & INITIALIZED_ACODEC)) {
        current_module = "init_audio_codec";
        mp_msg(MSGT_CPLAYER, MSGL_INFO, "==========================================================================\n");
        if (!init_best_audio_codec(mpctx->sh_audio, audio_codec_list, audio_fm_list))
            goto init_error;
        initialized_flags |= INITIALIZED_ACODEC;
        mp_msg(MSGT_CPLAYER, MSGL_INFO, "==========================================================================\n");
    }

    if (!(initialized_flags & INITIALIZED_AO)) {
        current_module     = "af_preinit";
        ao_data.samplerate = force_srate;
        ao_data.channels   = 0;
        ao_data.format     = audio_output_format;
        // first init to detect best values
        if (!init_audio_filters(mpctx->sh_audio,  // preliminary init
                                // input:
                                mpctx->sh_audio->samplerate,
                                // output:
                                &ao_data.samplerate, &ao_data.channels, &ao_data.format)) {
            mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_AudioFilterChainPreinitError);
            exit_player(EXIT_ERROR);
        }
        current_module   = "ao2_init";
        mpctx->audio_out = init_best_audio_out(audio_driver_list,
                                               0, // plugin flag
                                               ao_data.samplerate,
                                               ao_data.channels,
                                               ao_data.format, 0);
        if (!mpctx->audio_out) {
            mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_CannotInitAO);
            goto init_error;
        }
        initialized_flags |= INITIALIZED_AO;
        mp_msg(MSGT_CPLAYER, MSGL_INFO, "AO: [%s] %dHz %dch %s (%d bytes per sample)\n",
               mpctx->audio_out->info->short_name,
               ao_data.samplerate, ao_data.channels,
               af_fmt2str_short(ao_data.format),
               af_fmt2bits(ao_data.format) / 8);
        mp_msg(MSGT_CPLAYER, MSGL_V, "AO: Description: %s\nAO: Author: %s\n",
               mpctx->audio_out->info->name, mpctx->audio_out->info->author);
        if (strlen(mpctx->audio_out->info->comment) > 0)
            mp_msg(MSGT_CPLAYER, MSGL_V, "AO: Comment: %s\n", mpctx->audio_out->info->comment);
    }

    // init audio filters:
    current_module = "af_init";
    if (!build_afilter_chain(mpctx->sh_audio, &ao_data)) {
        mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_NoMatchingFilter);
        goto init_error;
    }
    mpctx->mixer.audio_out = mpctx->audio_out;
    mpctx->mixer.volstep   = volstep;
    return;

init_error:
    uninit_player(INITIALIZED_ACODEC | INITIALIZED_AO); // close codec and possibly AO
    mpctx->sh_audio    = mpctx->d_audio->sh = NULL; // -> nosound
    mpctx->d_audio->id = -2;
}

// Return pts value corresponding to the end point of audio written to the
// ao so far.
static double written_audio_pts(sh_audio_t *sh_audio, demux_stream_t *d_audio)
{
    double buffered_output;
    // first calculate the end pts of audio that has been output by decoder
    double a_pts = calc_a_pts(sh_audio, d_audio);
    // Now a_pts hopefully holds the pts for end of audio from decoder.
    // Subtract data in buffers between decoder and audio out.

    // Decoded but not filtered
    a_pts -= sh_audio->a_buffer_len / (double)sh_audio->o_bps;

    // Data buffered in audio filters, measured in bytes of "missing" output
    buffered_output = af_calc_delay(sh_audio->afilter);

    // Data that was ready for ao but was buffered because ao didn't fully
    // accept everything to internal buffers yet
    buffered_output += sh_audio->a_out_buffer_len;

    // Filters divide audio length by playback_speed, so multiply by it
    // to get the length in original units without speedup or slowdown
    a_pts -= buffered_output * playback_speed / ao_data.bps;

    return a_pts;
}

// Return pts value corresponding to currently playing audio.
double playing_audio_pts(sh_audio_t *sh_audio, demux_stream_t *d_audio,
                         const ao_functions_t *audio_out)
{
    return written_audio_pts(sh_audio, d_audio) - playback_speed *
           audio_out->get_delay();
}

static int is_at_end(MPContext *mpctx, m_time_size_t *end_at, double pts)
{
    switch (end_at->type) {
    case END_AT_TIME: return end_at->pos <= pts;
    case END_AT_SIZE: return end_at->pos <= stream_tell(mpctx->stream);
    }
    return 0;
}

// A web file the server sends whole with no length and no seek (RiiTube):
// the part already downloaded, which the cache holds, in seconds (first up
// to last; cur: where the video is). Bytes to seconds by the file's average:
// its length and duration once the download is over, else the part read so
// far. 0: not such a file, or too early to tell
static int wii_download_span(double *first, double *last, double *cur)
{
	extern int wii_stream_finite; // stream.c
	extern volatile long long wii_stream_complete; // stream.c: the length, once all is here
	extern int wii_cache_range(stream_t *stream, off_t *lo, off_t *hi); // cache2.c
	off_t lo, hi, pos, total = (off_t)wii_stream_complete;
	double len, bps;
	stream_t *st = mpctx->stream;

	if(!wii_stream_finite || !st || st->seek || st->type != STREAMTYPE_STREAM || !mpctx->demuxer ||
	   !wii_cache_range(st, &lo, &hi))
		return 0;
	*cur = demuxer_get_current_time(mpctx->demuxer);
	len = demuxer_get_time_length(mpctx->demuxer);
	pos = stream_tell(st);
	// no duration (MPEG-TS read without seek), or one already passed (a live
	// fragmented MP4, RiiTube's TV: its first piece, 2 s; a seek went back
	// to the start on the bench): no seeks
	if(len <= 0 || *cur > len + 1)
		return 0;
	if(total > 0)
		bps = total / len;
	else if(*cur >= 2 && pos > 0)
		bps = pos / *cur;
	else
		return 0;
	if(bps <= 0)
		return 0;
	// a margin from the edges: a seek lands on a keyframe after the point
	*first = lo <= 0 ? 0 : lo / bps + 2;
	*last = (total > 0 && hi >= total && len > 0) ? len : hi / bps - 10; // 5: "Buffering" right after (bench)
	if(*last > len)
		*last = len;
	return 1;
}

// the seek goes inside the downloaded part; past it, as far as the download
// has come (the user, 28/11: choice "A"). In: sec and mode as wiiSeek (mode
// 2 absolute, 0 relative); out: an absolute second. 0: no seek
static int wii_seek_in_download(int *sec, int *mode)
{
	double first, last, cur, target;

	if(!wii_download_span(&first, &last, &cur))
	{
		extern int wii_stream_finite;
		if(wii_stream_finite)
			printf("wii: no seek to %d: not known yet how long the file is (no seek on the server)\n", *sec);
		return 0;
	}
	target = *mode == 2 ? *sec : cur + *sec;
	if(target > last)
		target = last;
	if(target < first)
		target = first;
	if(fabs(target - cur) < 1)
	{
		printf("wii: no seek to %d: not downloaded yet (%.0f-%.0f s downloaded, at %.0f)\n", *sec, first, last, cur);
		return 0;
	}
	printf("wii: seek to %d in the downloaded part: %.0f s (%.0f-%.0f s downloaded, no seek on the server)\n",
		*mode == 2 ? *sec : (int)(cur + *sec), target, first, last);
	*sec = (int)target;
	*mode = 2;
	return 1;
}

// a web file in a container with an end (MP4, MKV, AVI, FLV: stream.c), even
// when its length is unknown (RiiTube's fragmented MP4s): a video, no live channel
int wiiStreamHasEnd()
{
	extern int wii_stream_finite; // stream.c
	return playing_file && controlledbygui != 2 && wii_stream_finite;
}

// for the video bar: up to where the video can go (the downloaded part of a
// file the server cannot seek), -1 when every point can be reached
double wiiGetDownloadedEnd()
{
	double first, last, cur;
	if(!playing_file || controlledbygui == 2 || !wii_download_span(&first, &last, &cur))
		return -1;
	return last;
}

// a Flipnote that repeats (libavformat/flipnote.c): its times keep growing
// turn after turn; the menu sees and asks for times within the turn
extern double ff_flipnote_loop_length;
// a DVD still (mp_dvdnav_restore_smpi): the disc is not read, its time stays
// at the still's start; the time shown goes on with the picture's
static int nav_still_on;           // in a still now
static double nav_still_t0;        // the disc's time when it began
static double nav_still_p0;        // the picture's time then
static double wii_current_time(void)
{
	double t = demuxer_get_current_time(mpctx->demuxer);
	if(nav_still_on && mpctx->sh_video && mpctx->stream && mpctx->stream->type == STREAMTYPE_DVDNAV)
	{
		double s = nav_still_t0 + (mpctx->sh_video->pts - nav_still_p0);
		if(s > t)
			t = s;
	}
	if(ff_flipnote_loop_length > 0)
		t = fmod(t, ff_flipnote_loop_length);
	return t;
}

static int dvdnav_synced; // the step of sound and picture at a DVD film's start checked (wii_dvdnav_film_tick)

static void wiiSeek(int sec, int mode)
{
	dvdnav_synced = 1; // a jump: the step is measured across it, not checked (user 08/12: -14 s)
	if(!playing_file || controlledbygui == 2)
		return;

	if(mode == 2 && ff_flipnote_loop_length > 0 && mpctx->demuxer) // a point of this turn
		sec += floor(demuxer_get_current_time(mpctx->demuxer) / ff_flipnote_loop_length) * ff_flipnote_loop_length;

	// why a seek is not done: into the log (user 25/11: a DLNA video did not
	// move when the line was pressed, the same file works on Dolphin)
	extern int wii_stream_finite; // stream.c: a web file with no seek, kept in the cache
	if(mpctx->stream && !mpctx->stream->seek && wii_stream_finite)
	{
		if(!wii_seek_in_download(&sec, &mode))
			return; // why: in the log
		// the seek goes on inside the downloaded part
	}
	else if(!mpctx->stream || !mpctx->stream->seek)
	{
		printf("wii: no seek to %d: the stream cannot seek (%s)\n", sec,
			mpctx->stream ? (mpctx->stream->type == STREAMTYPE_STREAM ? "network stream" : "no seek function") : "no stream");
		return;
	}

	if(!mpctx->demuxer || !mpctx->demuxer->seekable)
	{
		printf("wii: no seek to %d: the demuxer says the file cannot seek\n", sec);
		return;
	}

	//if(mpctx->demuxer->file_format == 35) // THP videos can't seek
		//return;                           // No longer an option since brstm seeking
	if(thp_vid)
		return;

	//if(strncmp(filename, "http:", 5) == 0 || strncmp(filename, "mms:", 4) == 0)
	if(strncmp(filename, "mms:", 4) == 0)
		return;

	//auto pts correction reset
	pts_counter = 0;

	mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_SEEK;
	cmd->name=strdup("seek");
	cmd->nargs = 2;
	cmd->args[0].v.f = sec; // # seconds
	cmd->args[1].v.i = mode;
	mp_input_queue_cmd(cmd);
}

unsigned waitLag = 0;
static int wii_av_hold = 0;           // a new file: no sound until its first picture
// TV channels (HLS): the cache holds only the few seconds the server has
// (fix272). Pause below this fill, start again from the other one (% of
// the cache, 16 MB: 0.5% = 80 KB, 3% = 490 KB)
#define WII_HLS_LOW_PERCENT    0.5
#define WII_HLS_RESUME_PERCENT 3.0
extern int wii_hls_active; // stream_hls.c
static unsigned int wii_file_start_ms = 0; // when the current file started playing
static unsigned int wii_av_hold_ms = 0;
static int wii_av_hold_frames = -1;  // a DVD film after its menu: no sound until a picture after this count
//rumble
//bool timerRumbleEnable = false;
//bool rumbleRandEnable = false;
//unsigned timerRumble = 0;
extern bool useDumbRP;

static int check_framedrop(double frame_time)
{
    // check for frame-drop:
    current_module = "check_framedrop";
    if (mpctx->sh_audio && !mpctx->d_audio->eof) {
        static int dropped_frames = 0;
        float delay = playback_speed * mpctx->audio_out->get_delay();
        float d     = delay - mpctx->delay;
        ++total_frame_cnt;
		if (seek_to_sec && new_load && total_frame_cnt > 1 && useDumbRP) {
			// Dumb Restore Points
		//	VIDEO_SetBlack(TRUE);
            wiiSeek(seek_to_sec, 0);
            //end_at.pos += seek_to_sec;
			new_load = false;
			//VIDEO_SetBlack(FALSE);
        } //else if (seek_to_sec && !new_load && total_frame_cnt > 8 && mpctx->demuxer->file_format == 3)
			//VIDEO_SetBlack(FALSE);
#ifdef GEKKO
        // Watchdog for videos the Wii can't decode in real time: the old
        // behaviour was to drop every frame forever (frozen picture, audio
        // still playing, sometimes a hang). Stop and tell the user instead.
        if (mpctx->osd_function == OSD_PAUSE || d > -WII_SLOW_LAG_SEC / 2) {
            wii_slow_since = 0;
        } else if (d < -WII_SLOW_LAG_SEC && mpctx->sh_video && wii_stop_if_slow) {
            unsigned int now = GetTimerMS();
            if (wii_slow_since == 0)
                wii_slow_since = now ? now : 1;
            else if (now - wii_slow_since > WII_SLOW_TIME_MS) {
                mp_msg(MSGT_CPLAYER, MSGL_WARN, "video too slow (A-V %.1fs), stopping\n", d);
                wii_slow_since = 0;
                wii_error   = WII_ERROR_TOO_SLOW;
                wii_error_w = mpctx->sh_video->disp_w;
                wii_error_h = mpctx->sh_video->disp_h;
                mpctx->eof  = 1;
                return frame_dropping;
            }
        }
#endif
        // we should avoid dropping too many frames in sequence unless we
        // are too late. and we allow 100ms A-V delay here:
		if(waitLag != 0)
			--waitLag;
        if (waitLag == 0 && d < -dropped_frames * frame_time - 0.100 &&
            mpctx->osd_function != OSD_PAUSE) {
            ++drop_frame_cnt;
            ++dropped_frames;
			//Freeze frame style of framedrop
#if 0
			if(dropped_frames > 0 && timerFadeBlack == 0) {
			//	wiiSeek(1, 0);
				timerFadeBlack = 30; //skip, not fade
				dropped_frames = 0;
				waitLag = 40;
				return 0;
			}
#endif
            return frame_dropping;
        } else
            dropped_frames = 0;
    }
    return 0;
}

static int generate_video_frame(sh_video_t *sh_video, demux_stream_t *d_video)
{
    unsigned char *start;
    int in_size;
    int hit_eof = 0;
    double pts;

    while (1) {
        int drop_frame = check_framedrop(sh_video->frametime);
        void *decoded_frame;
        current_module = "decode video";
        // XXX Time used in this call is not counted in any performance
        // timer now, OSD is not updated correctly for filter-added frames
        if (vf_output_queued_frame(sh_video->vfilter))
            break;
        current_module = "video_read_frame";
        in_size = ds_get_packet_pts(d_video, &start, &pts);
        if (in_size < 0) {
            // try to extract last frames in case of decoder lag
            in_size = 0;
            start   = NULL;
            pts     = MP_NOPTS_VALUE;
            hit_eof = 1;
        }
        if (in_size > max_framesize)
            max_framesize = in_size;
        current_module = "decode video";
        decoded_frame  = decode_video(sh_video, start, in_size, drop_frame, pts, NULL);
        if (decoded_frame) {
            update_subtitles(sh_video, sh_video->pts, mpctx->d_sub, 0);
            update_teletext(sh_video, mpctx->demuxer, 0);
            update_osd_msg();
            current_module = "filter video";
            if (filter_video(sh_video, decoded_frame, sh_video->pts))
                break;
        } else if (drop_frame)
            return -1;
        if (hit_eof)
            return 0;
    }
    return 1;
}

#ifdef HAVE_RTC
int rtc_fd = -1;
#endif

#ifndef GEKKO
static float timing_sleep(float time_frame)
{
#ifdef HAVE_RTC
    if (rtc_fd >= 0) {
        // -------- RTC -----------
        current_module = "sleep_rtc";
        while (time_frame > 0.000) {
            unsigned long rtc_ts;
            if (read(rtc_fd, &rtc_ts, sizeof(rtc_ts)) <= 0)
                mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_LinuxRTCReadError, strerror(errno));
            time_frame -= GetRelativeTime();
        }
    } else
#endif
    {
        // assume kernel HZ=100 for softsleep, works with larger HZ but with
        // unnecessarily high CPU usage
        float margin = softsleep ? 0.011 : 0;
        current_module = "sleep_timer";
        while (time_frame > margin) {
            usec_sleep(1000000 * (time_frame - margin));
            time_frame -= GetRelativeTime();
        }
        if (softsleep) {
            current_module = "sleep_soft";
            if (time_frame < 0)
                mp_msg(MSGT_AVSYNC, MSGL_WARN, MSGTR_SoftsleepUnderflow);
            while (time_frame > 0)
                time_frame -= GetRelativeTime();  // burn the CPU
        }
    }
    return time_frame;
}
#endif

// WiiMC+: "Show subtitles" (Settings) and the forced subtitles (user 27/11).
// Off: no subtitles, except a forced track (only the foreign parts and the
// signs) in the language of the audio. On: the language of the settings, then
// the track flagged default, then the only track; forced tracks only if
// nothing else. The forced track is not in the list of subtitles: choosing
// "none" there brings it back (wiiListTracks / wiiSelectTrack).
extern int wiiSubsShow(void); // main/playback.cpp
static int wii_forced_pos = -1; // the forced subtitles chosen by themselves (place for "sub")

/* WiiMC+ (fix560): the subtitles of a list, fetched while the video starts
   (playback.cpp SubsFetchThread). wiiLateSubFile: the number of the file
   that will ask; wiiLateSubReady (fetch thread): its subtitles in memory;
   the player's loop adds them (wii_late_sub_poll) as "wiimem://subs/<n>",
   opened by open_stream from memory (stream/open.c). */
static char *wii_late_sub = NULL;   // the SRT, mem2 (freed at the next one)
static int wii_late_sub_len = 0;
static volatile int wii_late_sub_gen = 0;   // its file's number (0: none)
static volatile int wii_late_sub_want = 0;  // the number of the file asking now
static int wii_late_sub_file = 0;           // the number of the file playing (mplayer_main)
static int wii_late_sub_added = 0;          // added to it
char wii_late_sub_name[64] = "";            // for the panel ("Italian")
static double wii_late_sub_start = 0;

void wiiLateSubFile(int gen)
{
	wii_late_sub_want = gen;
}

void wiiLateSubReady(int gen, char *data, int len, const char *name)
{
	char *old = NULL;
	if (gen != wii_late_sub_want) {
		mem2_free(data, MEM2_OTHER);
		return;
	}
	old = wii_late_sub; // a previous file's: MPlayer has copied it (new_memory_stream)
	wii_late_sub_len = len;
	snprintf(wii_late_sub_name, sizeof(wii_late_sub_name), "%s", name);
	wii_late_sub = data;
	wii_late_sub_gen = gen;
	if (old && old != data)
		mem2_free(old, MEM2_OTHER);
}

// stream/open.c: "wiimem://subs/<n>" from memory, NULL when not this file's
stream_t *wii_mem_stream(const char *fname)
{
	int gen = atoi(fname + 14);
	if (!wii_late_sub || gen != wii_late_sub_gen)
		return NULL;
	return new_memory_stream((unsigned char *)wii_late_sub, wii_late_sub_len);
}

static int wii_is_late_sub(const char *name)
{
	return name && strncmp(name, "wiimem://subs/", 14) == 0;
}

// in the player's loop: the subtitles of this file arrived, added (and shown
// when they are shown at the start, nothing else being shown)
static void wii_late_sub_poll(void)
{
	char name[32];
	int n;
	if (wii_late_sub_added || !wii_late_sub_file || wii_late_sub_gen != wii_late_sub_file || !mpctx->sh_video)
		return;
	wii_late_sub_added = 1;
	snprintf(name, sizeof(name), "wiimem://subs/%d", wii_late_sub_file);
	n = mpctx->set_of_sub_size;
	add_subtitles(name, mpctx->sh_video->fps, 1);
	if (n == mpctx->set_of_sub_size)
		return;
	mpctx->sub_counts[SUB_SOURCE_SUBS]++;
	++mpctx->global_sub_size;
	printf("subs: from the list added at %.1f s (%s)\n", mpctx->sh_video->pts, wii_late_sub_name);
	if (wiiSubsShow() && (mpctx->global_sub_pos < 0 || wii_forced_pos >= 0)) {
		int id = n;
		if (mp_property_do("sub_file", M_PROPERTY_SET, &id, mpctx) == M_PROPERTY_OK) {
			wii_forced_pos = -1;
			printf("subs: shown\n");
		}
	}
}


static int wii_lang_same(const char *a, const char *b)
{
    if (!a || !b || !a[0] || !b[0])
        return 1; // nothing known: it may be the same
    if (strcasecmp(a, b) == 0)
        return 1;
    return strlen(a) >= 2 && strlen(b) >= 2 && strncasecmp(a, b, 2) == 0; // "it" / "ita"
}

static int select_subtitle(MPContext *mpctx)
{
    // find the best sub to use
    int id;
    int found = 0;
    int show = wiiSubsShow();
    demuxer_t *d = mpctx->demuxer;
    const char *alang = mpctx->sh_audio ? mpctx->sh_audio->lang : NULL;
    mpctx->global_sub_pos = -1; // no subs by default
    // fix560: the list's subtitles, fetched for this file, come later
    wii_late_sub_file = wii_late_sub_want;
    wii_late_sub_added = 0;
    // the subtitles file shown in the previous file: those are freed. Setting
    // "sub" to none below does not clear it when this file has no subtitles at
    // all (UNAVAILABLE), and the closed captions check read the freed name:
    // crash DSI in strrchr (user 01/12, a YouTube video after one with subtitles)
    if (mpctx->set_of_sub_pos >= 0 && mpctx->set_of_sub_pos >= mpctx->set_of_sub_size)
        printf("subs: the previous file's subtitles place %d forgotten (%d now)\n", mpctx->set_of_sub_pos, mpctx->set_of_sub_size);
    mpctx->set_of_sub_pos = -1;
    wii_forced_pos = -1;
    dvdsub_id = -1; // the previous file's choice is not this file's
    if (vobsub_id >= 0) {
        // if user asks for a vobsub id, use that first.
        id    = vobsub_id;
        found = mp_property_do("sub_vob", M_PROPERTY_SET, &id, mpctx) == M_PROPERTY_OK;
    }

    // subtitle files beside the video: a full one when shown, else "x.forced.srt"
    if (!found && mpctx->set_of_sub_size > 0) {
        int k, want = -1, offs = 0;
        for (k = 0; k < SUB_SOURCE_SUBS; k++)
            offs += mpctx->sub_counts[k];
        for (k = 0; k < mpctx->set_of_sub_size && want < 0; k++)
            if (!show == !!mp_sub_forced_at(mpctx, offs + k))
                want = k;
        if (want < 0 && show)
            want = 0;
        if (want >= 0) {
            id    = want;
            found = mp_property_do("sub_file", M_PROPERTY_SET, &id, mpctx) == M_PROPERTY_OK;
            if (found && mp_sub_forced_at(mpctx, mpctx->global_sub_pos))
                wii_forced_pos = mpctx->global_sub_pos;
        }
    }

    if (!found && d) {
        sh_sub_t *pick = NULL, *by_lang = NULL, *by_flag = NULL, *only = NULL, *forced = NULL;
        int i, full = 0;
        for (i = 0; i < MAX_S_STREAMS; i++) {
            sh_sub_t *sh = d->s_streams[i];
            if (!sh)
                continue;
            if (sh->forced_track) {
                if (!forced && wii_lang_same(sh->lang, alang))
                    forced = sh;
                continue;
            }
            full++;
            only = sh;
            if (!by_flag && sh->default_track)
                by_flag = sh;
        }
        if (show && dvdsub_lang) {
            // the languages of the settings, in order ("it,ita,en,eng")
            const char *l = dvdsub_lang;
            while (*l && !by_lang) {
                int len = strcspn(l, ",");
                for (i = 0; i < MAX_S_STREAMS && !by_lang; i++) {
                    sh_sub_t *sh = d->s_streams[i];
                    if (sh && !sh->forced_track && sh->lang && len > 0 &&
                        strncasecmp(sh->lang, l, len) == 0)
                        by_lang = sh;
                }
                l += len;
                l += strspn(l, ",");
            }
        }
        if (show)
            pick = by_lang ? by_lang : by_flag ? by_flag : full == 1 ? only : NULL;
        if (!pick)
            pick = forced;
        if (pick) {
            id    = pick->sid;
            found = mp_property_do("sub_demux", M_PROPERTY_SET, &id, mpctx) == M_PROPERTY_OK;
            if (found && pick->forced_track)
                wii_forced_pos = mpctx->global_sub_pos;
        }
        printf("subs: %d full track(s), forced %s, show %s -> %s\n", full,
               forced ? (forced->lang ? forced->lang : "yes") : "no", show ? "on" : "off",
               !found ? "none" : wii_forced_pos >= 0 ? "forced" : "full");
    }
    if (!found) {
        // the demuxer may have started a track flagged default by itself
        id = -1;
        mp_property_do("sub", M_PROPERTY_SET, &id, mpctx);
        mpctx->global_sub_pos = -1;
    }
    // WiiMC+ (user 27/11): closed captions ("CC" tracks, x.cc.srt) with the
    // monospaced font, as on American TV (it was a setting, Monospaced)
    monospaced = 0;
    if (mpctx->d_sub && mpctx->d_sub->sh && mpctx->d_sub->id >= 0 && ((sh_sub_t *)mpctx->d_sub->sh)->cc_track)
        monospaced = 1;
    else if (mpctx->set_of_sub_pos >= 0 && mpctx->set_of_sub_pos < mpctx->set_of_sub_size &&
             mpctx->set_of_subtitles[mpctx->set_of_sub_pos] &&
             wii_is_cc_name(mp_basename(mpctx->set_of_subtitles[mpctx->set_of_sub_pos]->filename)))
        monospaced = 1;
    if (monospaced)
        printf("subs: closed captions, the monospaced font\n");
    // WiiMC+ (fix495): the language of the track picks the font of the
    // ideograms (libass/ass_font.c, wii_font_for)
    {
        extern char wii_sub_lang[16];
        wii_sub_lang[0] = 0;
        if (mpctx->d_sub && mpctx->d_sub->sh && ((sh_sub_t *)mpctx->d_sub->sh)->lang)
            snprintf(wii_sub_lang, sizeof(wii_sub_lang), "%s", ((sh_sub_t *)mpctx->d_sub->sh)->lang);
        if (wii_sub_lang[0])
            printf("subs: track language %s\n", wii_sub_lang);
    }
    return found;
}

#ifdef CONFIG_DVDNAV
#ifndef FF_B_TYPE
#define FF_B_TYPE 3
#endif
/**
 * @brief Store decoded video image.
 */
static mp_image_t *mp_dvdnav_copy_mpi(mp_image_t *to_mpi,
                                      mp_image_t *from_mpi)
{
    mp_image_t *mpi;

    // do not store B-frames
    if (from_mpi->pict_type == FF_B_TYPE)
        return to_mpi;

    if (to_mpi &&
        to_mpi->w == from_mpi->w &&
        to_mpi->h == from_mpi->h &&
        to_mpi->imgfmt == from_mpi->imgfmt)
        mpi = to_mpi;
    else {
        if (to_mpi)
            free_mp_image(to_mpi);
        if (from_mpi->w == 0 || from_mpi->h == 0)
            return NULL;
        mpi = alloc_mpi(from_mpi->w, from_mpi->h, from_mpi->imgfmt);
    }

    copy_mpi(mpi, from_mpi);
    return mpi;
}

bool wiiInDVDMenu();
// the film started from the disc's menu (user 08/12): the audio and the
// subtitles chosen in that menu, and the sound in step with the picture
static int dvdnav_want_aid = -1;    // the disc's audio, once its stream is read
static int dvdnav_want_sid = -1;    // the disc's subtitles
static int dvdnav_want_forced;      // they are the forced ones of the audio's language
static unsigned dvdnav_film_ms;     // when the film came from the menu (0: no)

static int dvdsub_want_take(MPContext *ctx)
{
    int sid = dvdnav_want_sid;
    if (sid < 0 || !ctx->sh_video)
        return 0;
    if (dvdsub_id == sid)
        return 1;
    if (mp_property_do("sub_demux", M_PROPERTY_SET, &sid, ctx) != M_PROPERTY_OK || sid < 0)
        return 0;
    wii_forced_pos = -1;
    if (dvdnav_want_forced) // "none" in the list brings them back
        wii_forced_pos = mpctx->global_sub_pos;
    printf("dvdnav: subtitles %d, %s (now %d)\n", dvdnav_want_sid,
           dvdnav_want_forced ? "the forced ones of the audio's language" : "chosen in the disc's menu", dvdsub_id);
    return 1;
}

// every turn of the playing loop (wii_guard)
static void wii_dvdnav_film_tick(unsigned now)
{
    unsigned t;
    if (!dvdnav_film_ms || !mpctx->stream || mpctx->stream->type != STREAMTYPE_DVDNAV)
        return;
    if (mpctx->osd_function == OSD_PAUSE)
        return;
    if (wiiInDVDMenu() && dvdnav_want_aid < 0) {
        printf("dvdnav: back in a menu, the film's checks dropped\n");
        dvdnav_film_ms = 0;
        return;
    }
    t = now - dvdnav_film_ms;
    if (dvdnav_want_sid >= 0 && (dvdsub_want_take(mpctx) || t > 10000))
        dvdnav_want_sid = -1;
    if (dvdnav_want_aid >= 0 && mpctx->d_audio) {
        int aid = dvdnav_want_aid;
        if (mpctx->d_audio->id == aid)
            dvdnav_want_aid = -1;
        else if (mpctx->demuxer && aid < MAX_A_STREAMS && mpctx->demuxer->a_streams[aid]) {
            // the film's tracks are read: the one of the disc's menu. As
            // "switch_audio" does, without asking the demuxer: MPEG-PS changes
            // only among the tracks it has counted, and at the start of the
            // film it had counted one (user 08/12: no change, English)
            sh_audio_t *sh2 = mpctx->demuxer->a_streams[aid];
            uninit_player(INITIALIZED_AO | INITIALIZED_ACODEC);
            mpctx->d_audio->id = aid;
            mpctx->d_audio->sh = sh2;
            ds_free_packs(mpctx->d_audio);
            sh2->ds = mpctx->d_audio;
            mpctx->sh_audio = sh2;
            audio_id = aid;
            reinit_audio_chain();
            printf("dvdnav: audio %d, chosen in the disc's menu (now %d)\n", dvdnav_want_aid, mpctx->d_audio->id);
            if (mpctx->d_audio->id == dvdnav_want_aid) {
                dvdnav_want_aid = -1;
                dvdnav_film_ms = now ? now : 1; // the step checked after the change
                dvdnav_synced = 0;
                return;
            }
        }
        if (t > 10000) {
            printf("dvdnav: audio %d of the disc's menu never read\n", dvdnav_want_aid);
            dvdnav_want_aid = -1;
        }
        if (dvdnav_want_aid >= 0)
            return;
    }
    // the sound ahead of the picture at the start of the film (user 07/12
    // and 08/12: sound on the black screen, the picture late after): a jump
    // back puts them together, as a seek by hand did
    if (!dvdnav_synced && t > 15000)
        dvdnav_synced = 1; // in step all along
    if (!dvdnav_synced && t > 1500 && !wiiInDVDMenu() && mpctx->sh_audio && mpctx->sh_video && mpctx->audio_out) {
        double a = playing_audio_pts(mpctx->sh_audio, mpctx->d_audio, mpctx->audio_out);
        double v = mpctx->sh_video->pts;
        if (a != MP_NOPTS_VALUE && v != MP_NOPTS_VALUE && fabs(v - a) > 0.3) {
            dvdnav_synced = 1;
            // no jump (user 08/12: the jump was seen every time): only the log
            printf("dvdnav: the film after a menu, picture %+.2f s from the sound (no jump)\n", v - a);
        }
    }
    if (dvdnav_synced && dvdnav_want_aid < 0 && dvdnav_want_sid < 0)
        dvdnav_film_ms = 0;
}

// diagnostics (user 08/12, "The Lion King": at the Disney intro and the
// film's start the picture stood still for seconds while the sound went on):
// a frame waited for more than 1 s, and why
static void wii_frame_waits_log(int waiting)
{
    static unsigned since;
    static int told;
    unsigned now = GetTimerMS();
    if (!waiting || !mpctx->sh_video) {
        since = 0;
        told = 0;
        return;
    }
    if (!since)
        since = now ? now : 1;
    if (!told && now - since > 1000 && mpctx->stream && mpctx->stream->type == STREAMTYPE_DVDNAV) {
        double off_p = 0, off_s = 0, a = MP_NOPTS_VALUE;
        int act = 0;
        told = 1;
        wii_cellpts_state(&off_p, &off_s, &act);
        if (mpctx->sh_audio && mpctx->audio_out)
            a = playing_audio_pts(mpctx->sh_audio, mpctx->d_audio, mpctx->audio_out);
        printf("wii: a frame waits %u ms: picture %.2f s, sound %.2f s, delay %.2f, frame time %.3f (fps %.3f), cell moves picture %+.2f sound %+.2f%s\n",
               now - since, mpctx->sh_video->pts, a == MP_NOPTS_VALUE ? -1.0 : a, mpctx->delay,
               mpctx->time_frame, mpctx->sh_video->fps, off_p, off_s, act ? " (film going on)" : "");
    }
}

void wii_menu_spu_highlight(uint32_t palette, int sx, int sy, int ex, int ey,
                            const unsigned int *clut, unsigned int clut_serial); // vo_gekko.c
int wii_menu_spu_update(void);
void wii_menu_spu_off(void);

/* A disc's menu (user 08/12): the picture of its buttons comes in a
   subtitle stream of the menu, read whatever the subtitles of the settings
   (off, or another track): in a menu the subtitles' stream is the menu's,
   out of it the one there was before comes back */
static int menu_sub_forced;          // the subtitles' stream is the menu's
static int menu_sub_id, menu_saved_id;
static void *menu_saved_sh;
static stream_t *menu_sub_stream;

static void wii_menu_sub_take(MPContext *ctx)
{
    demux_stream_t *ds = ctx->d_sub;
    int id;
    if (!ds || !ctx->demuxer)
        return;
    if (menu_sub_stream != ctx->stream) { // another file
        menu_sub_stream = ctx->stream;
        menu_sub_forced = 0;
    }
    id = mp_dvdnav_menu_spu_stream(ctx->stream);
    if (id < 0 || id >= MAX_S_STREAMS)
        return;
    if (!menu_sub_forced) {
        menu_saved_id = ds->id;
        menu_saved_sh = ds->sh;
        menu_sub_forced = 1;
        menu_sub_id = -3;
    }
    if (ds->id != id || menu_sub_id != id) {
        printf("dvdnav: a menu: its buttons' picture from stream %d (subtitles now %d, back after the menu)\n",
               id, menu_saved_id);
        ds->id = id;
        ds->sh = ctx->demuxer->s_streams[id];
        menu_sub_id = id;
        // its packets already read are kept (the demuxer took them from the
        // menu's start: wii_dvdnav_menu_sid)
    }
    // a still menu shows no more frames: its picture is taken here too
    if (ctx->sh_video)
        update_subtitles(ctx->sh_video, ctx->sh_video->pts, ds, 0);
}

/* A disc's menu without any sound after the film (user 09/12, "Si alza il
   vento": back in its still menu after 40 minutes, the player waited for
   the film's sound in a menu that has none: 4 MB of pictures piled up at
   every jump, one picture shown in 4 s, the buttons failed). Its sound is
   closed; the track stays chosen and opens again when its packets come */
/* "No sound came" means none taken for 2 s, not none waiting now: in a
   moving menu with its music (Shrek) the picture can be a second behind,
   1 MB of it waiting while the sound read so far was all played: the sound
   was closed and opened again, a gap in the music, the menu jerking */
static int nosound_pack_no = -1;   // the sound's packets taken when last seen
static unsigned nosound_last_ms;   // when one was last taken
static void wii_menu_no_sound(MPContext *ctx, int declared_none)
{
    if (!ctx->sh_audio || !ctx->d_audio || !ctx->d_video)
        return;
    if (ctx->d_audio->pack_no != nosound_pack_no) {
        nosound_pack_no = ctx->d_audio->pack_no;
        nosound_last_ms = GetTimerMS();
    }
    if (ctx->d_audio->first && !declared_none)
        return;
    if (!declared_none && !ctx->d_audio->eof &&
        (ctx->d_video->bytes < 1024 * 1024 || GetTimerMS() - nosound_last_ms < 2000))
        return;
    printf("dvdnav: a menu without sound: the sound closed (%s, track %d, %d KB of picture waiting, audio eof %d)\n",
           declared_none ? "the menu has no audio track" : "no sound came",
           ctx->d_audio->id, ctx->d_video->bytes / 1024, ctx->d_audio->eof);
    uninit_player(INITIALIZED_AO | INITIALIZED_ACODEC);
    ds_free_packs(ctx->d_audio);
    ctx->d_audio->sh = NULL; // set again by the demuxer when the track's packets come
    ctx->sh_audio = NULL;
    ctx->d_audio->eof = 0;
    ctx->delay = 0;
    ctx->time_frame = 0;
}

static void wii_menu_sub_leave(MPContext *ctx)
{
    demux_stream_t *ds = ctx->d_sub;
    if (!menu_sub_forced)
        return;
    menu_sub_forced = 0;
    wii_menu_spu_off();
    if (menu_sub_stream != ctx->stream || !ds)
        return;
    if (ds->id == menu_sub_id) { // nobody chose other subtitles meanwhile
        ds->id = menu_saved_id;
        ds->sh = menu_saved_sh;
        ds_free_packs(ds);
        if (vo_spudec)
            spudec_reset(vo_spudec);
        printf("dvdnav: out of the menu: subtitles back to %d\n", menu_saved_id);
    }
}

/* A DVD's scene: when it began (the picture's time), to tell "back" to the
   start of the scene from "back" to the scene before (user 08/12) */
static int wii_hitch_reset; // defined below (the log of the held pictures)
static volatile int wii_dvd_scene_request; // -1, +1 (wiiDVDScene)
static int scene_title = -1, scene_part = -1;
static double scene_start_pts;
static unsigned scene_checked;
// after a move by the bar: 1 the disc moved, the player not yet started again
// there; 2 started again, the scene's start is the first picture decoded
// (user 08/12, the log: "716.8 s into the scene" 3 s after a move, the old
// picture's time taken as the start: "back" would never reach the scene before)
static int scene_pending;
static unsigned scene_pending_ms;

static void wii_dvd_scene_tick(MPContext *ctx)
{
    int t, p;
    unsigned now = GetTimerMS();
    if (!ctx->stream || ctx->stream->type != STREAMTYPE_DVDNAV || !ctx->sh_video)
        return;
    if (scene_pending) {
        if (scene_pending == 1 && now - scene_pending_ms > 3000)
            scene_pending = 2; // no start again seen: the pictures from now
        if (scene_pending == 2 && ctx->sh_video->num_frames_decoded > 0) {
            scene_pending = 0;
            mp_dvdnav_title_part(ctx->stream, &scene_title, &scene_part);
            scene_start_pts = ctx->sh_video->pts;
        }
        return;
    }
    if (now - scene_checked < 250)
        return;
    scene_checked = now;
    mp_dvdnav_title_part(ctx->stream, &t, &p);
    if (t != scene_title || p != scene_part) {
        scene_title = t;
        scene_part = p;
        scene_start_pts = ctx->sh_video->pts;
    }
}

// as a seek: the disc moved by dvdnav, the player starts again from there
static void wii_dvd_scene(MPContext *ctx, int dir)
{
    double in_scene;
    if (!ctx->stream || ctx->stream->type != STREAMTYPE_DVDNAV || !ctx->demuxer)
        return;
    if (wiiInDVDMenu()) {
        printf("dvdnav: scene %+d: in a menu, nothing\n", dir);
        return;
    }
    in_scene = ctx->sh_video ? ctx->sh_video->pts - scene_start_pts : 0;
    // a press before the scene moved to has started (its first picture):
    // still its start, so a second "back" goes to the scene before (user
    // 09/12: pressed again quickly, the same scene started over)
    if (scene_pending || in_scene < 0)
        in_scene = 0;
    // a move not shown yet (pressed again quickly): the scene moved to is the
    // one being read, its time 0 (user 09/12: next pressed quickly stayed at
    // the same place, the time shown was still the old scene's)
    if (!mp_dvdnav_scene(ctx->stream, dir, in_scene,
                         scene_pending ? -1.0 : demuxer_get_current_time(ctx->demuxer)))
        return;
    demux_flush(ctx->demuxer); // what was read before the move
    demux_control(ctx->demuxer, DEMUXER_CTRL_RESYNC, NULL);
    if (ctx->sh_video)
        resync_video_stream(ctx->sh_video);
    if (ctx->sh_audio)
        resync_audio_stream(ctx->sh_audio);
    wii_hitch_reset = 1;
    wii_cellpts_reset();
    scene_pending_ms = GetTimerMS();
    scene_pending = 1; // its start: the first picture after the player starts again there
    if (ctx->sh_video) {
        if (vo_config_count)
            ctx->video_out->control(VOCTRL_RESET, NULL);
        ctx->num_buffered_frames = 0;
        ctx->delay = 0;
        ctx->time_frame = 0;
        update_subtitles(ctx->sh_video, ctx->sh_video->pts, ctx->d_sub, 1);
    }
    if (ctx->sh_audio)
        ctx->audio_out->reset();
}

static void mp_dvdnav_reset_stream(MPContext *ctx)
{
    extern int wii_dvdnav_seamless; // stream_dvdnav.c
    if (!wiiInDVDMenu())
        wii_menu_sub_leave(ctx); // before the film chooses its subtitles
    // the film going on into its next cell by itself: sound and picture go
    // on, their times follow (wii_cellpts.c; user 08/12: every cell change
    // threw the sound away, ~1.3 s off and chased for half a minute)
    int goes_on = wii_dvdnav_seamless && !wiiInDVDMenu() && ctx->sh_video;
    if (!goes_on)
        wii_cellpts_reset();
    if (!goes_on && scene_pending == 1)
        scene_pending = 2; // a scene moved to by the bar: its pictures from now
    if (ctx->sh_video && !goes_on) {
        // clear video pts
        ctx->d_video->pts       = 0.0f;
        ctx->sh_video->pts      = 0.0f;
        ctx->sh_video->i_pts    = 0.0f;
        ctx->sh_video->last_pts = 0.0f;
        ctx->sh_video->num_buffered_pts   = 0;
        ctx->sh_video->num_frames         = 0;
        ctx->sh_video->num_frames_decoded = 0;
        ctx->sh_video->timer = 0.0f;
        ctx->sh_video->stream_delay = 0.0f;
        ctx->sh_video->timer     = 0;
        ctx->demuxer->stream_pts = MP_NOPTS_VALUE;
    }

    if (ctx->sh_audio && !goes_on) {
        // free audio packets and reset
        ds_free_packs(ctx->d_audio);
        audio_delay -= ctx->sh_audio->stream_delay;
        ctx->delay   = -audio_delay;
        ctx->audio_out->reset();
        resync_audio_stream(ctx->sh_audio);
    }

    audio_delay = 0.0f;
    // the language of the audio in the settings, as dvd:// does when it opens:
    // with the disc's menu the film comes after, as a new title, and its first
    // track played (user 07/12: Spanish chosen, the film started in English)
    // once each time the film comes from a menu: a track chosen by hand
    // stays at the next change of scene
    static int lang_pending = 1;
    static stream_t *lang_stream;
    if (lang_stream != ctx->stream) {
        lang_stream = ctx->stream;
        lang_pending = 1;
    }
    if (wiiInDVDMenu()) {
        lang_pending = 1;
        // a menu that declares no sound: the film's closed at once, before
        // the player reads ahead looking for it (user 09/12: the scenes menu
        // stayed blue ~2 s, only its buttons drawn, while 4 MB were read)
        if (mp_dvdnav_audio_count(ctx->stream) == 0)
            wii_menu_no_sound(ctx, 1);
        // the menu's own sound: after a film heard in another language its
        // track may not be in the menu, and the picture waited for a sound
        // that never came (user 08/12: SpongeBob, episodes menu empty after
        // an episode in Spanish)
        int aid = mp_dvdnav_active_aid(ctx->stream);
        if (ctx->d_audio && aid >= 0 && aid != ctx->d_audio->id) {
            printf("dvdnav: a menu: its audio %d (now %d)\n", aid, ctx->d_audio->id);
            audio_id = aid;
            dvdnav_want_sid = -1;
            if (ctx->sh_audio) {
                dvdnav_want_aid = aid;
                dvdnav_film_ms = GetTimerMS();
                if (!dvdnav_film_ms)
                    dvdnav_film_ms = 1;
                dvdnav_synced = 1; // no jump in a menu
            } else
                ctx->d_audio->id = aid;
        }
    } else if (lang_pending && ctx->d_audio) {
        // the disc's own choice first (its menu of languages), else the
        // language of the settings
        int aid = mp_dvdnav_active_aid(ctx->stream);
        if (ctx->sh_video && !goes_on) {
            // the film after a menu starts as after a seek: the picture
            // read in the menu thrown away, the timing from zero (user 08/12,
            // "The Lion King": a menu without pictures after the Disney intro
            // left 4 MB of old picture and the timing 12.7 s off; the picture
            // waited ~1 s at every frame for minutes; a seek mended it)
            int kb = ctx->d_video ? ctx->d_video->bytes / 1024 : 0;
            if (ctx->d_video)
                ds_free_packs(ctx->d_video);
            printf("dvdnav: the film after a menu starts clean: %d KB of old picture dropped, timing %.2f -> 0\n",
                   kb, ctx->delay);
            ctx->num_buffered_frames = 0;
            ctx->delay = 0;
            ctx->time_frame = 0;
        }
        const char *from = "the disc";
        if (aid < 0 && audio_lang) {
            aid = mp_dvdnav_aid_from_lang(ctx->stream, audio_lang);
            from = "the settings";
        }
        printf("dvdnav: the film after a menu: audio %d from %s (playing before: %d)\n", aid, from, ctx->d_audio->id);
        if (aid >= 0)
            lang_pending = 0; // found (a scene without the languages yet: the next)
        dvdnav_want_aid = -1;
        dvdnav_want_sid = -1;
        if (aid >= 0) {
            // the film started from the menu: its sound and picture checked
            // in a moment (wii_dvdnav_film_tick)
            dvdnav_film_ms = GetTimerMS();
            if (!dvdnav_film_ms)
                dvdnav_film_ms = 1;
            dvdnav_synced = 0;
            // sound and picture start together, as a new file (user 08/12:
            // the sound came on the black screen, the picture late after):
            // no sound until the film's first picture is decoded
            if (ctx->sh_video && ctx->sh_audio) {
                wii_av_hold = 1;
                wii_av_hold_ms = GetTimerMS();
                wii_av_hold_frames = total_frame_cnt;
                printf("dvdnav: the film's sound waits for its first picture\n");
            }
        }
        if (aid >= 0 && aid != ctx->d_audio->id) {
            audio_id = aid;
            if (ctx->sh_audio)
                dvdnav_want_aid = aid; // the film's tracks are not read yet: in a moment
            else
                ctx->d_audio->id = aid; // taken when the film's audio appears
        }
        dvdnav_want_forced = 0;
        if (aid >= 0) {
            int sid = mp_dvdnav_active_sid(ctx->stream);
            if (sid >= 0)
                dvdnav_want_sid = sid;
            else if (!wiiSubsShow()) {
                // no subtitles: the disc's forced ones in the audio's
                // language, if it has a track of them (user 09/12)
                sid = mp_dvdnav_forced_sid(ctx->stream, aid);
                if (sid >= 0) {
                    dvdnav_want_sid = sid;
                    dvdnav_want_forced = 1;
                }
                printf("dvdnav: forced subtitles for audio %d: %d\n", aid, sid);
            }
        }
    }
    mpctx->sub_counts[SUB_SOURCE_DEMUX] = mp_dvdnav_number_of_subs(mpctx->stream);
    if (dvdsub_lang && dvdsub_id == dvdsub_lang_id) {
        dvdsub_lang_id = mp_dvdnav_sid_from_lang(ctx->stream, dvdsub_lang);
        if (dvdsub_lang_id != dvdsub_id) {
            dvdsub_id = dvdsub_lang_id;
            select_subtitle(ctx);
        }
    }
    // the subtitles chosen in the disc's menu (select_subtitle above would
    // follow the settings: off, and the disc's choice was lost, user 08/12)
    if (dvdsub_want_take(ctx))
        dvdnav_want_sid = -1;

    // clear all EOF related flags
    ctx->d_video->eof = ctx->d_audio->eof = ctx->stream->eof = 0;
}

/* A still: its last picture comes out of the decoder only when its packet is
 * given again (the decoder holds one picture back). Once it came out it is
 * shown again as it is: decoding the packet at every frame cost the Wii
 * ~20 ms, more than a frame of a 59.94 fps still, which then lasted more than
 * twice as long, the decoder complaining at every frame. */
static int nav_still_refed;  // the packet was given again for this frame
static int nav_still_ready;  // the still's picture is in nav_smpi

/**
 * @brief Restore last decoded DVDNAV (still frame).
 */
static mp_image_t *mp_dvdnav_restore_smpi(int *in_size,
                                          unsigned char **start,
                                          mp_image_t *decoded_frame)
{
    if (mpctx->stream->type != STREAMTYPE_DVDNAV)
        return decoded_frame;

    // a change occurred in dvdnav stream
    if (mp_dvdnav_cell_has_changed(mpctx->stream, 0)) {
        mp_dvdnav_read_wait(mpctx->stream, 1, 1);
        mp_dvdnav_context_free(mpctx);
        mp_dvdnav_reset_stream(mpctx);
        mp_dvdnav_read_wait(mpctx->stream, 0, 1);
        mp_dvdnav_cell_has_changed(mpctx->stream, 1);
    }

    nav_still_refed = 0;
    if (*in_size >= 0) {
        nav_still_ready = 0; // new pictures from the disc
        nav_still_on = 0;
    }
    if (*in_size < 0) {
        float len;

        if (!nav_still_on) { // the time shown goes on from here (wii_current_time)
            nav_still_t0 = demuxer_get_current_time(mpctx->demuxer);
            nav_still_p0 = mpctx->sh_video->pts;
            nav_still_on = 1;
        }

        // display still frame, if any
        if (mpctx->nav_smpi && (nav_still_ready || !mpctx->nav_buffer))
            decoded_frame = mpctx->nav_smpi;

        // increment video frame: continue playing after still frame
        len = demuxer_get_time_length(mpctx->demuxer);
        if (mpctx->sh_video->pts >= len &&
            mpctx->sh_video->pts > 0.0 && len > 0.0) {
            mp_dvdnav_skip_still(mpctx->stream);
            mp_dvdnav_skip_wait(mpctx->stream);
        }
        mpctx->sh_video->pts += 1 / mpctx->sh_video->fps;

        if (!decoded_frame && mpctx->nav_buffer) {
            nav_still_refed = 1;
            *start   = mpctx->nav_start;
            *in_size = mpctx->nav_in_size;
            if (mpctx->nav_start)
                memcpy(*start, mpctx->nav_buffer, mpctx->nav_in_size);
        }
    }

    return decoded_frame;
}

/**
 * @brief Save last decoded DVDNAV (still frame).
 */
static void mp_dvdnav_save_smpi(int in_size,
                                unsigned char *start,
                                mp_image_t *decoded_frame)
{
    if (mpctx->stream->type != STREAMTYPE_DVDNAV)
        return;

    free(mpctx->nav_buffer);
    mpctx->nav_buffer  = NULL;
    mpctx->nav_start   = NULL;
    mpctx->nav_in_size = -1;

    if (in_size > 0)
        mpctx->nav_buffer = malloc(in_size);
    if (mpctx->nav_buffer) {
        mpctx->nav_start   = start;
        mpctx->nav_in_size = in_size;
        memcpy(mpctx->nav_buffer, start, in_size);
    }

    if (decoded_frame && mpctx->nav_smpi != decoded_frame)
        mpctx->nav_smpi = mp_dvdnav_copy_mpi(mpctx->nav_smpi, decoded_frame);
    if (nav_still_refed && decoded_frame && mpctx->nav_smpi &&
        ((mp_image_t *)decoded_frame)->pict_type != FF_B_TYPE)
        nav_still_ready = 1;
}

#endif /* CONFIG_DVDNAV */
/*
// Compute the relative audio speed difference by taking A/V dsync into account.
static double compute_audio_drift(struct MPContext *mpctx, double vsync)
{
    // Least-squares linear regression, using relative real time for x, and
    // audio desync for y. Assume speed didn't change for the frames we're
    // looking at for simplicity. This also should actually use the realtime
    // (minus paused time) for x, but use vsync scheduling points instead.
    if (mpctx->sh_video->num_frames_decoded <= 10)
        return NAN;
    int num = mpctx->sh_video->num_frames_decoded - 1;
    double sum_x = 0, sum_y = 0, sum_xy = 0, sum_xx = 0;
    double x = 0;
    for (int n = 0; n < num; n++) {
        struct frame_info *frame = &mpctx->past_frames[n + 1];
      //  if (frame->num_vsyncs < 0)
        //    return NAN;
        double y = frame->av_diff;
        sum_x += x;
        sum_y += y;
        sum_xy += x * y;
        sum_xx += x * x;
        x -= frame->num_vsyncs * vsync;
    }
    return (sum_x * sum_y - num * sum_xy) / (sum_x * sum_x - num * sum_xx);
}

static void adjust_audio_resample_speed(struct MPContext *mpctx, double vsync)
{
    struct MPOpts *opts = mpctx->opts;

    // Try to smooth out audio timing drifts. This can happen if either
    // video isn't playing at expected speed, or audio is not playing at
    // the requested speed. Both are unavoidable.
    // The audio desync is made up of 2 parts: 1. drift due to rounding
    // errors and imperfect information, and 2. an offset, due to
    // unaligned audio/video start, or disruptive events halting audio
    // or video for a small time.
    // Instead of trying to be clever, just apply an awfully dumb drift
    // compensation with a constant factor, which does what we want. In
    // theory we could calculate the exact drift compensation needed,
    // but it likely would be wrong anyway, and we'd run into the same
    // issues again, except with more complex code.
    // 1 means drifts to positive, -1 means drifts to negative
    double max_drift = vsync / 2;
    double av_diff = mpctx->last_av_difference;
    int new = mpctx->display_sync_drift_dir;
    if (av_diff * -mpctx->display_sync_drift_dir >= 0)
        new = 0;
    if (fabs(av_diff) > max_drift)
        new = av_diff >= 0 ? 1 : -1;

    bool change = mpctx->display_sync_drift_dir != new;
    if (new || change) {
     //   if (change)
       //     MP_VERBOSE(mpctx, "Change display sync audio drift: %d\n", new);
        mpctx->display_sync_drift_dir = new;

        double max_correct = opts->sync_max_audio_change / 100;
        double audio_factor = 1 + max_correct * -mpctx->display_sync_drift_dir;

        if (new == 0) {
            // If we're resetting, actually try to be clever and pick a speed
            // which compensates the general drift we're getting.
            double drift = compute_audio_drift(mpctx, 1);
            if (isnormal(drift)) {
                // other = will be multiplied with audio_factor for final speed
                double other = mpctx->opts->playback_speed * mpctx->speed_factor_v;
                audio_factor = (mpctx->audio_speed - drift) / other;
             //   MP_VERBOSE(mpctx, "Compensation factor: %f\n", audio_factor);
            }
        }

       // audio_factor = MPCLAMP(audio_factor, 1 - max_correct, 1 + max_correct);
       // mpctx->speed_factor_a = audio_factor * mpctx->speed_factor_v;
		adjust_samplerate(mpctx->sh_audio, &ao_data);
    }
} */

static void adjust_sync_and_print_status(int between_frames, float timing_error)
{
    current_module = "av_sync";

    if (mpctx->sh_audio) {
        double a_pts, v_pts;
		
		//test pts auto, on a seek it should also reset to 0
		//default_max_pts_correction = 0;
	/*	if (debug_30fps && !dup_frames && mpctx->sh_video->fps > 28 && mpctx->sh_video->fps < 31) {
			if(pts_counter > 3600) { // ~2 minutes
				default_max_pts_correction = -1;
				pts_counter = 0;
			} else if(pts_counter > 180) { // ~6 secs
				default_max_pts_correction = 0;
			}
		} else
			default_max_pts_correction = -1; */
		
		//if (!dup_frames && mpctx->sh_video->fps > 28 && mpctx->sh_video->fps < 31 && halve_fps) {
		if (mpctx->sh_video->fps > 28 && mpctx->sh_video->fps < 31 && halve_fps) {
			//after checking if it's 30fps switch fps
				static vu16* const _vigReg = (vu16*)0xCC002030;
				if(*_vigReg == 0x120E || *_vigReg == 0x1107) {
					*_vigReg = 0x1001; //0x1001(30fps), 0x120E(480p60fps) 0x1107(480i60fps)
					halve_fps = false;
				}
		} // else if (mpctx->sh_video->fps !> 28 && mpctx->sh_video->fps !< 31 && !halve_fps && ) {
		/*	static vu16* const _vigReg = (vu16*)0xCC002030;
			*_vigReg = 0x120E;
		}*/

        if (autosync)
            /*
             * If autosync is enabled, the value for delay must be calculated
             * a bit differently.  It is set only to the difference between
             * the audio and video timers.  Any attempt to include the real
             * or corrected delay causes the pts_correction code below to
             * try to correct for the changes in delay which autosync is
             * trying to measure.  This keeps the two from competing, but still
             * allows the code to correct for PTS drift *only*.  (Using a delay
             * value here, even a "corrected" one, would be incompatible with
             * autosync mode.)
             */
            a_pts = written_audio_pts(mpctx->sh_audio, mpctx->d_audio) - mpctx->delay;
        else
            a_pts = playing_audio_pts(mpctx->sh_audio, mpctx->d_audio, mpctx->audio_out);

        v_pts = mpctx->sh_video->pts;

        {
            static int drop_message;
            double AV_delay = a_pts - audio_delay - v_pts;
            double x;
            // not a good idea to do A-V correction with with bogus values
            if (a_pts == MP_NOPTS_VALUE || v_pts == MP_NOPTS_VALUE)
                AV_delay = 0;
			//find_prob = AV_delay;
         //   if (AV_delay > 0.5 && drop_frame_cnt > 50 && drop_message == 0) {
          //      ++drop_message;
           //     mp_msg(MSGT_AVSYNC, MSGL_WARN, MSGTR_SystemTooSlow);
          //  }
      /*      if (AV_delay > 0.5 && correct_pts && mpctx->delay < -audio_delay - 30) {
			//Let's talk about this here, it solves an issue regarding broken files.
			//Take that in and also the fact that it stops video randomly in files with subtitles
			//oh this has to go. -nocorrect-pts is too buggy.
			
			mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
			cmd->id=MP_CMD_PAUSE;
			cmd->name=strdup("pause");
			mp_input_queue_cmd(cmd);
			
				// This case means that we are supposed to stop video for a long
				// time, even though audio is already ahead.
				// This happens e.g. when initial audio pts is 10000, video
				// starts at 0 but suddenly jumps to match audio.
				// This is common in ogg streams.
				// Only check for -correct-pts since this case does not cause
				// issues with -nocorrect-pts.
			//	mp_msg(MSGT_AVSYNC, MSGL_WARN, "Timing looks severely broken, resetting\n");
			//	AV_delay = 0;
			//	timing_error = 0;
			//	mpctx->delay = -audio_delay;
			}*/
            if (autosync)
                x = AV_delay * 0.1f;
            else
                /* Do not correct target time for the next frame if this frame
                 * was late not because of wrong target time but because the
                 * target time could not be met */
                x = (AV_delay + timing_error * playback_speed) * 0.1f;
            if (x < -max_pts_correction)
                x = -max_pts_correction;
            else if (x > max_pts_correction)
                x = max_pts_correction;
            if (default_max_pts_correction >= 0)
                max_pts_correction = default_max_pts_correction;
            else
                max_pts_correction = mpctx->sh_video->frametime * 0.10;  // +-10% of time
            if (!between_frames) {
                mpctx->delay += x;
                c_total      += x;
            }
			pts_counter++;
           // if (!quiet)
             //   print_status(a_pts - audio_delay, AV_delay, c_total);
		    //playback_speed = 1.006;

			//adjust_samplerate(mpctx->sh_audio, &ao_data);
			//adjust_audio_resample_speed(mpctx, 1);
        }
    } else {
        // No audio:

        if (!quiet)
            print_status(0, 0, 0);
    }
}

#ifdef GEKKO
#include <malloc.h>
static unsigned wii_nopic_ms;    // playing time with no picture yet (pauses excluded)
static unsigned wii_guard_last_ms, wii_mem_log_ms, wii_mem_probe_ms;
static int wii_mem_fail;         // probes of free memory failed in a row
#define WII_GUARD_BUF_FAILS  48     // frames in a row without memory for the picture (~2 s)
#define WII_GUARD_NOPIC_MS   15000  // no picture at all after this much playing time
#define WII_GUARD_NOPIC_WEB  30000  // ... from the network (slow start)
#define WII_GUARD_MEM_PROBE  (1024*1024) // free memory that must stay available

// free memory, for the log: malloc's free blocks, the arenas not taken yet,
// the largest block that can be had now
static void wii_log_memory(const char *when)
{
	struct mallinfo mi = mallinfo();
	unsigned a1 = (unsigned)((char*)SYS_GetArena1Hi()-(char*)SYS_GetArena1Lo());
	unsigned a2 = (unsigned)((char*)SYS_GetArena2Hi()-(char*)SYS_GetArena2Lo());
	int big = 0, mb;
	for (mb = 4; mb >= 1; mb /= 2) { // small sizes: the probe must not grow the heap much
		void *p = malloc(mb*1024*1024);
		if (p) { free(p); big = mb; break; }
	}
	// what can still be had is the free part of the heap plus the arenas it
	// grows into: "heap free 41 KB" alone looked like the end of the memory
	// with 13 MB still there (user's log 28/11)
	printf("wii: memory %s: heap free %u KB, arena1 %u KB, arena2 %u KB, largest block >= %d MB (about %u KB in all)\n",
		when, (unsigned)mi.fordblks/1024, a1/1024, a2/1024, big, ((unsigned)mi.fordblks + a1 + a2)/1024);
	// what waits in the demuxer's queues (MAX_PACK_BYTES, demuxer.h)
	if (mpctx && mpctx->demuxer && mpctx->demuxer->audio && mpctx->demuxer->video)
		printf("wii: memory %s: queued audio %d KB (%d packets), video %d KB (%d packets)\n", when,
			mpctx->demuxer->audio->bytes/1024, mpctx->demuxer->audio->packs,
			mpctx->demuxer->video->bytes/1024, mpctx->demuxer->video->packs);
}

// Picture held too long (user 08/12: SpongeBob, "Patricio" with a pause in
// the middle): a line in the log when two pictures are more than 1.5 frames
// apart, with what took the time; and the gaps in the sound (ao_gekko plays
// silence when it has nothing). At most one line a second; the totals go in
// the line every 15 s. Seeks and pauses don't count.
unsigned long long wii_audio_us;      // time in fill_audio_out_buffers
extern volatile int wii_ao_gaps;      // ao_gekko.c: silence played while playing
extern unsigned long long wii_audio_read_us; // demuxer.c: reading the disc for the sound
static int wii_hitch_reset = 1, wii_hitches, wii_hitch_gaps0;
static void wii_hitch_frame(void)
{
	static unsigned int last;
	static unsigned long long r0, a0, ar0;
	static double d0, o0;
	static unsigned last_line;
	unsigned int now = GetTimer();
	if (now == 0)
		now = 1;
	if (wii_hitch_reset || !mpctx->sh_video || wiiInDVDMenu()) {
		wii_hitch_reset = 0;
		last = 0;
	}
	if (last && mpctx->sh_video->fps > 1) {
		unsigned ms = (now - last) / 1000;
		unsigned frame = (unsigned)(1000.0 / mpctx->sh_video->fps);
		if (ms > frame + frame / 2 && ms < 3000) {
			wii_hitches++;
			unsigned t = GetTimerMS();
			if (t - last_line >= 1000) {
				last_line = t;
				printf("wii: picture held %u ms at %.1f s: reading %u ms, decoding %u ms, picture out %u ms, sound %u ms (reading the disc %u ms), sound gaps %d\n",
					ms, mpctx->sh_video->pts,
					(unsigned)((wii_read_us - r0) / 1000), (unsigned)((video_time_usage - d0) * 1000),
					(unsigned)((vout_time_usage - o0) * 1000), (unsigned)((wii_audio_us - a0) / 1000),
					(unsigned)((wii_audio_read_us - ar0) / 1000), wii_ao_gaps - wii_hitch_gaps0);
			}
		}
	}
	last = now;
	r0 = wii_read_us; a0 = wii_audio_us; ar0 = wii_audio_read_us; d0 = video_time_usage; o0 = vout_time_usage;
}

// The film started from the disc's menu (user 08/12: "sound and picture must
// start together, waiting"): the first picture is ready and the sound has
// not started yet; their times are put together before the sound starts:
// the sound before the picture is thrown away, the picture before the sound
// gets silence in front of the sound (as much as the sound buffer holds).
// Instead of the jump back of fix599, which came every time.
static void wii_dvdnav_align_start(void)
{
	sh_audio_t *sa = mpctx->sh_audio;
	demux_stream_t *da = mpctx->d_audio;
	double v, a;
	int dropped = 0;
	unsigned t0 = GetTimerMS();
	if (!sa || !da || !mpctx->sh_video || !mpctx->audio_out)
		return;
	v = mpctx->sh_video->pts;
	a = ds_get_next_pts(da);
	if (v == MP_NOPTS_VALUE || a == MP_NOPTS_VALUE) {
		printf("dvdnav: film start: times not known (picture %.2f, sound %.2f): as they come\n", v, a);
		return;
	}
	printf("dvdnav: film start: first picture %.2f s, first sound %.2f s\n", v, a);
	while (a != MP_NOPTS_VALUE && a < v - 0.02 && dropped < 1000 && GetTimerMS() - t0 < 2000) {
		unsigned char *p;
		if (ds_get_packet(da, &p) < 0)
			break;
		dropped++;
		a = ds_get_next_pts(da);
	}
	if (dropped) {
		sa->a_buffer_len = 0;
		sa->a_out_buffer_len = 0;
		resync_audio_stream(sa);
		mpctx->audio_out->reset();
		printf("dvdnav: film start: %d sound packets before the picture thrown away (%u ms), sound now at %.2f s\n",
			dropped, (unsigned)(GetTimerMS() - t0), a);
	}
	if (a != MP_NOPTS_VALUE && a > v + 0.02) {
		static unsigned char zero[4096];
		int bps = ao_data.bps > 0 ? ao_data.bps : 192000;
		int align = ao_data.channels * 2 > 0 ? ao_data.channels * 2 : 4;
		int want = (int)((a - v) * bps), done = 0;
		want -= want % align;
		while (done < want) {
			int space = mpctx->audio_out->get_space();
			int n = want - done;
			if (n > (int)sizeof(zero))
				n = sizeof(zero);
			if (n > space)
				n = space - space % align;
			if (n <= 0)
				break;
			n = mpctx->audio_out->play(zero, n, 0);
			if (n <= 0)
				break;
			done += n;
		}
		printf("dvdnav: film start: %.2f s of silence before the sound (%.2f s wanted)\n",
			(double)done / bps, a - v);
	}
}

static void wii_guard_reset(void)
{
	wii_vbuf_fail = 0;
	wii_vbuf_fail_mark = 0;
	wii_pictures = 0;
	wii_nopic_ms = 0;
	wii_guard_last_ms = 0;
	wii_mem_log_ms = 0;
	wii_mem_probe_ms = 0;
	wii_mem_fail = 0;
}

static void wii_guard_stop(int error, const char *why)
{
	mp_msg(MSGT_CPLAYER, MSGL_WARN, "wii: guard: %s, stopping\n", why);
	wii_log_memory("at the stop");
	wii_error = error;
	wii_error_w = mpctx->sh_video ? mpctx->sh_video->disp_w : 0;
	wii_error_h = mpctx->sh_video ? mpctx->sh_video->disp_h : 0;
	mpctx->eof = 1;
}

// called on every turn of the playing loop
static void wii_guard(void)
{
	unsigned now = GetTimerMS(), step;
	int paused = mpctx->osd_function == OSD_PAUSE;

	wii_dvdnav_film_tick(now); // the film after the disc's menu (user 08/12)
	{
		if (wiiInDVDMenu()) {
			extern void wii_vo_redraw_idle(void);
			wii_vo_redraw_idle(); // the pointer on a still picture (vo_gekko.c)
		}
	}

	if (wii_guard_last_ms == 0)
		wii_guard_last_ms = now;
	step = now - wii_guard_last_ms;
	wii_guard_last_ms = now;
	if (step > 1000)
		step = 1000; // a long stall (a seek, a dialog) is not playing time

	// 1. the decoder gets no memory for its pictures, frame after frame:
	// it will not recover (1280x720 H.264 High, 14 Nov). Damaged frames
	// give other errors and don't count
	if (mpctx->sh_video && wii_vbuf_fail - wii_vbuf_fail_mark >= WII_GUARD_BUF_FAILS) {
		wii_guard_stop(WII_ERROR_NOMEM, "the video decoder has no memory for its pictures");
		return;
	}

	// 2. a video with no picture at all after a while of playing (missing
	// or damaged first frames are skipped well before that)
	if (mpctx->sh_video && wii_pictures == 0 && !paused) {
		wii_nopic_ms += step;
		if (wii_nopic_ms > (unsigned)(wii_is_web(filename) ? WII_GUARD_NOPIC_WEB : WII_GUARD_NOPIC_MS)) {
			wii_guard_stop(WII_ERROR_TOO_SLOW, "no picture from the video decoder");
			return;
		}
	}

	// 3. free memory, once a second: 1 MB must still be available (two
	// failed probes in a row stop the file); the state goes into the log
	// every 15 s, to see how much is left with the videos that work
	if (wii_mem_log_ms == 0 || now - wii_mem_log_ms >= 15000) {
		wii_mem_log_ms = now ? now : 1;
		wii_log_memory("while playing");
		// sound and picture (user 01/12: Pluto TV out of step): the times
		// of both, to see if they go together
		if (mpctx->sh_audio && mpctx->sh_video && mpctx->audio_out) {
			double a = playing_audio_pts(mpctx->sh_audio, mpctx->d_audio, mpctx->audio_out);
			double v = mpctx->sh_video->pts;
			if (a != MP_NOPTS_VALUE && v != MP_NOPTS_VALUE)
				printf("wii: sound %.2f s, picture %.2f s (picture %+.2f s)\n", a, v, v - a);
			// the work of the last 15 s: decoding, and filters + subtitles +
			// copy to the screen (vout), in ms per frame; frames dropped
			{
				static int frames0, drops0;
				static double dec0, out0;
				int frames = total_frame_cnt - frames0, drops = drop_frame_cnt - drops0;
				if (frames > 0 && drops >= 0 && frames0 <= total_frame_cnt && dec0 <= video_time_usage) // not across two files or a reset of the counters (a seek)
					printf("wii: video: %d frames, %d dropped, decoding %.1f ms, picture out %.1f ms per frame\n",
						frames, drops, (video_time_usage - dec0) * 1000.0 / frames,
						(vout_time_usage - out0) * 1000.0 / frames);
				if (wii_hitches || wii_ao_gaps != wii_hitch_gaps0)
					printf("wii: picture held %d times, sound gaps %d (last 15 s)\n", wii_hitches, wii_ao_gaps - wii_hitch_gaps0);
				wii_hitches = 0; wii_hitch_gaps0 = wii_ao_gaps;
				frames0 = total_frame_cnt; drops0 = drop_frame_cnt;
				dec0 = video_time_usage; out0 = vout_time_usage;
			}
				{
					extern unsigned long long wii_subs_us;
					extern int wii_subs_calls, wii_subs_changes;
					if (wii_subs_calls > 0)
						printf("wii: subtitles: %d frames, libass %.1f ms per frame, %d changes\n",
							wii_subs_calls, wii_subs_us / 1000.0 / wii_subs_calls, wii_subs_changes);
					wii_subs_us = 0;
					wii_subs_calls = wii_subs_changes = 0;
				}
		}
	}
	if (wii_mem_probe_ms == 0 || now - wii_mem_probe_ms >= 1000) {
		void *p = malloc(WII_GUARD_MEM_PROBE);
		wii_mem_probe_ms = now ? now : 1;
		if (p) {
			free(p);
			wii_mem_fail = 0;
		} else if (++wii_mem_fail >= 2) {
			wii_guard_stop(WII_ERROR_NOMEM, "less than 1 MB of free memory");
			return;
		}
	}
}
#endif

static int fill_audio_out_buffers(void)
{
    unsigned int t;
    double tt;
    int playsize;
    int playflags = 0;
    int audio_eof = 0;
    int bytes_to_write;
    int format_change = 0;
    int timeout = 0;
    sh_audio_t *const sh_audio = mpctx->sh_audio;

    current_module = "play_audio";

    while (1) {
        int sleep_time;
        // all the current uses of ao_data.pts seem to be in aos that handle
        // sync completely wrong; there should be no need to use ao_data.pts
        // in get_space()
        ao_data.pts    = ((mpctx->sh_video ? mpctx->sh_video->timer : 0) + mpctx->delay) * 90000.0;
        bytes_to_write = mpctx->audio_out->get_space();
        if (mpctx->sh_video || bytes_to_write >= ao_data.outburst)
            break;
        if (timeout++ > 10) {
            mp_msg(MSGT_CPLAYER, MSGL_WARN, MSGTR_AudioDeviceStuck);
            break;
        }

        // handle audio-only case:
        // this is where mplayer sleeps during audio-only playback
        // to avoid 100% CPU use
#ifdef GEKKO
	usec_sleep(5000);
#else
        sleep_time = (ao_data.outburst - bytes_to_write) * 1000 / ao_data.bps;
        if (sleep_time < 10)
            sleep_time = 10;                  // limit to 100 wakeups per second
        usec_sleep(sleep_time * 1000);
#endif
    }

    while (bytes_to_write) {
        int res;
        playsize = bytes_to_write;
        if (playsize > MAX_OUTBURST)
            playsize = MAX_OUTBURST;
        bytes_to_write -= playsize;

        // Fill buffer if needed:
        current_module = "decode_audio";
        t = GetTimer();
        if (!format_change) {
            res = mp_decode_audio(sh_audio, playsize);
            format_change = res == -2;
        }
#ifdef GEKKO
        // out of memory in the audio decoder or filters (fix296): stop the
        // file and tell the user, as for a video too heavy
        if (wii_nomem) {
            mp_msg(MSGT_CPLAYER, MSGL_WARN, "out of memory in the audio chain, stopping\n");
            wii_error = WII_ERROR_NOMEM;
            wii_error_w = mpctx->sh_video ? mpctx->sh_video->disp_w : 0;
            wii_error_h = mpctx->sh_video ? mpctx->sh_video->disp_h : 0;
            mpctx->eof = 1;
            return 1;
        }
#endif
        if (!format_change && res < 0) // EOF or error
            if (mpctx->d_audio->eof) {
                audio_eof = 1;
                if (sh_audio->a_out_buffer_len == 0)
                    return 0;
            }
        t  = GetTimer() - t;
        tt = t * 0.000001f;
        audio_time_usage += tt;
        if (playsize > sh_audio->a_out_buffer_len) {
            playsize = sh_audio->a_out_buffer_len;
            if (audio_eof || format_change)
                playflags |= AOPLAY_FINAL_CHUNK;
        }
        if (!playsize)
            break;

        // play audio:
        current_module = "play_audio";

        // Is this pts value actually useful for the aos that access it?
        // They're obviously badly broken in the way they handle av sync;
        // would not having access to this make them more broken?
        ao_data.pts = ((mpctx->sh_video ? mpctx->sh_video->timer : 0) + mpctx->delay) * 90000.0;
        playsize    = mpctx->audio_out->play(sh_audio->a_out_buffer, playsize, playflags);

        if (playsize > 0) {
            sh_audio->a_out_buffer_len -= playsize;
            memmove(sh_audio->a_out_buffer, &sh_audio->a_out_buffer[playsize],
                    sh_audio->a_out_buffer_len);
            mpctx->delay += playback_speed * playsize / (double)ao_data.bps;
        } else if ((format_change || audio_eof) && mpctx->audio_out->get_delay() < .04) {
            // Sanity check to avoid hanging in case current ao doesn't output
            // partial chunks and doesn't check for AOPLAY_FINAL_CHUNK
            mp_msg(MSGT_CPLAYER, MSGL_WARN, MSGTR_AudioOutputTruncated);
            sh_audio->a_out_buffer_len = 0;
        }
    }
    if (format_change) {
        uninit_player(INITIALIZED_AO);
        reinit_audio_chain();
    }
    return 1;
}

#ifndef GEKKO
static void handle_udp_master(double time)
{
#ifdef CONFIG_NETWORKING
    if (udp_master) {
        char current_time[256];
        snprintf(current_time, sizeof(current_time), "%f", time);
        send_udp(udp_ip, udp_port, current_time);
    }
#endif /* CONFIG_NETWORKING */
}
#endif

static int sleep_until_update(float *time_frame, float *aq_sleep_time)
{
    int frame_time_remaining = 0;
    current_module = "calc_sleep_time";
#ifndef GEKKO
#ifdef CONFIG_NETWORKING
    if (udp_slave) {
        int udp_master_exited = udp_slave_sync(mpctx);
        if (udp_master_exited > 0) {
            mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_MasterQuit);
            exit_player(EXIT_QUIT);
        } else if (udp_master_exited == 0)
            return 0;
    }
#endif /* CONFIG_NETWORKING */
#endif

    *time_frame -= GetRelativeTime() * 0.000001F; // reset timer

    // a DVD still with no sound left, queued or to come: the picture keeps
    // the clock's time, as without sound. Timed by the sound that never came,
    // every frame waited 50 ms (Shrek's 15 s warning: 29 s)
    int sound_timing = mpctx->sh_audio && !mpctx->d_audio->eof;
    if (sound_timing && nav_still_on && !mpctx->d_audio->first &&
        mpctx->audio_out->get_delay() < 0.02)
        sound_timing = 0;

    if (sound_timing) {
        float delay = mpctx->audio_out->get_delay();
        mp_dbg(MSGT_AVSYNC, MSGL_DBG2, "delay=%f\n", delay);

        if (autosync) {
            /*
             * Adjust this raw delay value by calculating the expected
             * delay for this frame and generating a new value which is
             * weighted between the two.  The higher autosync is, the
             * closer to the delay value gets to that which "-nosound"
             * would have used, and the longer it will take for A/V
             * sync to settle at the right value (but it eventually will.)
             * This settling time is very short for values below 100.
             */
            float predicted  = mpctx->delay / playback_speed + *time_frame;
            float difference = delay - predicted;
            delay = predicted + difference / (float)autosync;
        }

        *time_frame = delay - mpctx->delay / playback_speed;

        // delay = amount of audio buffered in soundcard/driver
        if (delay > 0.25)
            delay = 0.25;
        else if (delay < 0.10)
            delay = 0.10;
        if (*time_frame > delay * 0.6) {
            // sleep time too big - may cause audio drops (buffer underrun)
            frame_time_remaining = 1;
            *time_frame = delay * 0.5;
        }
		//*time_frame = 0;
    } else {
        // If we're lagging more than 200 ms behind the right playback rate,
        // don't try to "catch up".
        // If benchmark is set always output frames as fast as possible
        // without sleeping.
        if (*time_frame < -0.2 || mpctx->demuxer->file_format == 35) // thp vid  // benchmark )
            *time_frame = 0;
    }

    *aq_sleep_time += *time_frame;

    //============================== SLEEP: ===================================

    // flag 256 means: libvo driver does its timing (dvb card)
    if (*time_frame > 0.001 && !(vo_flags & 256))
        *time_frame = timing_sleep(*time_frame);

#ifdef GEKKO
  //  else usleep(1); // to help LWP threads
#else
    handle_udp_master(mpctx->sh_video->pts);
#endif

    return frame_time_remaining;
}

int reinit_video_chain(void)
{
    sh_video_t *const sh_video = mpctx->sh_video;
    double ar = -1.0;
    //================== Init VIDEO (codec & libvo) ==========================
    if (!fixed_vo || !(initialized_flags & INITIALIZED_VO)) {
        current_module = "preinit_libvo";

        //shouldn't we set dvideo->id=-2 when we fail?
        vo_config_count = 0;
        //if((mpctx->video_out->preinit(vo_subdevice))!=0){
        if (!(mpctx->video_out = init_best_video_out(video_driver_list))) {
            mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_ErrorInitializingVODevice);
            goto err_out;
        }
        initialized_flags |= INITIALIZED_VO;
    }

    if (stream_control(mpctx->demuxer->stream, STREAM_CTRL_GET_ASPECT_RATIO, &ar) != STREAM_UNSUPPORTED)
        mpctx->sh_video->stream_aspect = ar;
    current_module = "init_video_filters";
    {
        char *vf_arg[] = { "_oldargs_", (char *)mpctx->video_out, NULL };
        sh_video->vfilter = vf_open_filter(NULL, "vo", vf_arg);
    }
#ifdef CONFIG_MENU
    if (use_menu) {
        char *vf_arg[] = { "_oldargs_", menu_root, NULL };
        vf_menu = vf_open_plugin(libmenu_vfs, sh_video->vfilter, "menu", vf_arg);
        if (!vf_menu) {
            mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_CantOpenLibmenuFilterWithThisRootMenu, menu_root);
            use_menu = 0;
        }
    }
    if (vf_menu)
        sh_video->vfilter = vf_menu;
#endif

#ifdef CONFIG_ASS
#ifdef GEKKO
	if(mpctx->global_sub_size>0) {
#endif
    if (ass_enabled) {
        int i;
        int insert = 1;
        if (vf_settings)
            for (i = 0; vf_settings[i].name; ++i)
                if (strcmp(vf_settings[i].name, "ass") == 0) {
                    insert = 0;
                    break;
                }
        if (insert) {
            char *vf_arg[] = { "auto", "1", NULL };
            vf_instance_t *vf_ass = vf_open_filter(sh_video->vfilter, "ass", vf_arg);
            if (vf_ass)
                sh_video->vfilter = vf_ass;
            else
            	mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_ASSCannotAddVideoFilter);
        }
    }
#ifdef GEKKO
	}
#endif
#endif

    sh_video->vfilter = append_filters(sh_video->vfilter);
    eosd_init(sh_video->vfilter);

/*#ifdef GEKKO
if (sh_video->disp_w > 1024)
{
	codecs_t *c = find_video_codec(sh_video->format, sh_video->bih ? ((unsigned int *)&sh_video->bih->biCompression) : NULL, sh_video->codec, 0);
	
	if (strncmp(c->name, "ffmpeg", 6) == 0 || strncmp(c->name, "ffodivx", 7) == 0)
	{
		m_config_set_option(mconfig, "lavdopts", "fast=0:lowres=1:skipframe=default:skiploopfilter=default");
		//force_frame_dropping = 1;
	}
	else
	{
		m_config_set_option(mconfig, "lavdopts", "fast=1:lowres=0:skipframe=nonref:skiploopfilter=all");
		//force_frame_dropping = 0;
	}
}
else
{
	// set back to default
	m_config_set_option(mconfig, "lavdopts", "fast=0:lowres=0:skipframe=default:skiploopfilter=default");
	//force_frame_dropping = -1;
}
#endif*/


#ifdef CONFIG_ASS
    if (ass_enabled)
        eosd_ass_init(ass_library);
#endif

    current_module = "init_video_codec";

    mp_msg(MSGT_CPLAYER, MSGL_INFO, "==========================================================================\n");
    init_best_video_codec(sh_video, video_codec_list, video_fm_list);
    mp_msg(MSGT_CPLAYER, MSGL_INFO, "==========================================================================\n");

    if (!sh_video->initialized) {
#ifdef GEKKO
        wii_vcodec_fail_fourcc = sh_video->format ? sh_video->format : 1;
        wii_error_w = sh_video->disp_w;
        wii_error_h = sh_video->disp_h;
#endif
        if (!fixed_vo)
            uninit_player(INITIALIZED_VO);
        goto err_out;
    }

    initialized_flags |= INITIALIZED_VCODEC;

    if (sh_video->codec)
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_VIDEO_CODEC=%s\n", sh_video->codec->name);

    sh_video->last_pts = MP_NOPTS_VALUE;
    sh_video->num_buffered_pts = 0;
    sh_video->next_frame_time  = 0;

    if (auto_quality > 0) {
        // Auto quality option enabled
        output_quality = get_video_quality_max(sh_video);
        if (auto_quality > output_quality)
            auto_quality = output_quality;
        else
            output_quality = auto_quality;
        mp_msg(MSGT_CPLAYER, MSGL_V, "AutoQ: setting quality to %d.\n", output_quality);
        set_video_quality(sh_video, output_quality);
    }

    // ========== Init display (sh_video->disp_w*sh_video->disp_h/out_fmt) ============

    current_module = "init_vo";

    return 1;

err_out:
    mpctx->sh_video = mpctx->d_video->sh = NULL;
    return 0;
}

//int use_nocorrect;

extern double wii_frame_wait; // vo_gekko.c
static double update_video(int *blit_frame)
{
    sh_video_t *const sh_video = mpctx->sh_video;
    //--------------------  Decode a frame: -----------------------
    double frame_time;
    *blit_frame = 0; // Don't blit if we hit EOF
	//Sigh, with correct-pts video will randomly halt and desync for some time,
	//without correct-pts subtitles and the time counter will jitter on some videos.
	//My solution is to use correct-pts but enable the code below.
	//This fixes the jitters and I get no more video freezes.
	//PROBLEM: Variable FPS plays at 60fps, need exception.
    //if (correct_pts && use_nocorrect > 0) {
	//if (!correct_pts && use_nocorrect < 1) {
    if (!correct_pts || sh_video->fps < 59.0f) {
        unsigned char *start = NULL;
        void *decoded_frame  = NULL;
        int drop_frame       = 0;
        int in_size;
        int full_frame;
//find_prob = 0; // = no fps drops, when using subs
        do {
        	int flush;
        	current_module = "video_read_frame";
            frame_time     = sh_video->next_frame_time;
            wii_frame_wait = frame_time; // vo_gekko.c: a slow video draws the screen in the wait
            {
                extern unsigned long long wii_read_us; // the DVD menus' timing (wii_guard)
                unsigned int t0 = GetTimer();
                in_size = video_read_frame(sh_video, &sh_video->next_frame_time,
                                           &start, force_fps);
                wii_read_us += (unsigned int)(GetTimer() - t0);
            }
#ifdef CONFIG_DVDNAV
            // wait, still frame or EOF
            if (mpctx->stream->type == STREAMTYPE_DVDNAV && in_size < 0) {
                if (mp_dvdnav_is_eof(mpctx->stream))
                    return -1;
                if (mpctx->d_video)
                    mpctx->d_video->eof = 0;
                if (mpctx->d_audio)
                    mpctx->d_audio->eof = 0;
                mpctx->stream->eof = 0;
            }
#endif
            flush = in_size < 0 && mpctx->d_video->eof;
			if (flush) {
				start = NULL;
				in_size = 0;
			}
			if (mpctx->stream->type != STREAMTYPE_DVDNAV && in_size < 0)
                return -1;
            if (in_size > max_framesize)
                max_framesize = in_size;  // stats
            drop_frame     = check_framedrop(frame_time);
            current_module = "decode_video";
#ifdef CONFIG_DVDNAV
            full_frame    = 1;
            decoded_frame = mp_dvdnav_restore_smpi(&in_size, &start, decoded_frame);
            // still frame has been reached, no need to decode
			if ((in_size > 0 || flush) && !decoded_frame)
#endif
            decoded_frame = decode_video(sh_video, start, in_size, drop_frame,
                                         sh_video->pts, &full_frame);

			if (flush && !decoded_frame)
				return -1;
			
			if (full_frame) {
                sh_video->timer += frame_time;
                
                if (mpctx->sh_audio)
                    mpctx->delay -= frame_time;
                // video_read_frame can change fps (e.g. for ASF video)
                vo_fps = sh_video->fps;
                update_subtitles(sh_video, sh_video->pts, mpctx->d_sub, 0);
                update_teletext(sh_video, mpctx->demuxer, 0);
                update_osd_msg();
            }
#ifdef CONFIG_DVDNAV
            // save back last still frame for future display
            mp_dvdnav_save_smpi(in_size, start, decoded_frame);
#endif
        } while (!full_frame);

        current_module = "filter_video";
        *blit_frame    = (decoded_frame && filter_video(sh_video, decoded_frame,
                                                        sh_video->pts));
    } else {
		//find_prob = 1;
        wii_frame_wait = 0; // (60 fps and more: never slow)
        int res = generate_video_frame(sh_video, mpctx->d_video);
        if (!res)
            return -1;
        ((vf_instance_t *)sh_video->vfilter)->control(sh_video->vfilter,
                                                      VFCTRL_GET_PTS, &sh_video->pts);
        if (sh_video->pts == MP_NOPTS_VALUE) {
        	mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_PtsAfterFiltersMissing);
            sh_video->pts = sh_video->last_pts;
        }
        if (sh_video->last_pts == MP_NOPTS_VALUE)
            sh_video->last_pts = sh_video->pts;
        else if (sh_video->last_pts > sh_video->pts) {
            // make a guess whether this is some kind of discontinuity
            // we should jump along with or some wrong timestamps we
            // should replace instead
            if (sh_video->pts < sh_video->last_pts - 20 * sh_video->frametime)
                sh_video->last_pts = sh_video->pts;
            else
                sh_video->pts = sh_video->last_pts + sh_video->frametime;
            mp_msg(MSGT_CPLAYER, MSGL_V, "pts value < previous\n");
        }
        frame_time = sh_video->pts - sh_video->last_pts;
        if (!frame_time)
            frame_time = sh_video->frametime;
        sh_video->last_pts = sh_video->pts;
        sh_video->timer   += frame_time;
        if (mpctx->sh_audio)
            mpctx->delay -= frame_time;
        *blit_frame = res > 0;
    }
    return frame_time;
}

static void pause_loop(void)
{
#ifdef GEKKO
  SetLastDVDMotorTime();
  mp_cmd_t* cmd=NULL;
  unsigned int pause_start = GetTimerMS();

  if (mpctx->audio_out && mpctx->sh_audio)
    mpctx->audio_out->pause(); // pause audio, keep data if possible

  if (mpctx->video_out && mpctx->sh_video && vo_config_count)
    mpctx->video_out->control(VOCTRL_PAUSE, NULL);

  extern volatile const char *wii_player_where; // player.cpp (fix551)
  while ( (wii_player_where = "pause: looking at the keys", cmd = mp_input_get_cmd(20, 1, 1)) == NULL || cmd->pausing == 4)
  {
    if (cmd)
    {
      cmd = mp_input_get_cmd(0,1,0);
      run_command(mpctx, cmd);
      mp_cmd_free(cmd);
      continue;
    }
    if (mpctx->sh_video && mpctx->video_out && vo_config_count)
      mpctx->video_out->check_events();

    if(!mpctx->sh_video || !mpctx->video_out)
    {
      usec_sleep(20000);
    }
    else
    {
      DrawMPlayer();
     // DrawMPlayer(); // Output 60FPS on pause.
      usec_sleep(100);
    }
    if(wii_test_hang == 2) // test build ("video-bloccato-sempre"): stuck while paused too
    {
      printf("[TEST] MPlayer hangs in the pause (no frames)\n");
      while(wii_test_hang)
        usleep(100000);
    }

    if(controlledbygui == 2) // mplayer shutdown requested!
      break;
  }  //end while
  
  if (cmd && cmd->id == MP_CMD_QUIT)  // exit or home button pressed, go to GUI now
  {
		cmd = mp_input_get_cmd(0,1,0); //execute the command
		run_command(mpctx, cmd);
		mp_cmd_free(cmd);
		if(wii_mplayer_draws()) // music: the GUI draws (fix284)
			DrawMPlayer(); //copy screen
		pause_gui=0; 
		PauseAndGotoGUI();
  }

  mpctx->osd_function=OSD_PLAY;

  if(controlledbygui != 2 && cmd && cmd->id != MP_CMD_QUIT)
  {
	  if((strncmp(filename, "dvd:", 4) == 0 || strncmp(filename, "dvdnav:", 7) == 0) && !dvd_device)
	    StartDVDMotor();
	  else if(strncmp(filename, "usb", 3) == 0 || (dvd_device && strncmp(dvd_device, "usb", 3) == 0))
		WakeupUSB();
  }

  if (cmd && cmd->id == MP_CMD_PAUSE)
  { //unpause
    cmd = mp_input_get_cmd(0,1,0);
    if(cmd) mp_cmd_free(cmd);
    wii_resume_network(GetTimerMS() - pause_start);
  }
  else
  {
	  if (mpctx->audio_out && mpctx->sh_audio) mpctx->audio_out->reset();	// reset audio  (seek or exit)
  }

  if (mpctx->audio_out && mpctx->sh_audio)
    mpctx->audio_out->resume(); // resume audio

  if (mpctx->video_out && mpctx->sh_video && vo_config_count)
    mpctx->video_out->control(VOCTRL_RESUME, NULL); // resume video

  (void)GetRelativeTime(); // ignore time that passed during pause
#else
    mp_cmd_t *cmd;
#ifdef CONFIG_STREAM_CACHE
    int old_cache_fill = stream_cache_size > 0 ? cache_fill_status(mpctx->stream) : 0;
#endif
    if (!quiet) {
        if (term_osd && !mpctx->sh_video) {
            set_osd_msg(OSD_MSG_PAUSE, 1, 0, MSGTR_Paused);
            update_osd_msg();
        } else
            mp_msg(MSGT_CPLAYER, MSGL_STATUS, "\n"MSGTR_Paused "\r");
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_PAUSED\n");
    }
#ifdef CONFIG_GUI
    if (use_gui)
        gui(GUI_SET_STATE, (void *)GUI_PAUSE);
#endif
    if (mpctx->video_out && mpctx->sh_video && vo_config_count)
        mpctx->video_out->control(VOCTRL_PAUSE, NULL);

    if (mpctx->audio_out && mpctx->sh_audio)
        mpctx->audio_out->pause();  // pause audio, keep data if possible

    while ((cmd = mp_input_get_cmd(20, 1, 1)) == NULL || cmd->pausing == 4) {
        if (cmd) {
            cmd = mp_input_get_cmd(0, 1, 0);
            run_command(mpctx, cmd);
            mp_cmd_free(cmd);
            continue;
        }
        if (mpctx->sh_video && mpctx->video_out && vo_config_count)
            mpctx->video_out->check_events();
#ifdef CONFIG_GUI
        if (use_gui) {
            gui(GUI_HANDLE_EVENTS, 0);
            gui(GUI_REDRAW, 0);
            if (guiInfo.Playing != GUI_PAUSE || (rel_seek_secs || abs_seek_pos))
                break;
        }
#endif
#ifdef CONFIG_MENU
        if (vf_menu)
            vf_menu_pause_update(vf_menu);
#endif
#ifdef CONFIG_STREAM_CACHE
        if (!quiet && stream_cache_size > 0) {
            int new_cache_fill = cache_fill_status(mpctx->stream);
            if (new_cache_fill != old_cache_fill) {
                if (term_osd && !mpctx->sh_video) {
                    set_osd_msg(OSD_MSG_PAUSE, 1, 0, MSGTR_Paused " %d%%",
                                new_cache_fill);
                    update_osd_msg();
                } else
                    mp_msg(MSGT_CPLAYER, MSGL_STATUS, MSGTR_Paused " %d%%\r",
                           new_cache_fill);
                old_cache_fill = new_cache_fill;
            }
        }
#endif
        if (mpctx->sh_video)
            handle_udp_master(mpctx->sh_video->pts);
        usec_sleep(20000);
    }
    if (cmd && cmd->id == MP_CMD_PAUSE) {
        cmd = mp_input_get_cmd(0, 1, 0);
        mp_cmd_free(cmd);
    }
    mpctx->osd_function = OSD_PLAY;
    if (mpctx->audio_out && mpctx->sh_audio) {
        if (mpctx->eof) // do not play remaining audio if we e.g.  switch to the next file
            mpctx->audio_out->reset();
        else
            mpctx->audio_out->resume();  // resume audio
    }
    if (mpctx->video_out && mpctx->sh_video && vo_config_count)
        mpctx->video_out->control(VOCTRL_RESUME, NULL);  // resume video
    (void)GetRelativeTime(); // ignore time that passed during pause
#ifdef CONFIG_GUI
    if (use_gui) {
        if (guiInfo.Playing == GUI_STOP)
            mpctx->eof = 1;
        else
            gui(GUI_SET_STATE, (void *)GUI_PLAY);
    }
#endif
#endif
}

static void edl_loadfile(void)
{
    if (edl_filename) {
        if (edl_records) {
            free_edl(edl_records);
            edl_needs_reset = 1;
        }
        next_edl_record = edl_records = edl_parse_file();
    }
}

// Execute EDL command for the current position if one exists
static void edl_update(MPContext *mpctx)
{
    double pts;
    if (!edl_records)
        return;

    if (!mpctx->sh_video) {
        mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_EdlNOsh_video);
        free_edl(edl_records);
        next_edl_record = NULL;
        edl_records     = NULL;
        return;
    }

    pts = mpctx->sh_video->pts;
    // This indicates that we need to reset next EDL record according
    // to new PTS due to seek or other condition
    if (edl_needs_reset) {
        edl_needs_reset  = 0;
        mpctx->edl_muted = 0;
        next_edl_record  = edl_records;

        // Find next record, also skip immediately if we are already
        // inside any record
        while (next_edl_record) {
            if (next_edl_record->start_sec > pts)
                break;
            if (next_edl_record->stop_sec >= pts) {
                if (edl_backward) {
                    mpctx->osd_function = OSD_REW;
                    edl_decision  = 1;
                    abs_seek_pos  = 0;
                    rel_seek_secs = -(pts -
                                      next_edl_record->start_sec +
                                      edl_backward_delay);
                    mp_msg(MSGT_CPLAYER, MSGL_DBG4, "EDL_SKIP: pts [%f], "
                                                    "offset [%f], start [%f], stop [%f], length [%f]\n",
                           pts, rel_seek_secs,
                           next_edl_record->start_sec, next_edl_record->stop_sec,
                           next_edl_record->length_sec);
                    return;
                }
                break;
            }

            if (next_edl_record->action == EDL_MUTE)
                mpctx->edl_muted = !mpctx->edl_muted;

            next_edl_record = next_edl_record->next;
        }
        if ((mpctx->user_muted | mpctx->edl_muted) != mpctx->mixer.muted)
            mixer_mute(&mpctx->mixer);
    }

    if (next_edl_record &&
        pts >= next_edl_record->start_sec) {
        if (next_edl_record->action == EDL_SKIP) {
            mpctx->osd_function = OSD_FFW;
            edl_decision  = 1;
            abs_seek_pos  = 0;
            rel_seek_secs = next_edl_record->stop_sec - pts;
            mp_msg(MSGT_CPLAYER, MSGL_DBG4, "EDL_SKIP: pts [%f], offset [%f], "
                                            "start [%f], stop [%f], length [%f]\n",
                   pts, rel_seek_secs,
                   next_edl_record->start_sec, next_edl_record->stop_sec,
                   next_edl_record->length_sec);
        } else if (next_edl_record->action == EDL_MUTE) {
            mpctx->edl_muted = !mpctx->edl_muted;
            if ((mpctx->user_muted | mpctx->edl_muted) != mpctx->mixer.muted)
                mixer_mute(&mpctx->mixer);
            mp_msg(MSGT_CPLAYER, MSGL_DBG4, "EDL_MUTE: [%f]\n",
                   next_edl_record->start_sec);
        }
        next_edl_record = next_edl_record->next;
    }
}

// style & SEEK_ABSOLUTE == 0 means seek relative to current position, == 1 means absolute
// style & SEEK_FACTOR   == 0 means amount in seconds, == 2 means fraction of file length
// return -1 if seek failed (non-seekable stream?), 0 otherwise
static int seek(MPContext *mpctx, double amount, int style)
{
    current_module = "seek";
#ifdef GEKKO
    wii_hitch_reset = 1;
    wii_cellpts_reset(); // times as the disc gives them after a seek
    mp_msg(MSGT_CPLAYER, MSGL_INFO, "wii: seek %.1f style %d (at %.1f of %.1f s)\n", amount, style,
        mpctx->demuxer ? demuxer_get_current_time(mpctx->demuxer) : -1.0,
        mpctx->demuxer ? demuxer_get_time_length(mpctx->demuxer) : -1.0);
#endif
    if (demux_seek(mpctx->demuxer, amount, audio_delay, style) == 0)
        return -1;

    mpctx->startup_decode_retry = DEFAULT_STARTUP_DECODE_RETRY;
    if (mpctx->sh_video) {
        current_module = "seek_video_reset";
        if (vo_config_count)
            mpctx->video_out->control(VOCTRL_RESET, NULL);
        mpctx->num_buffered_frames = 0;
        mpctx->delay           = 0;
        mpctx->time_frame      = 0;
        // Not all demuxers set d_video->pts during seek, so this value
        // (which is used by at least vobsub and edl code below) may
        // be completely wrong (probably 0).
        mpctx->sh_video->pts = mpctx->d_video->pts;
        update_subtitles(mpctx->sh_video, mpctx->sh_video->pts, mpctx->d_sub, 1);
        update_teletext(mpctx->sh_video, mpctx->demuxer, 1);
    }

    if (mpctx->sh_audio) {
        current_module = "seek_audio_reset";
        mpctx->audio_out->reset(); // stop audio, throwing away buffered data
        if (!mpctx->sh_video)
            update_subtitles(NULL, mpctx->sh_audio->pts, mpctx->d_sub, 1);
    }

    if (vo_vobsub && mpctx->sh_video) {
        current_module = "seek_vobsub_reset";
        vobsub_seek(vo_vobsub, mpctx->sh_video->pts);
    }

#ifdef CONFIG_ASS
    if (ass_enabled && mpctx->d_sub->sh && ((sh_sub_t *)mpctx->d_sub->sh)->ass_track)
        ass_flush_events(((sh_sub_t *)mpctx->d_sub->sh)->ass_track);
#endif

    if (edl_records) {
        edl_needs_reset = 1;
        edl_backward    = amount < 0;
    }

    c_total = 0;
    max_pts_correction = 0.1;
    audio_time_usage   = 0;
    video_time_usage   = 0;
    vout_time_usage    = 0;
    drop_frame_cnt     = 0;

    current_module = NULL;
    return 0;
}

/* This preprocessor directive is a hack to generate a mplayer-nomain.o object
 * file for some tools to link against. */
#ifndef DISABLE_MAIN
#ifdef GEKKO

int mplayer_main()
#else
int main(int argc, char *argv[])
#endif
{
    int opt_exit = 0; // Flag indicating whether MPlayer should exit without playing anything.
    int profile_config_loaded;
    int i;

    common_preinit();

    // Create the config context and register the options
    mconfig = m_config_new();
    m_config_register_options(mconfig, mplayer_opts);
    m_config_register_options(mconfig, common_opts);
    mp_input_register_options(mconfig);

    // Preparse the command line
#ifdef GEKKO
m_config_set_option(mconfig,"vo","gekko");
m_config_set_option(mconfig,"ao","gekko");
m_config_set_option(mconfig,"osdlevel","0");
m_config_set_option(mconfig,"channels","2");
m_config_set_option(mconfig,"sub-fuzziness","1");
m_config_set_option(mconfig,"subfont-autoscale","0"); // 3=movie diagonal (default)
m_config_set_option(mconfig,"subfont-osd-scale","1");
m_config_set_option(mconfig,"subfont-text-scale","1");

//use ffmpeg to demux, fixes audio not playing in SFD videos
//m_config_set_option(mconfig,"demuxer","lavf=1");

//45000/1504.36p
//double valDD = (90.0 / 1.50436) / 2;
//freq = 48091, 32060
//freq = 47908, 31939
//char valString[8] = {0};
//sprintf(valString, "%f", valDD);
//m_config_set_option(mconfig,"fps",valString);
//m_config_set_option(mconfig,"ofps","30");

//m_config_set_option(mconfig,"mc",".02");
//m_config_set_option(mconfig,"loop","2");
//m_config_set_option(mconfig,"autosync","30"); // autosync seems to have no effect
//m_config_set_option(mconfig,"use-filedir-conf","1"); // Doesn't actually work because .conf not supported
//m_config_set_option(mconfig,"fps","29.9699993133544");
//m_config_set_option(mconfig,"ofps","59.94");
//m_config_set_option(mconfig,"fps","59.94");
//m_config_set_option(mconfig,"nocorrect-pts","1"); // Check fps drops when playing subs. Seems to work but buggy.
//m_config_set_option(mconfig,"vf","field"); // lo-quality deinterlacing.
//m_config_set_option(mconfig,"vf","tfields=1"); // fast bob deinterlacing 1, doesn't double fps by itself
//m_config_set_option(mconfig,"vf","yadif=1"); // bob deinterlacing 2. not fullspeed
//m_config_set_option(mconfig,"vf","pp=fd"); // deint, slow and not available
#ifdef CONFIG_ASS
m_config_set_option(mconfig,"ass","1");
m_config_set_option(mconfig,"ass-font-scale","2.5");
//m_config_set_option(mconfig,"embeddedfonts","1");
//m_config_set_option(mconfig,"ass-hinting","0");
#endif
SetMPlayerSettings();

sprintf(styleChanges,"%s,%s,%s,%s", boldStyle, boxStyle, shadowStyle, outlineStyle);

char* stylep = styleChanges;
m_config_set_option(mconfig,"ass-force-style", stylep);

orig_stream_cache_min_percent=stream_cache_min_percent;
orig_stream_cache_seek_min_percent=stream_cache_seek_min_percent;
orig_stream_cache_size=stream_cache_size;

load_builtin_codecs();

if (!common_init())
	exit(0);

#else
    m_config_preparse_command_line(mconfig, argc, argv);

#ifdef CONFIG_TV
    stream_tv_defaults.immediate = 1;
#endif

    if (argc > 1 && argv[1] &&
        (!strcmp(argv[1], "-gui") || !strcmp(argv[1], "-nogui"))) {
        use_gui = !strcmp(argv[1], "-gui");
    } else if (argv[0] && strstr(mp_basename(argv[0]), GMPlayer)) {
        use_gui = 1;
    }

    parse_cfgfiles(mconfig);

#ifdef CONFIG_GUI
    if (use_gui) {
        initialized_flags |= INITIALIZED_GUI;
        cfg_read();
    }
#endif

    mpctx->playtree = m_config_parse_mp_command_line(mconfig, argc, argv);
    if (mpctx->playtree == NULL) {
        opt_exit = 1;
    } else {
        mpctx->playtree = play_tree_cleanup(mpctx->playtree);
        if (mpctx->playtree) {
            mpctx->playtree_iter = play_tree_iter_new(mpctx->playtree, mconfig);
            if (mpctx->playtree_iter) {
                if (play_tree_iter_step(mpctx->playtree_iter, 0, 0) != PLAY_TREE_ITER_ENTRY) {
                    play_tree_iter_free(mpctx->playtree_iter);
                    mpctx->playtree_iter = NULL;
                }
                filename = play_tree_iter_get_file(mpctx->playtree_iter, 1);
            }
        }
    }

    print_version("MPlayer");
#if (defined(__MINGW32__) || defined(__CYGWIN__)) && defined(CONFIG_GUI)
    void *runningmplayer = FindWindow("MPlayer GUI for Windows", "MPlayer for Windows");
    if (runningmplayer && filename && use_gui) {
        COPYDATASTRUCT csData;
        char file[MAX_PATH];
        char *filepart = filename;
        if (GetFullPathName(filename, MAX_PATH, file, &filepart)) {
            csData.dwData = 0;
            csData.cbData = strlen(file) * 2;
            csData.lpData = file;
            SendMessage(runningmplayer, WM_COPYDATA, (WPARAM)runningmplayer, (LPARAM)&csData);
        }
    }
#endif
    if (!common_init())
        exit_player_with_rc(EXIT_NONE, 0);

#ifndef CONFIG_GUI
    if (use_gui) {
        mp_msg(MSGT_CPLAYER, MSGL_WARN, MSGTR_NoGui);
        use_gui = 0;
    }
#else
#if !defined(__MINGW32__) && !defined(__CYGWIN__)
    if (use_gui && !vo_init()) {
        mp_msg(MSGT_CPLAYER, MSGL_WARN, MSGTR_GuiNeedsX);
        use_gui = 0;
    }
#endif
    if (use_gui && mpctx->playtree_iter) {
        char cwd[PATH_MAX + 2];
        // Free playtree_iter as it's not used in connection with the GUI.
        play_tree_iter_free(mpctx->playtree_iter);
        mpctx->playtree_iter = NULL;

        if (getcwd(cwd, PATH_MAX) != (char *)NULL) {
            strcat(cwd, "/");
            // Prefix relative paths with current working directory
            play_tree_add_bpf(mpctx->playtree, cwd);
        }
        // Import initital playtree into GUI.
        guiPlaylistInitialize(mpctx->playtree, mconfig, enqueue);
    }
#endif /* CONFIG_GUI */

    if (video_driver_list && strcmp(video_driver_list[0], "help") == 0) {
        list_video_out();
        opt_exit = 1;
    }

    if (audio_driver_list && strcmp(audio_driver_list[0], "help") == 0) {
        list_audio_out();
        opt_exit = 1;
    }

    if (audio_codec_list && strcmp(audio_codec_list[0], "help") == 0) {
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_AvailableAudioCodecs);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_AUDIO_CODECS\n");
        list_codecs(1);
        mp_msg(MSGT_FIXME, MSGL_FIXME, "\n");
        opt_exit = 1;
    }
    if (video_codec_list && strcmp(video_codec_list[0], "help") == 0) {
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_AvailableVideoCodecs);
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_VIDEO_CODECS\n");
        list_codecs(0);
        mp_msg(MSGT_FIXME, MSGL_FIXME, "\n");
        opt_exit = 1;
    }
    if (video_fm_list && strcmp(video_fm_list[0], "help") == 0) {
        vfm_help();
        mp_msg(MSGT_FIXME, MSGL_FIXME, "\n");
        opt_exit = 1;
    }
    if (audio_fm_list && strcmp(audio_fm_list[0], "help") == 0) {
        afm_help();
        mp_msg(MSGT_FIXME, MSGL_FIXME, "\n");
        opt_exit = 1;
    }
    if (af_cfg.list && strcmp(af_cfg.list[0], "help") == 0) {
        af_help();
        printf("\n");
        opt_exit = 1;
    }
#ifdef CONFIG_X11
    if (vo_fstype_list && strcmp(vo_fstype_list[0], "help") == 0) {
        fstype_help();
        mp_msg(MSGT_FIXME, MSGL_FIXME, "\n");
        opt_exit = 1;
    }
#endif
    if ((demuxer_name && strcmp(demuxer_name, "help") == 0) ||
        (audio_demuxer_name && strcmp(audio_demuxer_name, "help") == 0) ||
        (sub_demuxer_name && strcmp(sub_demuxer_name, "help") == 0)) {
        demuxer_help();
        mp_msg(MSGT_CPLAYER, MSGL_INFO, "\n");
        opt_exit = 1;
    }
    if (list_properties) {
        property_print_help();
        opt_exit = 1;
    }

    if (opt_exit)
        exit_player(EXIT_NONE);

    if (!filename && !player_idle_mode && !use_gui) {
        // no file/vcd/dvd -> show HELP:
        mp_msg(MSGT_CPLAYER, MSGL_INFO, help_text);
        exit_player_with_rc(EXIT_NONE, 0);
    }

    /* Display what configure line was used */
    mp_msg(MSGT_CPLAYER, MSGL_V, "Configuration: " CONFIGURATION "\n");

    // Many users forget to include command line in bugreports...
    if (mp_msg_test(MSGT_CPLAYER, MSGL_V)) {
    	mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_CommandLine);
        for (i = 1; i < argc; i++)
            mp_msg(MSGT_CPLAYER, MSGL_INFO, " '%s'", argv[i]);
        mp_msg(MSGT_CPLAYER, MSGL_INFO, "\n");
    }

//------ load global data first ------

#ifdef HAVE_RTC
    if (!nortc) {
        // seteuid(0); /* Can't hurt to try to get root here */
        if ((rtc_fd = open(rtc_device ? rtc_device : "/dev/rtc", O_RDONLY)) < 0)
            mp_msg(MSGT_CPLAYER, MSGL_WARN, MSGTR_RTCDeviceNotOpenable,
                   rtc_device ? rtc_device : "/dev/rtc", strerror(errno));
        else {
            unsigned long irqp = 1024; /* 512 seemed OK. 128 is jerky. */

            if (ioctl(rtc_fd, RTC_IRQP_SET, irqp) < 0) {
                mp_msg(MSGT_CPLAYER, MSGL_WARN, MSGTR_LinuxRTCInitErrorIrqpSet, irqp, strerror(errno));
                mp_msg(MSGT_CPLAYER, MSGL_HINT, MSGTR_IncreaseRTCMaxUserFreq, irqp);
                close(rtc_fd);
                rtc_fd = -1;
            } else if (ioctl(rtc_fd, RTC_PIE_ON, 0) < 0) {
                /* variable only by the root */
                mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_LinuxRTCInitErrorPieOn, strerror(errno));
                close(rtc_fd);
                rtc_fd = -1;
            } else
                mp_msg(MSGT_CPLAYER, MSGL_V, "Using Linux hardware RTC timing (%ldHz).\n", irqp);
        }
    }
#ifdef CONFIG_GUI
    // breaks DGA and SVGAlib and VESA drivers:  --A'rpi
    // and now ? -- Pontscho
    if (use_gui)
        setuid(getuid());           // strongly test, please check this.
#endif
    if (rtc_fd < 0)
#endif /* HAVE_RTC */
    mp_msg(MSGT_CPLAYER, MSGL_V, "Using %s timing\n",
           softsleep ? "software" : timer_name);

#ifdef HAVE_TERMCAP
    if (!use_gui)
        load_termcap(NULL);           // load key-codes
#endif

// ========== Init keyboard FIFO (connection to libvo) ============

    // Init input system
    current_module = "init_input";
    mp_input_init();
    mp_input_add_key_fd(-1, 0, mplayer_get_key, NULL);
    if (slave_mode)
        mp_input_add_cmd_fd(0, USE_SELECT, MP_INPUT_SLAVE_CMD_FUNC, NULL);
    else if (!noconsolecontrols)
        mp_input_add_event_fd(0, getch2);
    // Set the libstream interrupt callback
    stream_set_interrupt_callback(mp_input_check_interrupt);

#ifdef CONFIG_MENU
    if (use_menu) {
        if (menu_cfg && menu_init(mpctx, menu_cfg))
            mp_msg(MSGT_CPLAYER, MSGL_V, "Menu initialized: %s\n", menu_cfg);
        else {
            menu_cfg = get_path("menu.conf");
            if (menu_init(mpctx, menu_cfg))
                mp_msg(MSGT_CPLAYER, MSGL_V, "Menu initialized: %s\n", menu_cfg);
            else {
                if (menu_init(mpctx, MPLAYER_CONFDIR "/menu.conf"))
                    mp_msg(MSGT_CPLAYER, MSGL_V,  "Menu initialized: %s\n", MPLAYER_CONFDIR "/menu.conf");
                else {
                	mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_MenuInitFailed);
                    use_menu = 0;
                }
            }
        }
    }
#endif

    initialized_flags |= INITIALIZED_INPUT;
    current_module     = NULL;

    // Catch signals
#ifndef __MINGW32__
    signal(SIGCHLD, child_sighandler);
#endif

#ifdef CONFIG_CRASH_DEBUG
    prog_path = argv[0];
#endif
    //========= Catch terminate signals: ================
    // terminate requests:
    signal(SIGTERM, exit_sighandler); // kill
    signal(SIGHUP, exit_sighandler); // kill -HUP  /  xterm closed

    signal(SIGINT, exit_sighandler); // Interrupt from keyboard

    signal(SIGQUIT, exit_sighandler); // Quit from keyboard
    signal(SIGPIPE, exit_sighandler); // Some window managers cause this
#ifdef CONFIG_SIGHANDLER
    // fatal errors:
    signal(SIGBUS, exit_sighandler); // bus error
#ifndef __WINE__                      // hack: the Wine executable will crash else
    signal(SIGSEGV, exit_sighandler); // segfault
#endif
    signal(SIGILL, exit_sighandler); // illegal instruction
    signal(SIGFPE, exit_sighandler); // floating point exc.
    signal(SIGABRT, exit_sighandler); // abort()
#ifdef CONFIG_CRASH_DEBUG
    if (crash_debug)
        signal(SIGTRAP, exit_sighandler);
#endif
#endif

#ifdef CONFIG_GUI
    if (use_gui) {
        guiInit();
        gui(GUI_SET_CONTEXT, mpctx);
        gui(GUI_SET_STATE, (void *)(filename ? GUI_PLAY : GUI_STOP));
    }
#endif
#endif // end else !GEKKO
// ******************* Now, let's see the per-file stuff ********************

play_next_file:

#ifdef GEKKO
usleep(100);
if(filename)
{
  free(filename);
  filename = NULL;
}

if(partitionlabel)
{
  free(partitionlabel);
  partitionlabel = NULL;
}

if(wii_supervisor_stop) // stopped because stuck (docs/PLAYBACK.md): back to the list with the message
{
  wii_supervisor_stop = 0;
  end_film_error = 1;
  printf("player: the file closed after the supervisor's stop\n");
  {
    extern volatile int wii_player_stuck; // player.cpp (fix551)
    if(wii_player_stuck)
      printf("player: MPlayer answers again, files can open\n");
    wii_player_stuck = 0;
  }
}
if(end_film_error==0)
{
  if(!FindNextFile(true))
  {
    wii_hide_loading(); // the GUI draws from now on
    wii_last_was_video = 0;
    controlledbygui = 1; // send control back to GUI
    wii_end_film_ms = 0; // no direct change to another file: nothing to time
  }
}
else //end film by error
{
	wii_hide_loading(); // the GUI draws from now on
	wii_last_was_video = 0;
	controlledbygui = 1; // send control back to GUI
	wii_end_film_ms = 0;
}

do 
{
  usleep(50000);

  // received the signal to stop playing
  if(controlledbygui == 2)
	  controlledbygui = 0; // none playing, so discard
}while (!filename);
end_film_error=0;
wii_error = 0;
wii_nomem = 0;
#ifdef GEKKO
wii_guard_reset();
#endif
controlledbygui = 0;

// reset some MPlayer variables
pause_low_cache=1;
audio_id=video_id=-1;
force_frame_dropping=-1;

dvd_chapter=1;
dvd_last_chapter=0;
dvd_title=0;
dvd_angle=1;
sub_delay=0;
audio_delay=0;

#endif

    // init global sub numbers
    mpctx->global_sub_size = 0;
    memset(mpctx->sub_counts, 0, sizeof(mpctx->sub_counts));
#ifndef GEKKO
    profile_config_loaded = load_profile_config(mconfig, filename);
#endif
    if (video_driver_list)
        load_per_output_config(mconfig, PROFILE_CFG_VO, video_driver_list[0]);
    if (audio_driver_list)
        load_per_output_config(mconfig, PROFILE_CFG_AO, audio_driver_list[0]);

    // We must enable getch2 here to be able to interrupt network connection
    // or cache filling
#ifndef GEKKO
    if (!noconsolecontrols && !slave_mode) {
        if (initialized_flags & INITIALIZED_GETCH2)
            mp_msg(MSGT_CPLAYER, MSGL_WARN, MSGTR_Getch2InitializedTwice);
        else
            getch2_enable();  // prepare stdin for hotkeys...
        initialized_flags |= INITIALIZED_GETCH2;
        mp_msg(MSGT_CPLAYER, MSGL_DBG2, "\n[[[init getch2]]]\n");
    }
#endif

    // =================== GUI idle loop (STOP state) ===========================
#ifdef CONFIG_GUI
    if (use_gui) {
        mpctx->file_format = DEMUXER_TYPE_UNKNOWN;
        while (guiInfo.Playing != GUI_PLAY) {
            mp_cmd_t *cmd;
            usec_sleep(20000);
            gui(GUI_HANDLE_EVENTS, 0);
            gui(GUI_REDRAW, 0);
            if ((cmd = mp_input_get_cmd(0, 0, 0)) != NULL) {
                if (cmd->id == MP_CMD_GUI)
                    gui(GUI_RUN_MESSAGE, cmd->args[0].v.s);
                else
                    gui(GUI_RUN_COMMAND, (void *)cmd->id);
                mp_cmd_free(cmd);
            }
        }
        gui(GUI_PREPARE, 0);
    }
#endif /* CONFIG_GUI */

    while (player_idle_mode && !filename) {
        play_tree_t *entry = NULL;
        mp_cmd_t *cmd;
        if (mpctx->video_out && vo_config_count)
            mpctx->video_out->control(VOCTRL_PAUSE, NULL);
        while (!(cmd = mp_input_get_cmd(0, 1, 0))) { // wait for command
            if (mpctx->video_out && vo_config_count)
                mpctx->video_out->check_events();
            usec_sleep(20000);
        }
        switch (cmd->id) {
        case MP_CMD_LOADFILE:
            // prepare a tree entry with the new filename
            entry = play_tree_new();
            play_tree_add_file(entry, cmd->args[0].v.s);
            // The entry is added to the main playtree after the switch().
            break;
        case MP_CMD_LOADLIST:
            entry = parse_playlist_file(cmd->args[0].v.s);
            break;
        case MP_CMD_QUIT:
            exit_player_with_rc(EXIT_QUIT, (cmd->nargs > 0) ? cmd->args[0].v.i : 0);
            break;
        case MP_CMD_VO_FULLSCREEN:
        case MP_CMD_GET_PROPERTY:
        case MP_CMD_SET_PROPERTY:
        case MP_CMD_STEP_PROPERTY:
            run_command(mpctx, cmd);
            break;
        }

        mp_cmd_free(cmd);

        if (entry) { // user entered a command that gave a valid entry
            if (mpctx->playtree) // the playtree is always a node with one child. let's clear it
                play_tree_free_list(mpctx->playtree->child, 1);
            else
                mpctx->playtree = play_tree_new();  // .. or make a brand new playtree

            if (!mpctx->playtree)
                continue;               // couldn't make playtree! wait for next command

            play_tree_set_child(mpctx->playtree, entry);

            /* Make iterator start at the top the of tree. */
            mpctx->playtree_iter = play_tree_iter_new(mpctx->playtree, mconfig);
            if (!mpctx->playtree_iter)
                continue;

            // find the first real item in the tree
            if (play_tree_iter_step(mpctx->playtree_iter, 0, 0) != PLAY_TREE_ITER_ENTRY) {
                // no items!
                play_tree_iter_free(mpctx->playtree_iter);
                mpctx->playtree_iter = NULL;
                continue; // wait for next command
            }
            filename = play_tree_iter_get_file(mpctx->playtree_iter, 1);
        }
    }
#ifndef GEKKO    
    if (!profile_config_loaded) load_profile_config(mconfig, filename);
#endif
//---------------------------------------------------------------------------

    if (mpctx->video_out && vo_config_count)
        mpctx->video_out->control(VOCTRL_RESUME, NULL);

    if (filename) {
        GX_FileStarts(filename); // the Format of the video: kept for the same file
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_Playing,
               filename_recode(filename));
        if (use_filename_title && vo_wintitle == NULL)
            vo_wintitle = strdup(mp_basename(filename));
    }

    edl_loadfile();

    if (edl_output_filename) {
        if (edl_fd)
            fclose(edl_fd);
        if ((edl_fd = fopen(edl_output_filename, "w")) == NULL) {
            mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_EdlCantOpenForWrite,
                   filename_recode(edl_output_filename));
        }
    }

//==================== Open VOB-Sub ============================

    current_module = "vobsub";
    load_vob_subtitle(filename, spudec_ifo, &vo_spudec, add_vob_subtitle);
    if (vo_vobsub) {
        initialized_flags |= INITIALIZED_VOBSUB;
        vobsub_set_from_lang(vo_vobsub, dvdsub_lang);
        mp_property_do("sub_forced_only", M_PROPERTY_SET, &forced_subs_only, mpctx);

        // setup global sub numbering
        mpctx->sub_counts[SUB_SOURCE_VOBSUB] = vobsub_get_indexes_count(vo_vobsub);
    }
#ifndef GEKKO
#ifdef CONFIG_ASS
    // must be before demuxer open, since the settings are
    // used in generating the ASSTrack
    if (ass_enabled && ass_library)
        ass_mp_reset_config(ass_library);
#endif
#endif

//============ Open & Sync STREAM --- fork cache2 ====================

    mpctx->stream  = NULL;
    mpctx->demuxer = NULL;
    if (mpctx->d_audio) {
        //free_demuxer_stream(mpctx->d_audio);
        mpctx->d_audio = NULL;
    }
    if (mpctx->d_video) {
        //free_demuxer_stream(d_video);
        mpctx->d_video = NULL;
    }
    mpctx->sh_audio = NULL;
    mpctx->sh_video = NULL;

    current_module = "open_stream";
#ifdef GEKKO
  if(strncmp(filename,"dvdnav:",7) == 0)
  	stream_cache_size=-1;
  else
  	stream_cache_size=orig_stream_cache_size;

  // network files must always go through the cache: otherwise the player
  // thread waits for the network itself and video stutters (seen on FTP)
  if(stream_cache_size <= 0 && (strncmp(filename,"ftp",3) == 0 ||
     strncmp(filename,"smb",3) == 0 || wii_is_web(filename)))
  	stream_cache_size=8*1024;
  // web servers: the speed swings a lot, keep a big reserve like YouTube does
  // (the buffer is allocated at 16 MB at startup, see MPLAYER_BUFFER_SIZE);
  // not on the home network (DLNA): like SMB (fix317)
  if(wii_is_internet(filename))
  	stream_cache_size=16*1024;
#endif
#ifdef GEKKO
    wii_vcodec_fail_fourcc = 0;
    errno = 0;
    ftpResetStats(); // debug counters are per file
    cache_debug_reset();
    cache_dbg_enable = -9; // "not attempted" until stream_enable_cache runs
    wii_net_error = 0;
    { extern volatile int wii_stream_closing; wii_stream_closing = 0; }
    wii_http_status = 0;
    { extern int wii_http_same_host_ok; wii_http_same_host_ok = 0; }
    { extern int wii_net_read_errors; wii_net_read_errors = 0; }
    { extern void wii_stream_new_file(void); wii_stream_new_file(); } // stream.c: nothing left of the last lost connection
    { extern int http_browser_headers; http_browser_headers = 0; } // per file
#endif
    wii_show_loading(); // next/previous/auto-play: show it instead of a frozen picture
#ifdef GEKKO
    // diagnostics: the same file opened again within a few seconds (the next
    // episode "restarting" after a freeze)
    {
        static char last_open[MAXPATHLEN];
        static unsigned int last_open_ms = 0;
        unsigned int now = GetTimerMS();
        if(filename && last_open_ms && now - last_open_ms < 30000 && strcmp(last_open, filename) == 0)
        {
            extern void SaveDebugLog(const char *reason, const char *file);
            SaveDebugLog("same file opened again within 30 s", filename);
        }
        snprintf(last_open, sizeof(last_open), "%s", filename ? filename : "");
        last_open_ms = now;
    }
#endif
    HeapCheck("before open_stream");
    mpctx->stream  = open_stream(filename, 0, &mpctx->file_format);
    HeapCheck("after open_stream");
    if (!mpctx->stream) { // error...
#ifdef GEKKO
        wii_hide_loading();
#endif
#ifdef GEKKO
        if (controlledbygui != 2) { // not cancelled by the user
            wii_error_errno = errno;
            wii_error = (wii_net_error || wii_http_status) ? WII_ERROR_NET : WII_ERROR_OPEN;
        }
#endif
        mpctx->eof = libmpdemux_was_interrupted(PT_NEXT_ENTRY);
        goto goto_next_file;
    }
    initialized_flags |= INITIALIZED_STREAM;

#ifdef GEKKO
  strcpy(fileplaying, filename);
  // fix162: the terminator was written into partitionlabel (a strdup, often
  // of "": one byte) at index 49, i.e. 49 bytes past a tiny heap block. That
  // zero byte cut the file name at byte 17 when the name was the next block
  // ("smb1:/Meiko - Coc": songs on SMB took 15 s to start) and damaged
  // malloc's chunk headers otherwise (the crashes in malloc after changing
  // song). Found with a data address breakpoint armed in every thread.
  // Bug present since the first commit of WiiMC.
  snprintf(partitionlabelplaying, sizeof(partitionlabelplaying), "%s",
           partitionlabel ? partitionlabel : "");
#endif

#ifdef CONFIG_GUI
    if (use_gui)
        gui(GUI_SET_STREAM, mpctx->stream);
#endif

    if (mpctx->file_format == DEMUXER_TYPE_PLAYLIST) {
        play_tree_t *entry;
        // Handle playlist
        current_module = "handle_playlist";
        mp_msg(MSGT_CPLAYER, MSGL_V, "Parsing playlist %s...\n",
               filename_recode(filename));
        entry      = parse_playtree(mpctx->stream, use_gui);
        mpctx->eof = playtree_add_playlist(entry);
        goto goto_next_file;
    }
    mpctx->stream->start_pos += seek_to_byte;

    if (stream_dump_type == 5) {
        unsigned char buf[4096];
        int len;
        FILE *f;
        current_module = "dumpstream";
        stream_reset(mpctx->stream);
        stream_seek(mpctx->stream, mpctx->stream->start_pos);
        f = fopen(stream_dump_name, "wb");
        if (!f) {
            mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_CantOpenDumpfile);
            exit_player(EXIT_ERROR);
        }
        if (dvd_chapter > 1) {
            int chapter = dvd_chapter - 1;
            stream_control(mpctx->stream, STREAM_CTRL_SEEK_TO_CHAPTER, &chapter);
        }
        stream_dump_progress_start();
        while (!mpctx->stream->eof && !async_quit_request) {
            len = stream_read(mpctx->stream, buf, 4096);
            if (len > 0) {
                if (fwrite(buf, len, 1, f) != 1) {
                    mp_msg(MSGT_MENCODER, MSGL_FATAL, MSGTR_ErrorWritingFile, stream_dump_name);
                    exit_player(EXIT_ERROR);
                }
            }
            stream_dump_progress(len, mpctx->stream);
            if (dvd_last_chapter > 0) {
                int chapter = -1;
                if (stream_control(mpctx->stream, STREAM_CTRL_GET_CURRENT_CHAPTER,
                                   &chapter) == STREAM_OK && chapter + 1 > dvd_last_chapter)
                    break;
            }
        }
        if (fclose(f)) {
            mp_msg(MSGT_MENCODER, MSGL_FATAL, MSGTR_ErrorWritingFile, stream_dump_name);
            exit_player(EXIT_ERROR);
        }
        stream_dump_progress_end();
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_CoreDumped);
        exit_player_with_rc(EXIT_EOF, 0);
    }

    if (mpctx->stream->type == STREAMTYPE_BD) {
        if (audio_lang && audio_id == -1)
            audio_id = bd_aid_from_lang(mpctx->stream, audio_lang);
        if (dvdsub_lang && dvdsub_id == -1)
            dvdsub_id = bd_sid_from_lang(mpctx->stream, dvdsub_lang);
    }

#ifdef CONFIG_DVDREAD
    if (mpctx->stream->type == STREAMTYPE_DVD) {
        current_module = "dvd lang->id";
        if (audio_lang && audio_id == -1)
            audio_id = dvd_aid_from_lang(mpctx->stream, audio_lang);
        if (dvdsub_lang && dvdsub_id == -1)
            dvdsub_id = dvd_sid_from_lang(mpctx->stream, dvdsub_lang);
        // setup global sub numbering
        mpctx->sub_counts[SUB_SOURCE_DEMUX] = dvd_number_of_subs(mpctx->stream);
        current_module = NULL;
    }
#endif

#ifdef CONFIG_DVDNAV
    if (mpctx->stream->type == STREAMTYPE_DVDNAV) {
        current_module = "dvdnav lang->id";
        if (audio_lang && audio_id == -1)
            audio_id = mp_dvdnav_aid_from_lang(mpctx->stream, audio_lang);
        dvdsub_lang_id = -3;
        if (dvdsub_lang && dvdsub_id == -1)
            dvdsub_lang_id = dvdsub_id = mp_dvdnav_sid_from_lang(mpctx->stream, dvdsub_lang);
        // setup global sub numbering
        mpctx->sub_counts[SUB_SOURCE_DEMUX] = mp_dvdnav_number_of_subs(mpctx->stream);
        current_module = NULL;
    }
#endif

// CACHE2: initial prefill: 20%  later: 5%  (should be set by -cacheopts)
goto_enable_cache:
    if (stream_cache_size > 0) {
        int res;
        current_module = "enable_cache";
#ifdef GEKKO
stream_cache_min_percent=0.2;
#endif
        {
        int seek_limit = stream_cache_size * 1024 * (stream_cache_seek_min_percent / 100.0);
#ifdef GEKKO
        // web servers: a forward jump shorter than seek_limit is downloaded
        // instead of reconnecting at the new position. With the 16 MB cache that
        // was 8 MB: badly interleaved files (the demuxer jumps back and forth by
        // a few MB) took over a minute to open and failed. A real seek is just a
        // reconnection, so keep the read-through distance small.
        if(wii_is_web(filename) && seek_limit > 512*1024)
            seek_limit = 512*1024;
#endif
        res = stream_enable_cache(mpctx->stream, stream_cache_size * 1024,
                                  stream_cache_size * 1024 * (stream_cache_min_percent / 100.0),
                                  seek_limit);
        HeapCheck("after stream_enable_cache");
        }
        if (res == 0)
            if ((mpctx->eof = libmpdemux_was_interrupted(PT_NEXT_ENTRY)))
                goto goto_next_file;
    }

//============ Open DEMUXERS --- DETECT file type =======================
    current_module = "demux_open";

    mpctx->demuxer = demux_open(mpctx->stream, mpctx->file_format, audio_id, video_id, dvdsub_id, filename);
#ifdef GEKKO
    HeapCheck("after demux_open");
    wii_hide_loading(); // the codecs/video output are set up next: stop redrawing
#endif

    // HACK to get MOV Reference Files working
    if (mpctx->demuxer && mpctx->demuxer->type == DEMUXER_TYPE_PLAYLIST) {
        unsigned char *playlist_entry;
        play_tree_t *list = NULL, *entry = NULL;

        current_module = "handle_demux_playlist";
        while (ds_get_packet(mpctx->demuxer->video, &playlist_entry) > 0) {
            char *temp;
            const char *bname;

            mp_msg(MSGT_CPLAYER, MSGL_V, "Adding file %s to element entry.\n",
                   filename_recode(playlist_entry));

            bname = mp_basename(playlist_entry);
            if ((strlen(bname) > 10) && !strncmp(bname, "qt", 2) && !strncmp(bname + 3, "gateQT", 6))
                continue;

            if (!strcmp(playlist_entry, filename)) // ignoring self-reference
                continue;

            entry = play_tree_new();

            if (filename && !strcmp(mp_basename(playlist_entry), playlist_entry)) { // add reference path of current file
                temp = malloc((strlen(filename) - strlen(mp_basename(filename)) + strlen(playlist_entry) + 1));
                if (temp) {
                    strncpy(temp, filename, strlen(filename) - strlen(mp_basename(filename)));
                    temp[strlen(filename) - strlen(mp_basename(filename))] = '\0';
                    strcat(temp, playlist_entry);
                    if (!strcmp(temp, filename)) {
                        free(temp);
                        continue;
                    }
                    play_tree_add_file(entry, temp);
                    mp_msg(MSGT_CPLAYER, MSGL_V, "Resolving reference to %s.\n", temp);
                    free(temp);
                }
            } else
                play_tree_add_file(entry, playlist_entry);

            if (!list)
                list = entry;
            else
                play_tree_append_entry(list, entry);
        }
        free_demuxer(mpctx->demuxer);
        mpctx->demuxer = NULL;

        if (list) {
            entry = play_tree_new();
            play_tree_set_child(entry, list);
            mpctx->eof = playtree_add_playlist(entry);
            goto goto_next_file;
        }
    }

    if (!mpctx->demuxer) {
#ifdef GEKKO
        if (controlledbygui != 2)
        {
            extern int wii_net_read_errors;
            extern volatile int wii_net_empty;   // stream.c
            extern volatile int wii_net_gave_up; // stream.c
            if (wii_http_status >= 400) // the server refused (e.g. limiting us)
                wii_error = WII_ERROR_NET;
            // given up while opening: the server sent nothing, or did not
            // answer for a minute. Before, "format not recognized" (02/12)
            else if (wii_net_empty || wii_net_gave_up)
            {
                wii_error = WII_ERROR_NET;
                wii_net_error = wii_net_empty ? WII_NET_EMPTY :
                    (wii_net_gave_up == NET_RETRY_NO_NETWORK ? WII_NET_LOST : WII_NET_NO_ANSWER);
                wii_http_status = 0;
                printf("wii: opening stopped: %s\n", wii_net_empty ? "the server sent nothing" : "the connection was given up");
            }
            else if (stream_error(mpctx->stream) || wii_net_read_errors)
                wii_error = WII_ERROR_READ; // the connection broke while opening
            else
                wii_error = WII_ERROR_FORMAT;
        }
#endif
        goto goto_next_file;
    }
    if (dvd_chapter > 1) {
        float pts;
        if (demuxer_seek_chapter(mpctx->demuxer, dvd_chapter - 1, 1, &pts, NULL, NULL) >= 0 && pts > -1.0)
            seek(mpctx, pts, SEEK_ABSOLUTE);
    }

    initialized_flags |= INITIALIZED_DEMUXER;

#ifdef CONFIG_ASS
    if (ass_enabled && ass_library) {
        for (i = 0; i < mpctx->demuxer->num_attachments; ++i) {
            demux_attachment_t *att = mpctx->demuxer->attachments + i;
           /* if (extract_embedded_fonts &&
                att->name && att->type && att->data && att->data_size &&
                (strcmp(att->type, "application/x-truetype-font") == 0 ||
                 strcmp(att->type, "application/x-font") == 0))
                ass_add_font(ass_library, att->name, att->data, att->data_size); */
			  // the monospaced font is chosen by the subtitles themselves now
			  // (closed captions, select_subtitle; user 27/11), not here
			  (void)att;
        }
    }
#endif

    current_module = "demux_open2";

    mpctx->d_audio = mpctx->demuxer->audio;
    mpctx->d_video = mpctx->demuxer->video;
    mpctx->d_sub   = mpctx->demuxer->sub;

    if (ts_prog) {
        int tmp = ts_prog;
        mp_property_do("switch_program", M_PROPERTY_SET, &tmp, mpctx);
    }
    // select audio stream
    select_audio(mpctx->demuxer, audio_id, audio_lang);

    // DUMP STREAMS:
    if ((stream_dump_type) && (stream_dump_type < 4)) {
        FILE *f;
        demux_stream_t *ds = NULL;
        current_module = "dump";
        // select stream to dump
        switch (stream_dump_type) {
        case 1: ds = mpctx->d_audio; break;
        case 2: ds = mpctx->d_video; break;
        case 3: ds = mpctx->d_sub;   break;
        }
        if (!ds) {
            mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_DumpSelectedStreamMissing);
            exit_player(EXIT_ERROR);
        }
        // disable other streams:
        if (mpctx->d_audio && mpctx->d_audio != ds) {
            ds_free_packs(mpctx->d_audio);
            mpctx->d_audio->id = -2;
        }
        if (mpctx->d_video && mpctx->d_video != ds) {
            ds_free_packs(mpctx->d_video);
            mpctx->d_video->id = -2;
        }
        if (mpctx->d_sub && mpctx->d_sub != ds) {
            ds_free_packs(mpctx->d_sub);
            mpctx->d_sub->id = -2;
        }
        // let's dump it!
        f = fopen(stream_dump_name, "wb");
        if (!f) {
            mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_CantOpenDumpfile);
            exit_player(EXIT_ERROR);
        }
        stream_dump_progress_start();
        while (!ds->eof) {
            unsigned char *start;
            int in_size = ds_get_packet(ds, &start);
            if ((mpctx->demuxer->file_format == DEMUXER_TYPE_AVI || mpctx->demuxer->file_format == DEMUXER_TYPE_ASF || mpctx->demuxer->file_format == DEMUXER_TYPE_MOV)
                && stream_dump_type == 2)
                fwrite(&in_size, 1, 4, f);
            if (in_size > 0) {
                fwrite(start, in_size, 1, f);
                stream_dump_progress(in_size, mpctx->stream);
            }
            if (dvd_last_chapter > 0) {
                int cur_chapter = demuxer_get_current_chapter(mpctx->demuxer);
                if (cur_chapter != -1 && cur_chapter + 1 > dvd_last_chapter)
                    break;
            }
        }
        fclose(f);
        stream_dump_progress_end();
        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_CoreDumped);
        exit_player_with_rc(EXIT_EOF, 0);
    }

    mpctx->sh_audio = mpctx->d_audio->sh;
    mpctx->sh_video = mpctx->d_video->sh;

    if (mpctx->sh_video) {
        current_module = "video_read_properties";
        if (!video_read_properties(mpctx->sh_video)) {
            mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_CannotReadVideoProperties);
            mpctx->sh_video = mpctx->d_video->sh = NULL;
        } else {
            mp_msg(MSGT_CPLAYER, MSGL_V, MSGTR_FilefmtFourccSizeFpsFtime,
                   mpctx->demuxer->file_format, mpctx->sh_video->format, mpctx->sh_video->disp_w, mpctx->sh_video->disp_h,
                   mpctx->sh_video->fps, mpctx->sh_video->frametime
                   );

            /* need to set fps here for output encoders to pick it up in their init */
           // if (force_fps) {
			//   }

       //     if (mpctx->sh_video->fps > 28 && mpctx->sh_video->fps < 30) {
              //  mpctx->sh_video->fps       = force_fps;
       //         mpctx->sh_video->fps       = 29.969999313354492188;
                //mpctx->sh_video->fps         = 29.970000000000000000;
            //    mpctx->sh_video->fps         = 30 / 1.001; //29.97002997002997;
               // mpctx->sh_video->fps       = first_fps;
       //         mpctx->sh_video->frametime = 1.0f / mpctx->sh_video->fps;
        //    }
            vo_fps = mpctx->sh_video->fps;

            if (!mpctx->sh_video->fps && !force_fps && !correct_pts) {
                mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_FPSnotspecified);
                correct_pts = 1;
            }
        }
    }

    if (!mpctx->sh_video && !mpctx->sh_audio) {
        mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_NoStreamFound);
#ifdef CONFIG_DVBIN
        if (mpctx->stream->type == STREAMTYPE_DVB) {
            int dir;
            int v = mpctx->last_dvb_step;
            if (v > 0)
                dir = DVB_CHANNEL_HIGHER;
            else
                dir = DVB_CHANNEL_LOWER;

            if (dvb_step_channel(mpctx->stream, dir))
                mpctx->eof = mpctx->dvbin_reopen = 1;
        }
#endif
        goto goto_next_file; // exit_player(MSGTR_Exit_error);
    }

    /* display clip info */
    demux_info_print(mpctx->demuxer);

//================== Read SUBTITLES (DVD & TEXT) ==========================
    if (vo_spudec == NULL &&
        (mpctx->stream->type == STREAMTYPE_DVD || mpctx->stream->type == STREAMTYPE_DVDNAV)) {
        init_vo_spudec(mpctx->stream, mpctx->sh_video, mpctx->d_sub ? mpctx->d_sub->sh : NULL);
    }

    if (1 || mpctx->sh_video) {
        // after reading video params we should load subtitles because
        // we know fps so now we can adjust subtitle time to ~6 seconds AST
        // check .sub
        double fps = mpctx->sh_video ? mpctx->sh_video->fps : 25;
        current_module = "read_subtitles_file";
        load_subtitles(filename, fps, add_subtitles);
        if (mpctx->set_of_sub_size > 0)
            mpctx->sub_counts[SUB_SOURCE_SUBS] = mpctx->set_of_sub_size;
        // set even if we have no subs yet, they may be added later
        initialized_flags |= INITIALIZED_SUBS;
    }

    if (select_subtitle(mpctx) && subdata) {
        switch (stream_dump_type) {
        case 3: list_sub_file(subdata);                       break;
        case 4: dump_mpsub(subdata,    mpctx->sh_video->fps); break;
        case 6: dump_srt(subdata,      mpctx->sh_video->fps); break;
        case 7: dump_microdvd(subdata, mpctx->sh_video->fps); break;
        case 8: dump_jacosub(subdata,  mpctx->sh_video->fps); break;
        case 9: dump_sami(subdata,     mpctx->sh_video->fps); break;
        }
    }

    print_file_properties(mpctx, filename);

    // Adjust EDL positions with start_pts
    if (edl_start_pts && start_pts) {
        edl_record_ptr edl = edl_records;
        while (edl) {
            edl->start_sec += start_pts;
            edl->stop_sec  += start_pts;
            edl = edl->next;
        }
    }

#ifdef GEKKO
  if(wiiTiledAuto && mpctx->sh_video) {
   if(mpctx->sh_video->disp_w > 670)
     wiiTiledRender = true;
   //else if(mplayerwidth > 640 && mpctx->sh_video->aspect < 1.6f)
     //wiiTiledRender = true;
   else if(mpctx->sh_video) {
     // fix496 (user video 27/11): after a big video the "Loading..." between
     // the two files (wii_anim_proc -> DrawMPlayer) drew in tiles again after
     // the end of the file had undone them: the screen stayed 720 wide with
     // the scissor of the right tile, and the next small video showed its
     // right half on the left and an old picture on the right. Undo the tiles
     // here, now that this file does not want them
     int was_tiled = wiiTiledRender;
     wiiTiledRender = false;
     if (was_tiled && vmode->fbWidth == 720) {
       wiiTiledRender = true; // SetMplTiledOff only works while it is set
       SetMplTiledOff();
       wiiTiledRender = false;
       { extern bool tiledBlack; tiledBlack = false; } // it blacks the screen for the menu: here the video follows at once
       VIDEO_SetBlack(FALSE); // as the end of the file does before the next one
       printf("video: tiles undone before a small video\n");
     }
   }
  }

  // check if video has a higher resolution than the Wii can handle.
  // The YUV textures are allocated for WII_MAX_VIDEO_W x WII_MAX_VIDEO_H
  // (see GX_AllocTextureMemory); anything larger can't be shown and
  // previously froze or crashed the console.
  if(mpctx->sh_video && (mpctx->sh_video->disp_w > WII_MAX_VIDEO_W || mpctx->sh_video->disp_h > WII_MAX_VIDEO_H))
  {
	wii_error = WII_ERROR_RESOLUTION;
	wii_error_w = mpctx->sh_video->disp_w;
	wii_error_h = mpctx->sh_video->disp_h;
	goto goto_next_file;
  }
#endif

    if (mpctx->sh_video)
        reinit_video_chain();

    if (mpctx->sh_video) {
        if (vo_flags & 0x08 && vo_spudec)
            spudec_set_hw_spu(vo_spudec, mpctx->video_out);

#ifdef CONFIG_FREETYPE
        force_load_font = 1;
#endif
    } else if (!mpctx->sh_audio) {
#ifdef GEKKO
        if (controlledbygui != 2 && !wii_error)
            wii_error = WII_ERROR_FORMAT; // no audio or video stream found
#endif
        goto goto_next_file;
    }

//================== MAIN: ==========================
    current_module = "main";

    if (playing_msg) {
        char *msg = property_expand_string(mpctx, playing_msg);
        mp_msg(MSGT_CPLAYER, MSGL_INFO, "%s", msg);
        free(msg);
    }

    // Disable the term OSD in verbose mode
    if (verbose)
        term_osd = 0;

    {
        mpctx->num_buffered_frames = 0;

        // Make sure old OSD does not stay around,
        // e.g. with -fixed-vo and same-resolution files
        clear_osd_msgs();
        update_osd_msg();

//================ SETUP AUDIO ==========================

        if (mpctx->sh_audio) {
            reinit_audio_chain();
            if (mpctx->sh_audio && mpctx->sh_audio->codec)
                mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_AUDIO_CODEC=%s\n", mpctx->sh_audio->codec->name);
        }

        current_module = "av_init";

        if (mpctx->sh_video) {
            mpctx->sh_video->timer = 0;
            if (!ignore_start)
                audio_delay += mpctx->sh_video->stream_delay;
        }
        if (mpctx->sh_audio) {
            if (start_volume >= 0)
                mixer_setvolume(&mpctx->mixer, start_volume, start_volume);
            if (!ignore_start)
                audio_delay -= mpctx->sh_audio->stream_delay;
            mpctx->delay = -audio_delay;
        }

#ifdef GEKKO
        // a live channel (no length) whose first seconds had video and no
        // sound (Pluto TV: an advert stitched before the programme, user
        // 01/12): the video queued in the meantime was shown first, the
        // picture stayed about 30 s behind the sound and never caught up
        // (the A-V correction takes 10% at a time). The video older than
        // the first sound is dropped; a jump of the times (another
        // timeline, over 120 s) is left alone
        if (mpctx->sh_audio && mpctx->sh_video && mpctx->stream &&
            mpctx->stream->type == STREAMTYPE_STREAM && mpctx->stream->end_pos == 0) {
            double a0 = ds_get_next_pts(mpctx->d_audio);
            double v0 = ds_get_next_pts(mpctx->d_video);
            mp_msg(MSGT_CPLAYER, MSGL_INFO, "wii: start of a live channel: sound %.2f, video %.2f, %d video packets queued\n",
                   a0, v0, mpctx->d_video->packs);
            if (a0 != MP_NOPTS_VALUE && v0 != MP_NOPTS_VALUE && a0 - v0 > 3.0 && a0 - v0 < 120.0) {
                int dropped = 0;
                unsigned char *start;
                double v;
                while ((v = ds_get_next_pts(mpctx->d_video)) != MP_NOPTS_VALUE && v < a0 - 0.1) {
                    if (ds_get_packet(mpctx->d_video, &start) < 0)
                        break;
                    dropped++;
                }
                mp_msg(MSGT_CPLAYER, MSGL_INFO, "wii: %.1f s of video without sound dropped (%d packets), the video starts at %.2f\n",
                       a0 - v0, dropped, v);
            }
        }
#endif

        if (!mpctx->sh_audio) {
            mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_NoSound);
            mp_msg(MSGT_CPLAYER, MSGL_V, "Freeing %d unused audio chunks.\n", mpctx->d_audio->packs);
            ds_free_packs(mpctx->d_audio); // free buffered chunks
            //mpctx->d_audio->id=-2;         // do not read audio chunks
            //uninit_player(INITIALIZED_AO); // close device
        }
        if (!mpctx->sh_video) {
#ifdef GEKKO
	printf("No video - returning control to GUI\n");
	if(controlledbygui == 0)
		controlledbygui=1; // send control to gui
#endif
            mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_Video_NoVideo);
            mp_msg(MSGT_CPLAYER, MSGL_V, "Freeing %d unused video chunks.\n", mpctx->d_video->packs);
            ds_free_packs(mpctx->d_video);
            mpctx->d_video->id = -2;
            //if(!fixed_vo) uninit_player(INITIALIZED_VO);
        }

        if (!mpctx->sh_video && !mpctx->sh_audio) {
#ifdef GEKKO
            if (controlledbygui != 2 && !wii_error)
            {
                // the decoder found no usable data: over the network that is
                // usually a connection that broke while opening (the MP3 of
                // archive.org seen as "unsupported" was cut data, not the codec)
                extern int wii_net_read_errors;
                if (wii_http_status >= 400)
                    wii_error = WII_ERROR_NET;
                else if (wii_net_read_errors)
                    wii_error = WII_ERROR_READ;
                else
                    wii_error = WII_ERROR_NOCODEC;
            }
#endif
            goto goto_next_file;
        }

        //if(demuxer->file_format!=DEMUXER_TYPE_AVI) pts_from_bps=0; // it must be 0 for mpeg/asf!
       // if (force_fps && mpctx->sh_video) {
   //     if (mpctx->sh_video > 28 && mpctx->sh_video < 30) {
          //  vo_fps = mpctx->sh_video->fps = 30 / 1.001;
		//	mpctx->sh_video->fps       = 29.970000000000000000;
	//		vo_fps = mpctx->sh_video->fps       = 29.969999313354492188;
    //        mpctx->sh_video->frametime = 1.0f / mpctx->sh_video->fps;
          //  mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_FPSforced, mpctx->sh_video->fps, mpctx->sh_video->frametime);
      //  }

#ifdef CONFIG_GUI
        if (use_gui) {
            if (!gui(GUI_SET_VIDEO, mpctx->sh_video))
                goto goto_next_file;
            gui(GUI_SET_AUDIO, mpctx->sh_audio);
        }
#endif

        mp_input_set_section(NULL);
        //TODO: add desired (stream-based) sections here
        if (mpctx->stream->type == STREAMTYPE_TV)
            mp_input_set_section("tv");
        if (mpctx->stream->type == STREAMTYPE_DVDNAV)
            mp_input_set_section("dvdnav");

//==================== START PLAYING =======================

        if (mpctx->loop_times > 1)
            mpctx->loop_times--;
        else if (mpctx->loop_times == 1)
            mpctx->loop_times = -1;

        mp_msg(MSGT_CPLAYER, MSGL_INFO, MSGTR_StartPlaying);

        total_time_usage_start = GetTimer();
        audio_time_usage       = 0;
        video_time_usage       = 0;
        vout_time_usage = 0;
#ifdef GEKKO
        wii_hitch_reset = 1; // the time since the last picture of the file before is not a held picture
#endif
        total_frame_cnt = 0;
        drop_frame_cnt  = 0;         // fix for multifile fps benchmark
        play_n_frames   = play_n_frames_mf;
        mpctx->startup_decode_retry = DEFAULT_STARTUP_DECODE_RETRY;

        if (play_n_frames == 0) {
            mpctx->eof = PT_NEXT_ENTRY;
            goto goto_next_file;
        }

#ifdef GEKKO
seek_to_sec = 0;
// the sound of this file for the music player (the drafts: "MP3 \xc2\xb7 320k"):
// copied here, in the player's thread (the GUI never reads sh_audio)
wii_audio_kbps = mpctx->sh_audio && mpctx->sh_audio->i_bps > 0 ? mpctx->sh_audio->i_bps * 8 / 1000 : 0;
wii_audio_codec = mpctx->sh_audio ? WiiCodecName(mpctx->sh_audio->format) : "";
wii_radio = 0;
{ extern volatile int wii_radio_gave_up, wii_radio_put_off; wii_radio_gave_up = 0; wii_radio_put_off = 0; }
wii_radio_wait = 0;
if (!mpctx->sh_video && mpctx->sh_audio && mpctx->stream && mpctx->stream->type == STREAMTYPE_STREAM &&
    mpctx->stream->end_pos <= 0 && wii_is_web(fileplaying) && !wii_hls_active && stream_cache_size > 0)
{
	// a live radio: its own reserve, in seconds of sound (docs/NETWORK.md)
	wii_radio = 1;
	wii_radio_rate = mpctx->sh_audio->i_bps > 1000 ? mpctx->sh_audio->i_bps : 16000; // 128 kbit/s if unknown
	wii_radio_wait = wii_radio_reserve_sec; // the main loop waits for it first
	printf("radio: %d kbit/s, reserve %d s before playing\n", (int)(wii_radio_rate * 8 / 1000), wii_radio_reserve_sec);
}
if (mpctx->sh_video)
{
	stream_cache_min_percent=orig_stream_cache_min_percent;
	stream_cache_seek_min_percent=orig_stream_cache_seek_min_percent;

	if(wii_is_internet(fileplaying) || strncmp(fileplaying,"mms:",4) == 0) // DLNA: like files (fix317)
	{
		stream_cache_min_percent=online_stream_cache_min_percent;
		stream_cache_seek_min_percent=5;
	}
	else if(strncmp(fileplaying,"dvd:",4) != 0 && strncmp(fileplaying,"dvdnav:",7) != 0)
	{
		seek_to_sec = load_restore_point(fileplaying, partitionlabelplaying) - 8;
		// a restore point in the first half minute is not worth a seek: the
		// start was heard twice (seek over the network: frozen picture,
		// "Loading", then the same seconds again)
		if(seek_to_sec < 22 || seek_to_sec+120 > demuxer_get_time_length(mpctx->demuxer))
			seek_to_sec = 0;
	}

//OSD is not used
	force_load_font = 0;
/*
	if (!vo_font || !sub_font || prev_dxs != mpctx->sh_video->disp_w || prev_dys != mpctx->sh_video->disp_h)
	{
	
	    force_load_font = 0;
		load_font_ft(mpctx->sh_video->disp_w, mpctx->sh_video->disp_h, &vo_font, font_name, osd_font_scale_factor);
		prev_dxs = mpctx->sh_video->disp_w; prev_dys = mpctx->sh_video->disp_h;

		if (mpctx->set_of_sub_size > 0)
		{
			if (sub_font_name && strcmp(sub_font_name,font_name))
				load_font_ft(prev_dxs, prev_dys, &sub_font, sub_font_name, text_font_scale_factor);
			else
			{
				if(text_font_scale_factor==osd_font_scale_factor)
					sub_font = vo_font;
				else
				load_font_ft(prev_dxs, prev_dys, &sub_font, font_name, text_font_scale_factor);
		}
		}
		else
			sub_font = vo_font;
		}
		*/
	}
#endif

        // Restore Points: jump there before playing, so the file starts at
        // the right place (the "dumb" way, jumping after the first frames,
        // is kept only for AVI, where the early seek misbehaved: with it the
        // first seconds were heard, then a frozen picture during the jump)
        if (seek_to_sec && (!useDumbRP || mpctx->demuxer->file_format != DEMUXER_TYPE_AVI)) {
            seek(mpctx, seek_to_sec, SEEK_ABSOLUTE);
            end_at.pos += seek_to_sec;
            new_load = false; // done: no second jump after the first frames
        }

#ifdef CONFIG_DVDNAV
        mp_dvdnav_context_free(mpctx);
        if (mpctx->stream->type == STREAMTYPE_DVDNAV) {
            mp_dvdnav_read_wait(mpctx->stream, 0, 1);
            mp_dvdnav_cell_has_changed(mpctx->stream, 1);
        }
#endif

#ifdef GEKKO

mpctx->osd_function=OSD_PLAY;
playing_file=true;
// opening given up with B while the file was being opened (slow server): the
// menu has the screen again and draws its window. Playing now would draw from
// this thread too and both hang (opening another file then waited for ever).
// playing_file first: from here on Player_CancelOpening() no longer cancels,
// so either the menu sees the file playing or this sees the stop
if(controlledbygui == 2)
{
	printf("player: opening cancelled before playback, file closed\n");
	mpctx->eof = 1;
	goto goto_next_file;
}
HeapCheck("playback starts");
wii_hide_loading(); // the file is open: the buffering popup takes over if needed
wii_last_was_video = (mpctx->sh_video != NULL);
if(wii_end_film_ms)
{
	// changing to the next/previous file took long: keep what happened
	unsigned took = GetTimerMS() - wii_end_film_ms;
	wii_end_film_ms = 0;
	if(took > 5000)
	{
		extern void SaveDebugLog(const char *reason, const char *file);
		char why[80];
		snprintf(why, sizeof(why), "slow change to the next file: %u.%u s", took / 1000, (took % 1000) / 100);
		SaveDebugLog(why, filename);
	}
}
pause_low_cache=0;
mpctx->eof=0;

GetRelativeTime();
total_time_usage_start=GetTimer();

// Audio and video start together: no sound before the first picture is
// ready. Changing to the next video over the network, the sound started
// while the picture stayed on the last frame of the previous video, then
// the frames came late and were dropped until the cache ran dry.
wii_av_hold = (mpctx->sh_video && mpctx->sh_audio);
wii_av_hold_frames = -1;
wii_av_hold_ms = GetTimerMS();
wii_file_start_ms = wii_av_hold_ms;

// Delay here, fixes slowdown when loading video from slow SD cards
//	if(delay_load && !strncmp(fileplaying,"sd",2)) {
//		sleep(2);
//		delay_load = false;
//	}
#endif

        while (!mpctx->eof) {
            float aq_sleep_time = 0;

            if (dvd_last_chapter > 0) {
                int cur_chapter = demuxer_get_current_chapter(mpctx->demuxer);
                if (cur_chapter != -1 && cur_chapter + 1 > dvd_last_chapter)
                    goto goto_next_file;
            }

#ifdef GEKKO
            {
                // refused free() calls (heapcheck.c): the GUI thread, which
                // writes them otherwise, is stopped during a video (fix148)
                extern void HeapLogBadFrees(void);
                static unsigned last_bad_log = 0;
                unsigned now_ms = (unsigned)GetTimerMS();
                if(now_ms - last_bad_log > 2000) {
                    last_bad_log = now_ms;
                    HeapLogBadFrees();
                }
            }
            wii_guard(); // stop before a freeze or a crash (fix297)
            wii_late_sub_poll(); // the subtitles of a list, when they arrive (fix560)
#endif
            if (!mpctx->sh_audio && mpctx->d_audio->sh) {
                mpctx->sh_audio     = mpctx->d_audio->sh;
                mpctx->sh_audio->ds = mpctx->d_audio;
                reinit_audio_chain();
            }

/*========================== PLAY AUDIO ============================*/

            if (mpctx->sh_audio && !wii_av_hold) {
                unsigned int ta = GetTimer();
                int filled = fill_audio_out_buffers();
                wii_audio_us += (unsigned int)(GetTimer() - ta);
                if (!filled)
                    // at eof, all audio at least written to ao
                    if (!mpctx->sh_video)
                        mpctx->eof = PT_NEXT_ENTRY;
            }

            if (!mpctx->sh_video) {
                // handle audio-only case:
                double a_pos = 0;
                // sh_audio can be NULL due to video stream switching
                // TODO: handle this better
                if (mpctx->sh_audio)
                    a_pos = playing_audio_pts(mpctx->sh_audio, mpctx->d_audio, mpctx->audio_out);

                if (!quiet)
                    print_status(a_pos, 0, 0);

                if (is_at_end(mpctx, &end_at, a_pos))
                    mpctx->eof = PT_NEXT_ENTRY;
                update_subtitles(NULL, a_pos, mpctx->d_sub, 0);
                update_osd_msg();
            } else {
                int frame_time_remaining = 0;
                int blit_frame = 1;
                // skip timing after seek
                int skip_timing = mpctx->startup_decode_retry > 0;

/*========================== PLAY VIDEO ============================*/

                vo_pts = mpctx->sh_video->timer * 90000.0;
                vo_fps = mpctx->sh_video->fps;

                if (!mpctx->num_buffered_frames) {
                    double frame_time = update_video(&blit_frame);
                    while (!blit_frame && mpctx->startup_decode_retry > 0) {
                        double delay = mpctx->delay;
                        // these initial decode failures are probably due to codec delay,
                        // ignore them and also their probably nonsense durations
                        update_video(&blit_frame);
                        mpctx->delay = delay;
                        mpctx->startup_decode_retry--;
                    }
                    mpctx->startup_decode_retry = 0;
                    mp_dbg(MSGT_AVSYNC, MSGL_DBG2, "*** ftime=%5.3f ***\n", frame_time);
                    if (mpctx->sh_video->vf_initialized < 0) {
                        mp_msg(MSGT_CPLAYER, MSGL_FATAL, MSGTR_NotInitializeVOPorVO);
                        mpctx->eof = 1;
                        goto goto_next_file;
                    }
                    if (frame_time < 0) {
                        // if we have no more video, sleep some arbitrary time
                        frame_time = 1.0 / 20.0;
                        // only stop playing when audio is at end as well
                        if (!mpctx->sh_audio || mpctx->d_audio->eof)
                            mpctx->eof = 1;
#ifdef GEKKO
                        // The video is over (the demuxer has no more video
                        // data) and only sound is left: end the file now, the
                        // way the next button does. Some MP4s have ~40 s of
                        // sound (the credits) after their last picture; played
                        // to the end that way, the next file showed no picture
                        // at all (frozen, then restarted), while ending it with
                        // the next button mid-video always worked (MLO 01x08).
                        else if (mpctx->d_video && mpctx->d_video->eof && !wii_skip_request)
                        {
                            printf("wii: video over at %.1f s, only sound left: ending the file\n",
                                demuxer_get_current_time(mpctx->demuxer));
                            wii_skip_request = 1; // handled below, like the next button
                        }
#endif
                    } else {
                        // might return with !eof && !blit_frame if !correct_pts
                        mpctx->num_buffered_frames += blit_frame;
                        mpctx->time_frame += frame_time / playback_speed; // for nosound
#ifdef GEKKO
                        if (blit_frame) { // a picture: the guard starts over (fix297)
                            wii_pictures++;
                            wii_vbuf_fail_mark = wii_vbuf_fail;
                        }
#endif
                    }
                }
#ifdef GEKKO
                // the first picture is ready (or none came in 5 s): sound may start
                // (with a restore point to jump to: after the jump, so the
                // first seconds are not heard before it)
                if (wii_av_hold && ((wii_av_hold_frames >= 0 ? (mpctx->sh_video && mpctx->sh_video->num_frames_decoded > 0) :
                    (mpctx->num_buffered_frames > 0 &&
                    !(seek_to_sec && new_load && useDumbRP))) || mpctx->eof ||
                    (unsigned)GetTimerMS() - wii_av_hold_ms > (wii_av_hold_frames >= 0 ? 5000u : 15000u)))
                {
                    if (wii_av_hold_frames >= 0) {
                        printf("dvdnav: the film's first picture after %u ms: sound and picture start\n",
                               (unsigned)GetTimerMS() - wii_av_hold_ms);
                        wii_dvdnav_align_start();
                    }
                    wii_av_hold_frames = -1;
                    wii_av_hold = 0;
                    {
                        extern int WiiDebugLevel(void);
                        if(WiiDebugLevel() == 4)
                        {
                            extern void SaveDebugLog(const char *reason, const char *file);
                            SaveDebugLog("video started (diagnostics): first picture ready", filename);
                        }
                    }
                    mpctx->time_frame = 0;
                    (void)GetRelativeTime(); // the wait is not lateness
                    waitLag = 24;            // and no frame dropping in the first second
                }
#endif

// ==========================================================================

//    current_module="draw_osd";
//    if(vo_config_count) mpctx->video_out->draw_osd();

#ifdef CONFIG_GUI
                if (use_gui)
                    gui(GUI_HANDLE_EVENTS, 0);
#endif

                current_module = "vo_check_events";
                if (vo_config_count)
                    mpctx->video_out->check_events();

#ifdef CONFIG_X11
                if (stop_xscreensaver) {
                    current_module = "stop_xscreensaver";
                    xscreensaver_heartbeat();
                }
#endif

#ifndef GEKKO
                if (heartbeat_cmd) {
                    static unsigned last_heartbeat;
                    unsigned now = GetTimerMS();
                    if (now - last_heartbeat > 30000) {
                        last_heartbeat = now;
                        system(heartbeat_cmd);
                    }
                }
#endif
                if (!skip_timing)
                    frame_time_remaining = sleep_until_update(&mpctx->time_frame, &aq_sleep_time);
                wii_frame_waits_log(frame_time_remaining);
                

//====================== FLIP PAGE (VIDEO BLT): =========================
                if (!edl_needs_reset) {
                    current_module = "flip_page";
                    if (!frame_time_remaining && blit_frame) {
                        u64 t2 = GetTimer();

						//og code
						//if (vo_config_count)
							//mpctx->video_out->flip_page();
                        if (vo_config_count) {
							mpctx->video_out->flip_page();
							// 60fps duplication setting.
							//if (dup_frames == 1 && mpctx->sh_video->fps > 28 && mpctx->sh_video->fps < 31)
								//mpctx->video_out->flip_page();
						}
                        mpctx->num_buffered_frames--;

                        vout_time_usage += (GetTimer() - t2) * 0.000001;
                        wii_hitch_frame();
                    }
                }
//====================== A-V TIMESTAMP CORRECTION: =========================

                adjust_sync_and_print_status(frame_time_remaining, mpctx->time_frame);

//============================ Auto QUALITY ============================

                /*Output quality adjustments:*/
                if (auto_quality > 0) {
                    current_module = "autoq";
                    //float total=0.000001f * (GetTimer()-aq_total_time);
                    //if(output_quality<auto_quality && aq_sleep_time>0.05f*total)
                    if (output_quality < auto_quality && aq_sleep_time > 0)
                        ++output_quality;
                    else
                    //if(output_quality>0 && aq_sleep_time<-0.05f*total)
                    if (output_quality > 1 && aq_sleep_time < 0)
                        --output_quality;
                    else if (output_quality > 0 && aq_sleep_time < -0.050f) // 50ms
                        output_quality = 0;
                    //printf("total: %8.6f  sleep: %8.6f  q: %d\n",(0.000001f*aq_total_time),aq_sleep_time,output_quality);
                    set_video_quality(mpctx->sh_video, output_quality);
                }

                if (play_n_frames >= 0 && !frame_time_remaining && blit_frame) {
                    --play_n_frames;
                    if (play_n_frames <= 0)
                        mpctx->eof = PT_NEXT_ENTRY;
                }

                if (!frame_time_remaining && is_at_end(mpctx, &end_at,
                                                       mpctx->sh_video->pts))
                    mpctx->eof = PT_NEXT_ENTRY;
            } // end if(mpctx->sh_video)

#ifdef CONFIG_DVDNAV
            if (mpctx->stream->type == STREAMTYPE_DVDNAV) {
                // do not clobber subtitles; in a disc's menu the chosen
                // button is lit anyway (user 05/12: a disc with subtitles
                // never showed which button was chosen)
                extern bool wiiInDVDMenu();
                // the film with subtitles: the box of the menu goes away
                // (user 05/12: it stayed over the film)
                static int nav_box_shown;
                static nav_highlight_t last_hl; // the box: drawn again only when it changes (user 07/12: slow menu)
                if (wiiInDVDMenu()) {
                    nav_box_shown = 1;
                    wii_menu_sub_take(mpctx); // the picture of its buttons
                    wii_menu_no_sound(mpctx, 0);
                } else
                    wii_menu_sub_leave(mpctx);
                if (!wiiInDVDMenu() && nav_box_shown && mp_dvdnav_number_of_subs(mpctx->stream)) {
                    nav_box_shown = 0;
                    memset(&last_hl, 0, sizeof(last_hl));
                    osd_set_nav_box(0, 0, 0, 0);
                    vo_osd_changed(OSDTYPE_DVDNAV);
                }
                if (!mp_dvdnav_number_of_subs(mpctx->stream) || wiiInDVDMenu()) {
                nav_highlight_t hl;
                mp_dvdnav_get_highlight(mpctx->stream, &hl);
                // in a menu: the disc's picture of its buttons, in its own
                // colours (vo_gekko.c); the box only when the chosen button
                // shows nothing of its own there (user 08/12: a crooked
                // button in a box, one could not tell which was chosen)
                if (wiiInDVDMenu()) {
                    // between two menus (a button pressed) the disc's picture
                    // is away for a moment: no box then, only if it stays
                    // away (user 08/12: the box flashed at every press)
                    static unsigned none_since;
                    unsigned int serial;
                    unsigned int *clut = mp_dvdnav_spu_clut_now(mpctx->stream, &serial);
                    int lit;
                    wii_menu_spu_highlight(hl.palette, hl.sx, hl.sy, hl.ex, hl.ey, clut, serial);
                    lit = wii_menu_spu_update();
                    if (lit == 0 && hl.pressed) {
                        // the disc's "pressed" colours show nothing: the
                        // "chosen" ones stay on
                        wii_menu_spu_highlight(hl.palette_chosen, hl.sx, hl.sy, hl.ex, hl.ey, clut, serial);
                        lit = wii_menu_spu_update();
                    }
                    // also not lit for a moment: entering a new menu, the
                    // old picture with the new button's colours shows
                    // nothing (user 09/12, SpongeBob's episodes: the white
                    // box first, then the disc's own) - the box only if it
                    // stays so
                    if (lit <= 0) {
                        unsigned now = GetTimerMS();
                        if (!none_since)
                            none_since = now ? now : 1;
                        if (now - none_since < 1500)
                            lit = 1; // not yet: no box
                    } else
                        none_since = 0;
                    if (lit != 0)
                        hl.sx = hl.sy = hl.ex = hl.ey = 0; // lit by the disc (or not yet known): no box
                }
                if (wiiInDVDMenu() || !vo_spudec || !spudec_apply_palette_crop(vo_spudec, hl.palette, hl.sx, hl.sy, hl.ex, hl.ey)) {
                    if (hl.sx != last_hl.sx || hl.sy != last_hl.sy || hl.ex != last_hl.ex || hl.ey != last_hl.ey) {
                        last_hl = hl;
                        osd_set_nav_box(hl.sx, hl.sy, hl.ex, hl.ey);
                        vo_osd_changed(OSDTYPE_DVDNAV);
                    }
                } else {
                    osd_set_nav_box(0, 0, 0, 0);
                    vo_osd_changed(OSDTYPE_DVDNAV);
                    vo_osd_changed(OSDTYPE_SPU);
                }
                }

                if (mp_dvdnav_stream_has_changed(mpctx->stream)) {
                    double ar = -1.0;
                    // clear highlight
                    if (vo_spudec)
                        spudec_apply_palette_crop(vo_spudec, 0, 0, 0, 0, 0);
                    if (mpctx->sh_video &&
                        stream_control(mpctx->demuxer->stream,
                                       STREAM_CTRL_GET_ASPECT_RATIO, &ar)
                        != STREAM_UNSUPPORTED)
                        mpctx->sh_video->stream_aspect = ar;
                }
            }
#endif

//============================ Handle PAUSE ===============================

            current_module = "pause";

#ifdef GEKKO
	if(wii_dvd_scene_request) // a DVD's scene / episode from the bar
	{
		int dir = wii_dvd_scene_request;
		wii_dvd_scene_request = 0;
		wii_dvd_scene(mpctx, dir);
	}
	wii_dvd_scene_tick(mpctx);
	if(wii_skip_request) // next/previous video requested from the GUI
	{
		int asked = wii_skip_request == 2; // the user's, not the end of the pictures
		wii_skip_request = 0;
		// asked by the user, the file ends for good: no repeat (Flipnotes,
		// Next Video = Loop, A-B) starts it again (user 02/12: it started
		// again with "Loading..." and the bar left on the screen)
		if(asked)
		{
			mpctx->loop_times = -1;
			loop_tm = 0;
		}
		// "Loading..." only if another file comes: a file that repeats goes
		// on by itself and nobody would take the window away (the end of a
		// Flipnote's pictures, its sound still playing)
		int repeats = mpctx->loop_times >= 0 || (loop_tm > 0 && (loop_st_point != 0 || loop_ed_point != 0));
		// at once, drawn by this thread (the redraw thread starts only once
		// this file is closed: two threads must never draw at the same time)
		if(!repeats && menuMode && mpctx->video_out && vo_config_count)
		{
			ShowStatusPopup("Loading...", NULL);
			DrawMPlayer();
			wii_loading_shown = 1;
		}
		mpctx->eof = 1;
	}
	//low cache
	// a TV channel (HLS, fix272): the server only has the last pieces (a few
	// seconds), far less than 6% of the cache: the channel paused for
	// "Buffering" again and again (Pluto TV, audio far ahead). There only an
	// almost empty cache pauses
	if(wii_test_hang) // test build: a read that never returns, until the stop or the supervisor's kick
	{
		printf("[TEST] MPlayer hangs (no frames)\n");
		while(wii_test_hang) // only the supervisor's kick ends it (stream.c)
			usleep(100000);
		wii_test_hang = 0;
		printf("[TEST] MPlayer goes on\n");
	}
	// the wait drawn inside a read (wii_net_wait_tick) is over: its popup goes
	if (wii_net_popup_up && NetRetryShowing() == NET_WAIT_NONE)
	{
		wii_net_popup_up = 0;
		PlayerNetState(PLAYER_NET_OK, 0);
		if(wii_mplayer_draws())
			ShowStatusPopup(NULL, NULL);
	}
	// a live radio (docs/NETWORK.md): about 1 s of sound left (6% of the cache
	// was a minute of it), a pause until twice the reserve is in
	if (wii_radio && mpctx->osd_function != OSD_PAUSE && cache_fill_status >= 0.0 &&
	    (wii_radio_wait || cache_fill_status * stream_cache_size * 1024.0f / 100.0f < wii_radio_rate))
	{
		if(!wii_radio_wait) // not the start: the reserve ran out
		{
			wii_radio_wait = wii_radio_reserve_sec * 2;
			printf("radio: reserve empty, buffering %d s\n", wii_radio_wait);
		}
		pause_low_cache=1;
		mpctx->osd_function = OSD_PAUSE;
	}
	else if (!wii_radio && mpctx->osd_function != OSD_PAUSE && stream_cache_size > 0.0 && stream_cache_min_percent> 1.0 &&
	    cache_fill_status < (wii_hls_active ? WII_HLS_LOW_PERCENT : 6.0) && cache_fill_status>=0.0)
	{
		pause_low_cache=1;
		mpctx->osd_function = OSD_PAUSE;
	}
	else if (mpctx->osd_function == OSD_PAUSE)
	{ 
	  if(pause_low_cache)
	  {
			pause_low_cache=0;
	   		mpctx->was_paused = 1;
	   		low_cache_loop();
	  }
	  else if(pause_gui)
	  {
	  	pause_gui=0;
	  	mpctx->was_paused = 1;
	  	PauseAndGotoGUI();
	  }
	  else
	  {
	  	mpctx->was_paused = 1;
	  	pause_loop();
	  }
    }
#else
            if (mpctx->osd_function == OSD_PAUSE) {
                mpctx->was_paused = 1;
                pause_loop();
            }
#endif
            // handle -sstep
            if (step_sec > 0) {
                mpctx->osd_function = OSD_FFW;
                rel_seek_secs      += step_sec;
            }

            edl_update(mpctx);

//================= Keyboard events, SEEKing ====================

#ifdef GEKKO
            if(controlledbygui==2) // new film - we have to exit
                mpctx->eof=1;
#endif

            current_module = "key_events";

            {
                mp_cmd_t *cmd;
                int brk_cmd = 0;
                while (!brk_cmd && (cmd = mp_input_get_cmd(0, 0, 0)) != NULL) {
                    brk_cmd = run_command(mpctx, cmd);
                    if (cmd->id == MP_CMD_EDL_LOADFILE) {
                        free(edl_filename);
                        edl_filename = strdup(cmd->args[0].v.s);
                        if (edl_filename)
                            edl_loadfile();
                        else
                            mp_msg(MSGT_CPLAYER, MSGL_ERR, MSGTR_EdlOutOfMemFile,
                                   cmd->args[0].v.s);
                    }
                    mp_cmd_free(cmd);
                    if (brk_cmd == 2)
                        goto goto_enable_cache;
                }
            }
            mpctx->was_paused = 0;

			//THP can't loop, this will play the next video.
			if (thp_vid)
				mpctx->loop_times = -1;

			if(wiiTiledAuto && mpctx->sh_video) {
				if(mplayerwidth > 640 && mpctx->sh_video->aspect < 1.6f && CONF_GetAspectRatio() == CONF_ASPECT_16_9)
					wiiTiledRender = true;
			}
#if 0
			if(mpctx->sh_video && mpctx->eof == 1 && strncmp(filename, "http://archive.", 15) == 0) {
				//mpctx->eof = 0;
				//This workaround allows videos to reconnect after idling for too long.
				//But it also might cause the video to skip forward by some 20 secs.
				
				if(http_hack) {
					seek_2_sec = demuxer_get_time_length(mpctx->demuxer);
					http_hack = 0;
				}
				if((demuxer_get_current_time(mpctx->demuxer)+5) < seek_2_sec && !http_block) {
					wiiSeek(demuxer_get_current_time(mpctx->demuxer)+5, 2);
				//	wiiSeek(demuxer_get_current_time(mpctx->demuxer)-5, 2);
					
					mpctx->eof = 0;
				}
			}
#endif
			//helps play more audio that gets cutoff by eof
			if(mpctx->eof == 1)
				//usleep(465000);
				usleep(550000);
			
			int loop_mode = 0; //1=end point supported
			if(loop_ed_point != 0) {
				double pts = playing_audio_pts(mpctx->sh_audio, mpctx->d_audio, mpctx->audio_out);
				int pts_secs = pts;
				pts_secs %= 60;
				if(pts > loop_ed_point)
					mpctx->eof = 1;
				loop_mode = 1;
			}
			
            /* Looping. */
            if ((mpctx->eof == 1 && mpctx->loop_times >= 0) || (mpctx->eof == 1 && loop_tm > 0 &&
														(loop_st_point != 0 || loop_ed_point != 0))) {
                mp_msg(MSGT_CPLAYER, MSGL_V, "loop_times = %d, eof = %d\n", mpctx->loop_times, mpctx->eof);
				
				if(loop_tm > 0)
					--loop_tm;
				
				if(loop_mode == 1 && loop_ed_point != 0) {
					seek_to_sec = loop_st_point;
					if(loop_tm == 0) //don't end on the endpoint
						loop_ed_point = 0;
					loop_mode = 0;
					if(loop_tm < 1)
						loop_st_point = 0;
				} else if(loop_st_point != 0) {
					seek_to_sec = loop_st_point;
					if(loop_tm < 1)
						loop_st_point = 0;
					loop_mode = 0;
				}
				
                if (mpctx->loop_times > 1)
                    mpctx->loop_times--;
                else if (mpctx->loop_times == 1)
                    mpctx->loop_times = -1;
                play_n_frames = play_n_frames_mf;
                mpctx->eof    = 0;
                abs_seek_pos  = SEEK_ABSOLUTE;
                rel_seek_secs = seek_to_sec;
                loop_seek     = 1;
            }

            if (rel_seek_secs || abs_seek_pos) {
                if (seek(mpctx, rel_seek_secs, abs_seek_pos) >= 0) {
                    // Set OSD:
                    if (!loop_seek) {
                        if (!edl_decision)
                            set_osd_bar(0, "Position", 0, 100, demuxer_get_percent_pos(mpctx->demuxer));
                    }
                }

                rel_seek_secs = 0;
                abs_seek_pos  = 0;
                loop_seek     = 0;
                edl_decision  = 0;
            }

#ifdef CONFIG_GUI
            if (use_gui) {
                gui(GUI_HANDLE_EVENTS, 0);
                if (mpctx->demuxer->file_format == DEMUXER_TYPE_AVI && mpctx->sh_video && mpctx->sh_video->video.dwLength > 2) {
                    // get pos from frame number / total frames
                    guiInfo.Position = (float)mpctx->d_video->pack_no * 100.0f / mpctx->sh_video->video.dwLength;
                } else {
                    guiInfo.Position = demuxer_get_percent_pos(mpctx->demuxer);
                }
                if (mpctx->sh_video)
                    guiInfo.ElapsedTime = mpctx->sh_video->pts;
                else if (mpctx->sh_audio)
                    guiInfo.ElapsedTime = playing_audio_pts(mpctx->sh_audio, mpctx->d_audio, mpctx->audio_out);
                guiInfo.RunningTime = demuxer_get_time_length(mpctx->demuxer);
                gui(GUI_SET_MIXER, 0);
                gui(GUI_REDRAW, 0);
                if (guiInfo.Playing == GUI_STOP)
                    break;                  // STOP
                if (guiInfo.Playing == GUI_PAUSE)
                    mpctx->osd_function = OSD_PAUSE;
                if (guiInfo.NewPlay)
                    goto goto_next_file;
#ifdef CONFIG_DVDREAD
                if (mpctx->stream->type == STREAMTYPE_DVD) {
                    dvd_priv_t *dvdp = mpctx->stream->priv;
                    guiInfo.Chapter = dvd_chapter_from_cell(dvdp, guiInfo.Track - 1, dvdp->cur_cell) + 1;
                }
#endif
            }
#endif /* CONFIG_GUI */
        } // while(!mpctx->eof)

        mp_msg(MSGT_GLOBAL, MSGL_V, "EOF code: %d  \n", mpctx->eof);

#ifdef CONFIG_DVBIN
        if (mpctx->dvbin_reopen) {
            mpctx->eof = 0;
            uninit_player(INITIALIZED_ALL - (INITIALIZED_GUI | INITIALIZED_STREAM | INITIALIZED_INPUT | INITIALIZED_GETCH2 | (fixed_vo ? INITIALIZED_VO : 0)));
            cache_uninit(mpctx->stream);
            mpctx->dvbin_reopen = 0;
            goto goto_enable_cache;
        }
#endif
    }

goto_next_file:  // don't jump here after ao/vo/getch initialization!

    mp_msg(MSGT_CPLAYER, MSGL_INFO, "\n");
#ifdef GEKKO
    // diagnostics (Full): how each video ended, with the messages before it
    {
        extern int WiiDebugLevel(void);
        if(WiiDebugLevel() == 4 && mpctx->sh_video && mpctx->demuxer)
        {
            extern void SaveDebugLog(const char *reason, const char *file);
            char why[120];
            snprintf(why, sizeof(why), "video ended (diagnostics): eof %d at %.1f of %.1f s, skip %d",
                mpctx->eof, demuxer_get_current_time(mpctx->demuxer),
                demuxer_get_time_length(mpctx->demuxer), wii_skip_request);
            SaveDebugLog(why, filename);
        }
    }
#endif

    if (benchmark) {
        double tot = video_time_usage + vout_time_usage + audio_time_usage;
        double total_time_usage;
        total_time_usage_start = GetTimer() - total_time_usage_start;
        total_time_usage       = (float)total_time_usage_start * 0.000001;
        mp_msg(MSGT_CPLAYER, MSGL_INFO, "\nBENCHMARKs: VC:%8.3fs VO:%8.3fs A:%8.3fs Sys:%8.3fs = %8.3fs\n",
               video_time_usage, vout_time_usage, audio_time_usage,
               total_time_usage - tot, total_time_usage);
        if (total_time_usage > 0.0)
            mp_msg(MSGT_CPLAYER, MSGL_INFO, "BENCHMARK%%: VC:%8.4f%% VO:%8.4f%% A:%8.4f%% Sys:%8.4f%% = %8.4f%%\n",
                   100.0 * video_time_usage         / total_time_usage,
                   100.0 * vout_time_usage          / total_time_usage,
                   100.0 * audio_time_usage         / total_time_usage,
                   100.0 * (total_time_usage - tot) / total_time_usage,
                   100.0);
        if (total_frame_cnt && frame_dropping)
            mp_msg(MSGT_CPLAYER, MSGL_INFO, "BENCHMARKn: disp: %d (%3.2f fps)  drop: %d (%d%%)  total: %d (%3.2f fps)\n",
                   total_frame_cnt - drop_frame_cnt,
                   (total_time_usage > 0.5) ? ((total_frame_cnt - drop_frame_cnt) / total_time_usage) : 0,
                   drop_frame_cnt,
                   100 * drop_frame_cnt / total_frame_cnt,
                   total_frame_cnt,
                   (total_time_usage > 0.5) ? (total_frame_cnt / total_time_usage) : 0);
    }
#ifdef GEKKO
playing_file=false;
new_load = true; // hack for avi seek
thp_vid=false;
loop_st_point = 0;
loop_ed_point = 0; //for ADX loops
monospaced=0; // Go back to original font
static vu32* const _vigReg = (vu32*)0xCC002030;
if(*_vigReg == 0x100101AE)
	*_vigReg = 0x110701AE; //0x1001(30fps) go back to 480i60
else if(*_vigReg == 0x10010001)
	*_vigReg = 0x120E0001; //0x1001(30fps) go back to 480p60
halve_fps=true;
http_hack = 1;
guiDelay = 1;
//use_nocorrect = 0;
http_block = false;
// This way it only affects the video when it ends
// and avoids a flicker when loading a new file.
if(vmode->fbWidth == 720)
  SetMplTiledOff();
if(sync_interlace > 0)
  SetInterlaceOff();
sync_interlace = 0;

//if (controlledbygui == 0) // If using 576p it causes the TV to display info each time a video has ended.
  //   VIDEO_SetBlack(TRUE);
DisableVideoImg();
save_restore_point(fileplaying, partitionlabelplaying);
end_film_error=stream_error(mpctx->stream);
// a network file ended by read errors (server or the Wii's own network gone,
// the cache gave up): say so instead of closing without a word (fix301)
// a lost connection given up by the network manager's rule (netretry.cpp):
// the network or the internet missing for 10 minutes, or the server not
// answering for 1 minute. Never the next file after it (the user, 18/11)
{
	extern volatile int wii_radio_gave_up; // stream.c
	extern volatile int wii_net_gave_up;   // stream.c: NET_RETRY_NO_NETWORK / NET_RETRY_NO_SERVER
	if(wii_net_gave_up && wii_error == 0)
	{
		mp_msg(MSGT_CPLAYER, MSGL_WARN, "wii: the connection was given up (%s), stopped\n",
			wii_net_gave_up == NET_RETRY_NO_NETWORK ? "no network for 10 minutes" : "the server did not answer for 1 minute");
		wii_error = WII_ERROR_NET;
		// "The connection was lost for 10 minutes..." / "The server did not answer..." (menu_errors.cpp)
		wii_net_error = wii_net_gave_up == NET_RETRY_NO_NETWORK ? WII_NET_LOST : WII_NET_NO_ANSWER;
		wii_http_status = 0;
	}
	wii_radio_gave_up = 0;
	wii_net_gave_up = 0;
}
if(end_film_error > 0 && wii_error == 0 && wii_is_network_file())
{
	mp_msg(MSGT_CPLAYER, MSGL_WARN, "wii: the file ended after %d read errors from the network\n", end_film_error);
	wii_error = WII_ERROR_NET;
	wii_net_error = WII_NET_NO_ANSWER; // "The server did not answer..." (menu_errors.cpp)
	wii_http_status = 0;
}
if(wii_error == WII_ERROR_RESOLUTION || wii_error == WII_ERROR_TOO_SLOW || wii_error == WII_ERROR_LOST || wii_error == WII_ERROR_NOMEM ||
   wii_error == WII_ERROR_NET)
	end_film_error=1; // don't auto-play the next video, go back to the GUI and show why
wii_slow_since = 0;
printf("mplayer: end film. UNINIT. err: %i\n",stream_error(mpctx->stream));
{ extern volatile int wii_stream_closing; wii_stream_closing = 1; } // no reconnections from now on
wii_end_film_ms = GetTimerMS(); // to measure how long the change to the next file takes

{
	// no redrawing while the player tears the file down
	int anim_was_on = wii_anim_run;
	wii_anim_stop();
	HeapCheck("end film, before uninit");
	uninit_player(INITIALIZED_ALL);
	HeapCheck("after uninit_player");
	if(anim_was_on || wii_loading_shown)
		wii_anim_run = 1; // next/previous: keep it moving while the next file opens
}
//uninit_player(INITIALIZED_ALL-(INITIALIZED_DEMUXER+INITIALIZED_INPUT+INITIALIZED_VCODEC+INITIALIZED_GETCH2+INITIALIZED_GUI+(fixed_vo?INITIALIZED_VO:0)));
//uninit_player(INITIALIZED_ALL-(INITIALIZED_INPUT+INITIALIZED_GETCH2));

if(mpctx->set_of_sub_size > 0) {
    current_module="sub_free";
    for(i = 0; i < mpctx->set_of_sub_size; ++i) {
        sub_free(mpctx->set_of_subtitles[i]);
        mpctx->set_of_subtitles[i] = NULL;
#ifdef CONFIG_ASS
        if(mpctx->set_of_ass_tracks[i])
            ass_free_track( mpctx->set_of_ass_tracks[i] );
        mpctx->set_of_ass_tracks[i] = NULL;
#endif
    }
    mpctx->set_of_sub_size = 0;
    mpctx->set_of_sub_pos = -1;
}
vo_sub_last = vo_sub=NULL;
subdata=NULL;
#ifdef CONFIG_ASS
ass_track = NULL;
if(ass_library)
    ass_clear_fonts(ass_library);
#endif
//remove_subtitles();
if (controlledbygui == 0)
     VIDEO_SetBlack(FALSE);
goto play_next_file;
#else

    // time to uninit all, except global stuff:
    uninit_player(INITIALIZED_ALL - (INITIALIZED_GUI + INITIALIZED_INPUT + (fixed_vo ? INITIALIZED_VO : 0)));

    if (mpctx->eof == PT_NEXT_ENTRY || mpctx->eof == PT_PREV_ENTRY) {
        mpctx->eof = mpctx->eof == PT_NEXT_ENTRY ? 1 : -1;
        if (play_tree_iter_step(mpctx->playtree_iter, mpctx->play_tree_step, 0) == PLAY_TREE_ITER_ENTRY) {
            mpctx->eof = 1;
        } else {
            play_tree_iter_free(mpctx->playtree_iter);
            mpctx->playtree_iter = NULL;
        }
        mpctx->play_tree_step = 1;
    } else if (mpctx->eof == PT_UP_NEXT || mpctx->eof == PT_UP_PREV) {
        mpctx->eof = mpctx->eof == PT_UP_NEXT ? 1 : -1;
        if (mpctx->playtree_iter) {
            if (play_tree_iter_up_step(mpctx->playtree_iter, mpctx->eof, 0) == PLAY_TREE_ITER_ENTRY) {
                mpctx->eof = 1;
            } else {
                play_tree_iter_free(mpctx->playtree_iter);
                mpctx->playtree_iter = NULL;
            }
        }
    } else if (mpctx->eof == PT_STOP) {
        play_tree_iter_free(mpctx->playtree_iter);
        mpctx->playtree_iter = NULL;
    } else { // NEXT PREV SRC
        mpctx->eof = mpctx->eof == PT_PREV_SRC ? -1 : 1;
    }

    if (mpctx->eof == 0)
        mpctx->eof = 1;

    while (mpctx->playtree_iter != NULL) {
        filename = play_tree_iter_get_file(mpctx->playtree_iter, mpctx->eof);
        if (filename == NULL) {
            if (play_tree_iter_step(mpctx->playtree_iter, mpctx->eof, 0) != PLAY_TREE_ITER_ENTRY) {
                play_tree_iter_free(mpctx->playtree_iter);
                mpctx->playtree_iter = NULL;
            }
        } else
            break;
    }

#ifdef CONFIG_GUI
    if (use_gui)
        if (guiInfo.NewPlay != GUI_FILE_SAME)
            gui(GUI_END_FILE, 0);
#endif

    if (
#ifdef CONFIG_GUI
        (use_gui && guiInfo.Playing) ||
#endif
                                        mpctx->playtree_iter != NULL || player_idle_mode) {
        if (!mpctx->playtree_iter && !use_gui)
            filename = NULL;
        mpctx->eof = 0;
        goto play_next_file;
    }

    exit_player_with_rc(EXIT_EOF, 0);
#endif
    return 1;
}

#endif /* DISABLE_MAIN */

#ifdef GEKKO
/****************************************************************************
 * Wii support code
 ***************************************************************************/
#include <ogc/system.h>
#include <ogc/lwp.h>

#define MAX_RESTORE_POINTS 50

typedef struct st_restore_points restore_points_t;
struct st_restore_points {
    char filename[MAXPATHLEN];
    char partitionlabel[50];
    bool hasPartitionlabel;
    int position;
};

restore_points_t restore_points[MAX_RESTORE_POINTS];

static bool match_restore_point(int i, char *_filename, char *_partitionlabel)
{
    if (i >= MAX_RESTORE_POINTS)
        return false;
    
    if (strcmp(_filename,restore_points[i].filename)==0 &&
        (!restore_points[i].hasPartitionlabel || strcmp(_partitionlabel,restore_points[i].partitionlabel)==0) )
        return true;
    else
        return false;
}

static void delete_restore_point(char *_filename, char *_partitionlabel)
{
	int i;
	if(!enable_restore_points)
		return;

	for(i=0;i<MAX_RESTORE_POINTS;i++)
	{
		if(restore_points[i].filename[0] == '\0')
			continue;

		if(match_restore_point(i, _filename, _partitionlabel))
		{
			restore_points[i].position=0;
			restore_points[i].filename[0]='\0';
			restore_points[i].partitionlabel[0]='\0';
			restore_points[i].hasPartitionlabel=false;
		}
	}
}

static void save_restore_point(char *_filename, char *_partitionlabel)
{
	int i;

	if(!enable_restore_points || strlen(_filename) == 0)
		return;

	if(!mpctx->demuxer || !mpctx->sh_video)
		return;

	if(	strncmp(_filename,"dvd:",4) == 0 || 
		strncmp(_filename,"dvdnav:",7) == 0 || 
		wii_is_web(_filename) ||
		strncmp(_filename,"mms:",4) == 0)
		return;

	int position = wii_current_time(); // within the turn of a repeating Flipnote

	if(position <= 8 || !( mpctx->demuxer->seekable))
	{
		delete_restore_point(_filename, _partitionlabel);
		return;
	}

	for(i=0;i<MAX_RESTORE_POINTS;i++)
	{
		if(restore_points[i].filename[0] == '\0' || match_restore_point(i, _filename, _partitionlabel))
		{
			restore_points[i].position=position;
			strcpy(restore_points[i].filename,_filename);
			strcpy(restore_points[i].partitionlabel,_partitionlabel);
			restore_points[i].hasPartitionlabel=true;
			return;
		}
	}

	// no space found - make room by deleting oldest
	for(i=0; i<MAX_RESTORE_POINTS-1; i++)
	{
		strcpy(restore_points[i].filename,restore_points[i+1].filename);
		strcpy(restore_points[i].partitionlabel,restore_points[i+1].partitionlabel);
		restore_points[i].position=restore_points[i+1].position;
		restore_points[i].hasPartitionlabel=restore_points[i+1].hasPartitionlabel;
	}
	restore_points[i].position=position;
	strcpy(restore_points[i].filename,_filename);
	strcpy(restore_points[i].partitionlabel,_partitionlabel);
	restore_points[i].hasPartitionlabel=true;
}

static int load_restore_point(char *_filename, char *_partitionlabel)
{
	int i;
	if(!enable_restore_points)
		return 0;

	for(i=0; i<MAX_RESTORE_POINTS; i++)
	{
		if(restore_points[i].filename[0] == '\0')
			continue;

		if(match_restore_point(i, _filename, _partitionlabel))
			return restore_points[i].position;
	}
	return 0;
}

int mpctx_get_set_of_sub_size() 
{
    return mpctx->set_of_sub_size;
}

static void remove_subtitles()
{
	if(!mpctx->sh_video || mpctx->set_of_sub_size <= 0)
		return; // no subs

	int i;

	for(i = 0; i < mpctx->set_of_sub_size; ++i)
	{
		sub_free(mpctx->set_of_subtitles[i]);
		mpctx->set_of_subtitles[i] = NULL;
	#ifdef CONFIG_ASS
		if(mpctx->set_of_ass_tracks[i])
		ass_free_track( mpctx->set_of_ass_tracks[i] );
		mpctx->set_of_ass_tracks[i] = NULL;
	#endif
	}


	mpctx->set_of_sub_size = 0;
	vo_sub_last = vo_sub=NULL;
	subdata=NULL;

#ifdef CONFIG_ASS
	ass_track = NULL;
//	if(ass_library)
//		ass_clear_fonts(ass_library);
#endif

    }

static void reload_subtitles()
{
	if(!mpctx->sh_video || mpctx->set_of_sub_size <= 0)
		return; // no subs

	int i;

	remove_subtitles(); //clear subs loaded

	//reload subs with new cp
	float fps = mpctx->sh_video ? mpctx->sh_video->fps : 25;
	load_subtitles(filename, fps, add_subtitles);

	if (mpctx->set_of_sub_size > 0)
	{
		// setup global sub numbering
		mpctx->sub_counts[SUB_SOURCE_SUBS] = mpctx->global_sub_size; // the global # of the first sub.
		mpctx->global_sub_size += mpctx->set_of_sub_size;
	}

	if (mpctx->global_sub_size)
	{
		select_subtitle(mpctx);
		//force_load_font = 1;
#ifdef CONFIG_ASS		
		ass_force_reload = 1;
#endif		
	}
}

void wii_slow_video_wait(void); // vo_gekko.c
static float timing_sleep(float time_frame)
{
	s64 frame=time_frame*1000000; //in us
	int cnt=5000;

	//printf("frame: %lld   time_frame: %f\n",frame,time_frame);
	//current_module = "sleep_timer";
	while (frame > 10)
	{
		if(--cnt<=0) return 0.0;
		if(frame>20000) wii_slow_video_wait(); // a slow video: the pointer and the bar drawn in the wait (vo_gekko.c)
		if(frame>2000) usec_sleep(1000);
		else if(frame>500) usec_sleep(100);
		frame = frame - GetRelativeTime();
	}
	time_frame=(float)(frame * 0.000001F);
	
	return time_frame;
}

//extern bool tiledBlack;

void PauseAndGotoGUI()
{
	unsigned int pause_start = GetTimerMS();
	SetLastDVDMotorTime();

	//Set FPS back if altered
	if(!halve_fps) {
		static vu32* const _vigReg = (vu32*)0xCC002030;
		if(*_vigReg == 0x100101AE)
			*_vigReg = 0x110701AE; //0x1001(30fps) go back to 480i60
		else if(*_vigReg == 0x10010001)
			*_vigReg = 0x120E0001; //0x1001(30fps) go back to 480p60
		halve_fps = true;
	}
#if 1
		SetMplTiledOff();
#endif
	//if content is identified as interlaced, consult setting and figure out what to reset to
	if(sync_interlace > 0)
		SetInterlaceOff();
	
	// Reset video loop mode, which is now ON during video or OFF if in GUI
	mpctx->loop_times = -1;
	
	//HTTP hack needs to be off in GUI mode
	http_block = true;
	
	//avoid issues with tiled rendering
	guiDelay = 1;

	if (mpctx->audio_out && mpctx->sh_audio)
		mpctx->audio_out->pause(); // pause audio, keep data if possible

	if (mpctx->video_out && mpctx->sh_video && vo_config_count)
		mpctx->video_out->control(VOCTRL_PAUSE, NULL);

	if(mpctx->sh_video)
		save_restore_point(fileplaying, partitionlabelplaying);

	stop_cache_thread = 1;
	{
		// a TV channel (stream_hls.c) may be waiting for the server inside a
		// piece: wake its connection, as cache_uninit() does, or B left the
		// screen black until the server answered (fix218). Only for
		// channels: an ordinary http video keeps its connection for "Resume"
		extern int wii_hls_active;
		extern volatile int stream_net_active_fd;
		extern int net_shutdown(int s, unsigned int how);
		// fix548: a web video connecting again (the server dropped it
		// during a pause) waits for the server's answer: RiiTube took 32 s,
		// the picture stood still and the supervisor closed the video. Its
		// new connection is closed: the reconnection is put off until Resume
		extern volatile int wii_radio_reconnecting;
		extern volatile int wii_radio_try_fd;
		unsigned int t0 = GetTimerMS(), next_kick = 200;
		bool told = false;
		while(!CacheThreadSuspended())
		{
			usleep(50);
			if((wii_hls_active || wii_radio_reconnecting) && (unsigned)GetTimerMS() - t0 >= next_kick)
			{
				int fd = wii_hls_active ? stream_net_active_fd : wii_radio_try_fd;
				next_kick += 250;
				if(wii_radio_reconnecting && !told)
				{
					printf("player: menu asked while connecting again: the connection is put off\n");
					told = true;
				}
				if(fd >= 0)
					net_shutdown(fd, 2);
			}
		}
	}

	// the paused video's FTP connections sit idle while the menu is shown and
	// the server drops them after a few minutes; close them cleanly now so the
	// menu never touches a dead socket ("Resume" logs in again on its own)
	if(strncmp(fileplaying, "ftp", 3) == 0)
		ftpCloseConnections(fileplaying);

	printf("sent control to gui\n");
	if (controlledbygui == 0)
		controlledbygui = 1; // send control to gui
	
	while (controlledbygui == 1)
		usec_sleep(20000);

	if (controlledbygui == 2)
		return;

	//TODO: Resuming video randomly displays a black screen for one frame.
	//fade in to mitigate 1 frame flicker (not currently a fade.)
	timerFadeBlack = 12;
	//tiledBlack = true;

	stop_cache_thread = 0;
	ResumeCacheThread();

	printf("reinit mplayer video/audio\n");
	reinit_audio();
	reinit_video(); // waits until the GUI has stopped drawing (ShutdownGui)

	// only now may MPlayer draw: calling this before reinit_video() drew the
	// popup while the GUI/screensaver was still drawing -> GX corrupted, crash
	wii_resume_network(GetTimerMS() - pause_start);

	mpctx->osd_function = OSD_PLAY;

	// the drive only for the disc (dvd_device "/dev/di"): a DVD copy (.iso,
	// VIDEO_TS folder) is dvdnav:// too, and spun the drive at every resume,
	// the picture held while it read the disc (user 13/12)
	if ((strncmp(filename, "dvd:", 4) == 0 || strncmp(filename, "dvdnav:", 7) == 0) &&
	    (!dvd_device || strcmp(dvd_device, "/dev/di") == 0))
		StartDVDMotor();
	else if(strncmp(filename, "usb", 3) == 0 || (dvd_device && strncmp(dvd_device, "usb", 3) == 0))
		WakeupUSB();

	//HTTP hack restore
	http_block = false;
	VIDEO_SetBlack(FALSE);

	if (mpctx->audio_out && mpctx->sh_audio)
		mpctx->audio_out->resume(); // resume audio

	if (mpctx->video_out && mpctx->sh_video && vo_config_count)
		mpctx->video_out->control(VOCTRL_RESUME, NULL); // resume video

	GetRelativeTime(); // ignore time that passed during pause
}

// After a long pause the server has usually closed the connection. Instead of
// resuming at once and recovering while playing (stutter), reconnect now and
// let the cache fill a bit, with a message on screen.
#define WII_RESUME_RECONNECT_MS 30000 // pauses shorter than this resume directly
#define WII_RESUME_FILL_PERCENT 50    // wait for at least this cache fill
#define WII_RESUME_MAX_WAIT_MS  15000 // never wait longer than this
// buffering a network file with no data arriving (server gone, fix301):
// the popup says so after WARN, playback stops with a message after STOP.
// If the server comes back before, playback goes on by itself
#define WII_NODATA_WARN_MS      10000
#define WII_NODATA_STOP_MS      60000
#define WII_POPUP_MIN_MS        2000  // keep the popup readable, don't just flash it
static int wii_loading_shown = 0; // (declared above)
// "Loading..." popup over the last picture while the next video is opened
// (next/previous button, auto-play). The menu's own loading window can't be
// seen then: the menu is not drawing while a video plays. Also called by the
// cache prefill (cache2.c), so it can be called again to spin the throbber.
//
// While the player thread is blocked opening the next file (several HTTP
// connections: redirect, open, index at the end of an MP4, back to the start)
// nothing redrew the screen: the picture and the pointer looked frozen for
// 5-10 s. A small thread redraws the last picture with the spinning popup
// until the file is open. It only draws while the player thread does not:
// it is stopped before anything that touches the video output.
static lwp_t wii_anim_thread = LWP_THREAD_NULL;
// it draws the GUI (text through FreeType): 16 KB overflowed into the data
// next to it when a new character was rendered
static u8 wii_anim_stack[64*1024] ATTRIBUTE_ALIGN(32);
static volatile int wii_anim_run = 0;
static volatile int wii_anim_busy = 0;
static volatile int wii_last_was_video = 0; // (declared above) a video picture is on screen (textures valid)

static void *wii_anim_proc(void *arg)
{
	while(1)
	{
		if(wii_anim_run)
		{
			wii_anim_busy = 1;
			// (between two files the video output is uninitialised, but its
			// textures still hold the last picture: drawing them is safe until
			// the next file configures the output, and we stop before that)
			if(wii_anim_run && menuMode && controlledbygui == 0 && wii_last_was_video)
			{
				ShowStatusPopup("Loading...", NULL); // also spins the throbber
				DrawMPlayer();
			}
			wii_anim_busy = 0;
			{ static int n = 0; if(++n % 20 == 0) HeapCheck("animator"); }
		}
		usleep(25*1000); // ~40 redraws/s: the throbber turns about as fast as usual
	}
	return NULL;
}

static void wii_anim_stop(void)
{
	wii_anim_run = 0;
	while(wii_anim_busy)
		usleep(1000);
}

void wii_show_loading(void)
{
	if(!menuMode || !wii_last_was_video || controlledbygui == 2)
		return; // not coming from a video (from the menu its own window is shown)
	if(wii_anim_thread == LWP_THREAD_NULL)
		LWP_CreateThread(&wii_anim_thread, wii_anim_proc, NULL, wii_anim_stack, sizeof(wii_anim_stack), 69);
	wii_loading_shown = 1;
	wii_anim_run = 1;
}
static void wii_hide_loading(void)
{
	wii_anim_stop();
	if(!wii_loading_shown)
		return;
	wii_loading_shown = 0;
	ShowStatusPopup(NULL, NULL);
}

static void wii_resume_network(unsigned int paused_ms)
{
	unsigned int start;
	char txt[16];
	int draws;

	int is_ftp = !strncmp(fileplaying, "ftp", 3); // FTP devices: ftp1:, ftp2: ...
	int is_http = wii_is_web(fileplaying);

	if(paused_ms < WII_RESUME_RECONNECT_MS || controlledbygui == 2)
		return;
	if(!is_ftp && !is_http)
		return;

	start = GetTimerMS();
	draws = wii_mplayer_draws(); // music: the GUI draws, no popup (fix284)
	PlayerNetState(PLAYER_NET_RECONNECTING, 0); // ...it shows this (fix285)
	if(draws)
	{
		ShowStatusPopup("Reconnecting to server...", NULL);
		DrawMPlayer();
	}
	if(is_ftp)
		ftpReconnectPath(fileplaying);
	else
	{
		// the server has usually closed the connection during the pause: the
		// cache took that for the end of the file and the next episode started.
		// Reopen it at the current position, and wake up a read stuck on it.
		extern volatile int stream_net_reconnect, stream_net_active_fd;
		int fd = stream_net_active_fd;
		stream_net_reconnect = 1;
		if(fd >= 0)
			net_shutdown(fd, 2);
	}

	// refill the cache (if needed) and keep the popup up for a minimum time
	while(controlledbygui != 2)
	{
		unsigned int elapsed = GetTimerMS() - start;
		int filling = stream_cache_size > 0 && cache_fill_status >= 0 &&
			cache_fill_status < (wii_hls_active ? WII_HLS_RESUME_PERCENT : WII_RESUME_FILL_PERCENT); // fix272

		if(elapsed >= WII_RESUME_MAX_WAIT_MS)
			break;
		{
			mp_cmd_t *c = mp_input_get_cmd(0, 0, 1); // only a look: the main loop runs it
			if(c && c->id == MP_CMD_QUIT)
				break; // Home / B during the reconnection: to the menu at once (fix299)
		}
		if(!filling && (elapsed >= WII_POPUP_MIN_MS || !draws)) // music: no popup to keep up
			break;

		if(filling)
			PlayerNetState(PLAYER_NET_BUFFERING, (int)(cache_fill_status * 100.0 / (wii_hls_active ? WII_HLS_RESUME_PERCENT : WII_RESUME_FILL_PERCENT)));
		if(!draws)
		{
			usec_sleep(20000); // music: just wait, the GUI keeps drawing
			continue;
		}
		if(filling)
		{
			int progress = (int)(cache_fill_status * 100.0 / (wii_hls_active ? WII_HLS_RESUME_PERCENT : WII_RESUME_FILL_PERCENT));
			snprintf(txt, sizeof(txt), "%d%%", progress);
			ShowStatusPopup("Buffering", txt);
		}
		else
		{
			ShowStatusPopup("Reconnecting to server...", NULL); // spin the throbber
		}

		mpctx->video_out->check_events();
		DrawMPlayer();
		usec_sleep(20000);
	}
	PlayerNetState(PLAYER_NET_OK, 0);
	if(draws)
	{
		ShowStatusPopup(NULL, NULL);
		DrawMPlayer();
	}
}

// ---------------------------------------------------------------------------
// Smart buffering for network files: compare the download speed of the source
// with the byte rate of the media, and wait just long enough to (ideally)
// play to the end without stopping again.
// ---------------------------------------------------------------------------
#define WII_BUF_MARGIN_SEC 4.0f   // always keep this much media in the cache
#define WII_BUF_SAFE_SEC   40.0f  // ... up to this much when the source is barely fast enough
#define WII_BUF_HTTP_SEC   60.0f  // web videos: always load at least this much before playing
#define WII_BUF_MAX_PCT    70.0f  // forward part of the cache (1/4 is back buffer)

static int wii_is_network_file(void)
{
	return wii_is_web(fileplaying) || !strncmp(fileplaying,"mms:",4) ||
		!strncmp(fileplaying,"ftp",3) || !strncmp(fileplaying,"smb",3);
}

// bytes per second of the media being played, 0 if unknown
static float wii_media_byterate(void)
{
	double len = mpctx->demuxer ? demuxer_get_time_length(mpctx->demuxer) : 0;

	if(len > 1 && mpctx->stream && mpctx->stream->end_pos > 0)
		return (float)(mpctx->stream->end_pos / len);

	{
		float bps = 0;
		if(mpctx->sh_video) bps += mpctx->sh_video->i_bps;
		if(mpctx->sh_audio) bps += mpctx->sh_audio->i_bps;
		return bps;
	}
}

// cache fill (percent of the cache) to reach before playing again.
// eta_s: estimated seconds to get there (-1 unknown)
static float wii_buffer_target(float base, int *eta_s)
{
	float speed = cache_get_speed();      // bytes/s from the source
	float rate = wii_media_byterate();    // bytes/s consumed by playback
	float cache_bytes = stream_cache_size * 1024.0f;
	double len, pos, remaining;
	float need, pct;

	*eta_s = -1;

	if(speed <= 0 || rate <= 0 || cache_bytes <= 0)
		return base; // not measured yet: old behaviour

	len = demuxer_get_time_length(mpctx->demuxer);
	pos = demuxer_get_current_time(mpctx->demuxer);
	remaining = (len > pos) ? len - pos : 600; // unknown length: plan for 10 min

	// The speed of a web server swings a lot: with a source only a little faster
	// than the video (e.g. 115 KB/s for a 95 KB/s video) 4 s of margin ran out
	// almost at once and buffering kept popping up. Keep more margin the closer
	// the two speeds are, and plan with a pessimistic speed.
	{
		float ratio = speed / rate;
		float margin = wii_video_reserve_sec; // Settings > Videos (was 4 s)
		float slow = speed * 0.85f;

		if(ratio < 2.0f && margin < WII_BUF_SAFE_SEC)
		{
			margin += (2.0f - ratio) * (WII_BUF_SAFE_SEC - margin);
			if(margin > WII_BUF_SAFE_SEC) margin = WII_BUF_SAFE_SEC;
		}
		// web servers: YouTube-like, start (and restart after running dry)
		// only with a real reserve of video loaded
		if(wii_is_internet(fileplaying) && margin < wii_online_reserve_sec) // not DLNA (fix317)
			margin = wii_online_reserve_sec; // Settings > Online Media (was 60 s)
		need = rate * margin;
		if(slow < rate) // source slower than playback: cover the deficit
			need += (rate - slow) * (float)remaining * 1.1f;
	}

	pct = need * 100.0f / cache_bytes;
	if(pct > WII_BUF_MAX_PCT) pct = WII_BUF_MAX_PCT;
	if(pct < 1) pct = 1;

	if(cache_fill_status >= 0 && cache_fill_status < pct)
		*eta_s = (int)((pct - cache_fill_status) * cache_bytes / 100.0f / speed) + 1;
	else
		*eta_s = 0;

	return pct;
}

// Network files only (web, FTP, SMB): tells the music player and the strip
// that the cache is filling, and whether data still arrives (no growth for
// 10 s: "Server not responding"). A local file never waits on a server, so
// low_cache_loop() does not call this for it (fix285).
static void wii_net_buffering_state(int progress, float *last_fill, unsigned *last_growth)
{
	if(cache_fill_status > *last_fill)
	{
		*last_fill = cache_fill_status;
		*last_growth = GetTimerMS();
	}
	PlayerNetState((unsigned)GetTimerMS() - *last_growth >= 10000 ? PLAYER_NET_NO_DATA : PLAYER_NET_BUFFERING, progress);
}

// a command that arrives while the cache fills ends the wait (old rule: the
// user unpaused). A radio's reserve is waited for anyway: the GUI sends its
// commands at the start (volume...), they are run and the wait goes on; only
// pause and quit end it
static volatile int wii_buffering = 0; // in low_cache_loop: not a pause of the user

static mp_cmd_t *wii_buffer_peek_cmd(void)
{
	mp_cmd_t *c;
	while(wii_radio && (c = mp_input_get_cmd(0, 0, 1)) != NULL && c->pausing != 4 &&
	      c->id != MP_CMD_PAUSE && c->id != MP_CMD_QUIT)
	{
		c = mp_input_get_cmd(0, 1, 0);
		printf("radio: command %s while buffering\n", c->name);
		run_command(mpctx, c);
		mp_cmd_free(c);
	}
	return mp_input_get_cmd(0, 0, 1);
}

static void low_cache_loop(void)
{
	extern volatile int wii_hls_waiting; // stream_hls.c: at the live end, waiting for new pieces
	float percent;
	int progress;
	int eta;
	int nodata = 0; // fix301: no data for WII_NODATA_WARN_MS
	NetWaitKind net_wait = NET_WAIT_NONE; // a lost connection waited for (netretry.cpp)
	char msg[64];
	//int brk_cmd;
	mp_cmd_t* cmd=NULL;

	if (mpctx->audio_out && mpctx->sh_audio)
		mpctx->audio_out->pause(); // pause audio, keep data if possible

	if (mpctx->video_out && mpctx->sh_video && vo_config_count)
		mpctx->video_out->control(VOCTRL_PAUSE, NULL);

	// a DVD: the drive is slow to move, a short wait after the start or a
	// seek is normal (the popup says "Loading DVD...", not an error)
	int wii_disc = mpctx->stream && (mpctx->stream->type == STREAMTYPE_DVD ||
		mpctx->stream->type == STREAMTYPE_DVDNAV);

	// diagnostics: the cache ran dry right after the start of a file. A file
	// from the network nearly always waits a moment here while the cache fills,
	// which is normal: one line, and the whole log only if the wait goes on
	unsigned dry_wait_t0 = GetTimerMS();
	unsigned dry_after_start = 0;
	int dry_at_start = !wii_radio && !wii_disc && wii_file_start_ms && dry_wait_t0 - wii_file_start_ms < 30000;
	if(dry_at_start)
	{
		dry_after_start = (dry_wait_t0 - wii_file_start_ms) / 1000;
		printf("cache: empty %u s after the start (fill %.1f%%), waiting\n", dry_after_start, cache_fill_status);
	}

	if(stream_cache_min_percent <= 0 || stream_cache_min_percent > 100)
		stream_cache_min_percent = orig_stream_cache_min_percent; // reset to a sane number

	if(!strncmp(fileplaying,"usb",3) || !strncmp(fileplaying,"sd",2))
		percent=stream_cache_min_percent/6;
	else if(!strncmp(fileplaying,"smb",3) || wii_is_lan_web(fileplaying)) // DLNA like SMB (fix317)
		percent=stream_cache_min_percent/2;
	else
		percent=stream_cache_min_percent;

	{
		float base = percent;
		unsigned loop_start = GetTimerMS();
		float last_fill = cache_fill_status;      // fix285: has data arrived
		unsigned last_growth = loop_start;        // since the last growth

	wii_buffering = 1;
	while ( (cmd = wii_buffer_peek_cmd()) == NULL || cmd->pausing == 4)
	{
		eta = -1;
		if(wii_radio)
		{
			percent = wii_radio_wait * wii_radio_rate * 100.0f / (stream_cache_size * 1024.0f);
			if(percent > WII_BUF_MAX_PCT) percent = WII_BUF_MAX_PCT;
		}
		else if(wii_hls_active)
		{
			// TV channel (fix272): a little data is enough, and once the
			// server has no newer piece waiting longer brings nothing
			percent = WII_HLS_RESUME_PERCENT;
			if(wii_hls_waiting && cache_fill_status >= WII_HLS_LOW_PERCENT)
				break;
		}
		else if(wii_is_network_file())
		{
			percent = wii_buffer_target(base, &eta);

			// At the start the prefill is tiny and ends before the download
			// speed has been measured (~1 s of reading): the target was the
			// small default, playback started, the cache ran dry at once and
			// buffering came back for longer. Wait for the measurement first
			// (at most 8 s, in case the speed can't be measured).
			if(cache_get_speed() <= 0 && cache_fill_status >= 0 &&
				(unsigned)GetTimerMS() - loop_start < 8000 && controlledbygui != 2)
			{
				if(percent < 100) percent = 100; // never reached: keep waiting
			}
		}

		if(cache_fill_status >= percent || cache_fill_status<0)
		{
			if(wii_radio)
				printf("radio: wait over, fill %.3f%% of %.3f%% (cache %d KB)\n", cache_fill_status, percent, stream_cache_size);
			break;
		}

	    if (cmd)
	    {
	      cmd = mp_input_get_cmd(0,1,0);
	      printf("cmd->id: %i  name: %s\n",cmd->id,cmd->name);
	      run_command(mpctx, cmd);
	      mp_cmd_free(cmd);
	      cmd=NULL;
	      continue;
	    }

		if(controlledbygui == 2) // mplayer shutdown requested!
		  break;

		progress = (int)(cache_fill_status*100.0/percent);

		// (an empty cache used to break out here at once, so playback restarted
		// with no data and the buffering popup kept coming back)
		if(progress >= 100)
			break; // let's get out of here!
		if(progress < 1) progress = 1;

		if(wii_is_network_file()) // a local file needs none of this (fix285)
			wii_net_buffering_state(progress, &last_fill, &last_growth);
		{
			extern volatile int wii_radio_reconnecting; // stream.c
			extern void wii_radio_kick(stream_t *s);
			if(wii_radio)
				wii_radio_kick(mpctx->stream);
			// the connection was lost: the network manager's rule waits for
			// it (netretry.cpp) and stops the file when it is time; not "no
			// data" meanwhile (docs/NETWORK.md, "Lost while playing")
			{
				NetWaitKind w = NetRetryShowing();
				if(w != net_wait)
					printf("player: buffering shows %s\n", w == NET_WAIT_NETWORK ? "\"Connection lost\"" :
						(w == NET_WAIT_SERVER ? "\"Reconnecting to server\"" : "the fill again"));
				net_wait = w;
			}
			if(net_wait == NET_WAIT_NETWORK)
			{
				PlayerNetState(PLAYER_NET_WAITING_NETWORK, 0);
				last_growth = GetTimerMS();
			}
			else if(wii_radio_reconnecting || net_wait == NET_WAIT_SERVER)
			{
				PlayerNetState(PLAYER_NET_RECONNECTING, 0);
				last_growth = GetTimerMS(); // not "no data": it is connecting
			}
		}

		// nothing arrives (fix301): a TV channel has its own check (WII_ERROR_LOST)
		nodata = 0;
		if(wii_is_network_file() && !wii_hls_active)
		{
			unsigned still = GetTimerMS() - last_growth;
			if(still >= WII_NODATA_STOP_MS)
			{
				mp_msg(MSGT_CPLAYER, MSGL_WARN, "wii: no data from the server for %u s while buffering (fill %.1f%%), stopping\n",
					still / 1000, cache_fill_status);
				wii_error = WII_ERROR_NET;
				wii_net_error = WII_NET_NO_ANSWER; // "The server did not answer..." (menu_errors.cpp)
				wii_http_status = 0; // the 200/206 of the opening is not the reason
				mpctx->eof = 1;
				break;
			}
			nodata = still >= WII_NODATA_WARN_MS;
		}

		{
			float speed = cache_get_speed();
			int n = snprintf(msg, sizeof(msg), "%d%%", progress);
			if(speed > 0 && !wii_disc)
				n += snprintf(msg + n, sizeof(msg) - n, "  -  %d KB/s", (int)(speed / 1024));
			if(eta > 0)
				snprintf(msg + n, sizeof(msg) - n, "  -  %d:%02d", eta / 60, eta % 60);
		}
		if(wii_mplayer_draws()) // music: the GUI draws, no popup (fix284)
		{
			if(net_wait == NET_WAIT_NETWORK)
				ShowStatusPopup("Connection lost", "Waiting for it to come back...");
			else if(net_wait == NET_WAIT_SERVER)
				ShowStatusPopup("Reconnecting to server...", msg);
			else
				ShowStatusPopup(wii_disc ? "Loading DVD..." : nodata ? "Server not responding" : "Buffering", msg);
			mpctx->video_out->check_events();
			DrawMPlayer();
		}
		usec_sleep(20000); // was 100us: redrawing that often starved decoding/cache
	}
	}

	wii_buffering = 0;
	PlayerNetState(PLAYER_NET_OK, 0);
	if(dry_at_start)
	{
		unsigned waited = (unsigned)GetTimerMS() - dry_wait_t0;
		printf("cache: the wait after the start over after %u ms\n", waited);
		// a stop the user sees (the normal fill takes 1-2 s): the whole log
		if(waited >= 5000)
		{
			extern void SaveDebugLog(const char *reason, const char *file);
			char why[96];
			snprintf(why, sizeof(why), "cache empty %u s after the start, waited %u s",
				dry_after_start, waited / 1000);
			SaveDebugLog(why, fileplaying);
		}
	}
	if(wii_radio && cmd)
		printf("radio: wait ended by the command %s\n", cmd->name);
	if(wii_radio && cache_fill_status >= 0)
		printf("radio: playing on with %.1f s of sound\n", cache_fill_status * stream_cache_size * 1024.0f / 100.0f / wii_radio_rate);
	wii_radio_wait = 0;
	mpctx->osd_function=OSD_PLAY;
	SetBufferingStatus(0);
	if((strncmp(filename, "dvd:", 4) == 0 || strncmp(filename, "dvdnav:", 7) == 0) && !dvd_device)
		StartDVDMotor();
	else if(strncmp(filename, "usb", 3) == 0 || (dvd_device && strncmp(dvd_device, "usb", 3) == 0))
		WakeupUSB();

	if (cmd && cmd->id == MP_CMD_PAUSE)
	{ //manual unpause
		cmd = mp_input_get_cmd(0,0,0);
		mp_cmd_free(cmd);
	}

	if (mpctx->audio_out && mpctx->sh_audio)
		mpctx->audio_out->resume(); // resume audio

	if (mpctx->video_out && mpctx->sh_video && vo_config_count)
		mpctx->video_out->control(VOCTRL_RESUME, NULL); // resume video

	GetRelativeTime(); // ignore time that passed during pause
	
}

void fast_pause()
{
	if(mpctx->osd_function==OSD_PAUSE)
		return;

	if (mpctx->audio_out && mpctx->sh_audio)
		mpctx->audio_out->pause(); // pause audio, keep data if possible

	if (mpctx->video_out && mpctx->sh_video && vo_config_count)
		mpctx->video_out->control(VOCTRL_PAUSE, NULL);
}

void fast_continue()
{
	if(mpctx->osd_function==OSD_PAUSE)
		return;

	if (mpctx->audio_out && mpctx->sh_audio)
		mpctx->audio_out->resume(); // resume audio

	if (mpctx->video_out && mpctx->sh_video && vo_config_count)
		mpctx->video_out->control(VOCTRL_RESUME, NULL); // resume video

	GetRelativeTime(); // ignore time that passed during pause
}

/****************************************************************************
 * Wii hooks
 ***************************************************************************/
// WiiMC+ (fix501): subtitles given apart from the file (DLNA server: an http
// address), loaded with it (subreader.c load_subtitles); the name shown for them
char wii_extra_sub[1024];
char wii_extra_sub_name[256];

void wiiSetExtraSub(const char *url, const char *name)
{
	snprintf(wii_extra_sub, sizeof(wii_extra_sub), "%s", url ? url : "");
	snprintf(wii_extra_sub_name, sizeof(wii_extra_sub_name), "%s", name ? name : "");
}

void wiiLoadFile(char *_filename, char *_partitionlabel)
{
	if (partitionlabel)
	    free(partitionlabel);
	partitionlabel = (_partitionlabel) ? strdup(_partitionlabel) : strdup("");

	if(filename)
		free(filename);
	filename = strdup(_filename);
}

void wiiSetTiledVar()
{
	wiiTiledRender = true;
}

void wiiSetTiledAuto()
{
	wiiTiledAuto = true;
}

void wiiSetTiledOFF()
{
	wiiTiledRender = false;
	wiiTiledAuto = false;
}

void wiiDash()
{
	m_config_set_option(mconfig,"lavdopts","skiploopfilter=all"); // H264 deblock skip; all, bidir, nonref, nonkey
	//m_config_set_option(mconfig,"lavdopts","skiploopfilter=all:fast=1"); // test fast=1
}

// 1: an H.264 video larger than 640x480 skips its deblocking filter
// (vd_ffmpeg.c; Heavy Video Smoothness "Normal", user 01/12)
int wii_auto_skiploop = 0;

// Online Media (user 02/12): the TV channels and the web videos (YouTube...)
// have each their Smoothness. playback.cpp gives both before the file opens;
// once it is open, a live channel is a file with no length and no end
// (as Player_IsLive) and the decoder takes its level (vd_ffmpeg.c)
int wii_online_file = 0;          // an Online Media web address
int wii_live_skiploop = 1, wii_video_skiploop = 2; // 0 keep, 1 skip, 2 skip over 640x480
int wii_online_is_live(void)
{
	return wii_online_file && mpctx->demuxer && demuxer_get_time_length(mpctx->demuxer) <= 0 && !wiiStreamHasEnd();
}
int wii_online_skiploop_mode(void)
{
	return wii_online_is_live() ? wii_live_skiploop : wii_video_skiploop;
}

void wiiElse()
{
	m_config_set_option(mconfig,"lavdopts","skiploopfilter=default");
}

void wiiSFD()
{
	if(use_lavf)
		m_config_set_option(mconfig,"demuxer","lavf");
	else
		m_config_set_option(mconfig,"demuxer","lavf=0");
}
/*
void wiiDup()
{
	dup_frames = true;
}*/
/*
void wiiCacheSmall()
{
	stream_cache_size=2*1024; // 2MB cache
}*/

void wiiAssOff()
{
	m_config_set_option(mconfig,"subfont-osd-scale","25");
	m_config_set_option(mconfig,"subfont-text-scale","25");
	m_config_set_option(mconfig,"subpos","92");
	m_config_set_option(mconfig,"ass","0");
}

void wiiForceOutline(float outline)
{
	sprintf(outlineStyle, "Outline=%.1f", outline);
}

void wiiForceShadow(float shadow)
{
	//force style, works throughout program run
	//m_config_set_option(mconfig,"ass-force-style","ScaledBorderAndShadow=no,Shadow=0,Outline=1.7");
	sprintf(shadowStyle, "Shadow=%.1f", shadow);
}

void wiiForceStyle(int borderstyle)
{
	sprintf(boxStyle, "BorderStyle=%d", borderstyle);
}

void wiiForceBold()
{
	//m_config_set_option(mconfig,"ass-force-style","Bold=1");
	sprintf(boldStyle, "Bold=1");
}

void wiiUseAltFont()
{
	alt_font = 1;
}

void wiiMainFont()
{
	alt_font = 0;
}

void wiiSpecialLoops(int val)
{
	loop_tm = val;
}

void wiiGotoGui()
{
	mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_QUIT;
	cmd->name=strdup("quit");
	mp_input_queue_cmd(cmd);
}

void wiiPause()
{
	mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_PAUSE;
	cmd->name=strdup("pause");
	mp_input_queue_cmd(cmd);
}

bool wiiIsPaused()
{
	if(!playing_file || controlledbygui == 2)
		return false;

	if(!mpctx->sh_video && !mpctx->sh_audio)
		return false;

	// waiting for the cache is not a pause: the GUI's "unpause in case"
	// (the start of a song, menu_browse.cpp) ended a radio's reserve at once
	if(mpctx->was_paused == 1 && !wii_buffering)
		return true;
	return false;
}

bool wiiIsPlaying()
{
	return playing_file;
}

void wiiMute()
{
	mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_MUTE;
	cmd->name=strdup("mute");
	mp_input_queue_cmd(cmd);
}

void wiiSeekPos(int sec)
{
	wiiSeek(sec, 2);
}

// relative seek of sec seconds (fix195): going back it lands on the
// keyframe before the point (demux_lavf: AVSEEK_FLAG_BACKWARD), an
// absolute seek on the keyframe after it
void wiiSeekRel(int sec)
{
	wiiSeek(sec, 0);
}

static int wiiSeekForward = 30;
static int wiiSeekBackward = 10;

void wiiSetSeekForward(int sec)
{
	wiiSeekForward = sec;
}

void wiiSetSeekBackward(int sec)
{
	wiiSeekBackward = sec;
}

void wiiFastForward()
{
	wiiSeek(wiiSeekForward, 0);
}

void wiiRewind()
{
	wiiSeek(-wiiSeekBackward, 0);
}

// next/previous video: end the current file as if it had finished, so the
// normal end-of-file path runs (resume point saved, FindNextFile() picks the
// file chosen by the GUI)
// the previous / next buttons of the bar on a DVD: scene / episode (in the
// player's loop, wii_dvd_scene)
void wiiDVDScene(int dir)
{
	if(!playing_file || controlledbygui == 2)
		return;
	wii_dvd_scene_request = dir;
	if(wiiIsPaused())
		wiiPause(); // the pause loop only wakes up on a command
}

void wiiSkipFile()
{
	if(!playing_file || controlledbygui == 2)
		return;
	wii_skip_request = 2; // the user's (1: the pictures are over)
	if(wiiIsPaused())
		wiiPause(); // the pause loop only wakes up on a command
}

void wiiSync()
{
	wiiSeek(-2, 0);
}

double wiiGetTimeLength()
{
	if(!playing_file || controlledbygui == 2)
		return 0;

	//if(!mpctx->demuxer || !mpctx->stream)
		//return 0;

	//if(mpctx->eof || mpctx->d_audio->eof || mpctx->stream->eof)
		//return 0;

	return demuxer_get_time_length(mpctx->demuxer);
}

double wiiGetTimePos()
{
	if(!playing_file || controlledbygui == 2)
		return 0;

	//if(!mpctx->demuxer || !mpctx->stream)
		//return 0;

	//if(mpctx->eof || mpctx->d_audio->eof || mpctx->stream->eof)
		//return 0;

	if (!mpctx->sh_video && mpctx->sh_audio && mpctx->audio_out)
		return playing_audio_pts(mpctx->sh_audio, mpctx->d_audio, mpctx->audio_out);

	return wii_current_time();
}

void wiiGetTimeDisplay(char * buf)
{
	if(!playing_file || controlledbygui == 2)
		return;

	//if(!mpctx->demuxer || !mpctx->d_audio || !mpctx->stream || mpctx->eof || mpctx->d_audio->eof || mpctx->stream->eof)
		//return;

	int len = demuxer_get_time_length(mpctx->demuxer);
	int pts = wii_current_time();

	sprintf(buf, "%02d:%02d:%02d / %02d:%02d:%02d",
		pts/3600,(pts/60)%60,pts%60,
		len/3600,(len/60)%60,len%60);
}

void wiiGetDroppedFrames(char * buf)
{
	if(!playing_file || controlledbygui == 2)
		return;

	// This makes the counter disappear before the video ends.
	//if(!mpctx->demuxer || !mpctx->d_audio || !mpctx->stream || mpctx->d_audio->eof || mpctx->stream->eof)
		//return;
// find_prob
	sprintf(buf, "Dropped Frames: %2d",
	//sprintf(buf, "AV:%.2f, MP:%2.2f, D:%.1f",
		//find_prob);
		drop_frame_cnt);
	//	find_prob, mpctx->delay, -audio_delay - 30);

        //static vu16* const _vigReg = (vu16*)0xCC002030;
		//sprintf(buf, "0x%X", *_vigReg);

    //mpctx->demuxer->file_format
	//sprintf(buf, "%9.16f",
		//mpctx->sh_video->fps);
}

void wiiGetMemory(char * buf)
{
	if(!playing_file || controlledbygui == 2)
		return;

	sprintf(buf, "m1(%.2f) m2(%.2f) cache:%d%%",
		((float)((char*)SYS_GetArena1Hi()-(char*)SYS_GetArena1Lo()))/0x100000,
								 ((float)((char*)SYS_GetArena2Hi()-(char*)SYS_GetArena2Lo()))/0x100000,
		(int)cache_fill_status);
}

// the audio track playing: its place among the file's tracks (0 = the
// first), how many there are, its language ("jpn"; empty if unknown); -1:
// none. For the window shown by the Down key (input.cpp, user 21/11)
int wiiGetAudioTrack(int *count, char *lang, int len)
{
	*count = 0;
	if(lang && len > 0) lang[0] = 0;
	if(!playing_file || controlledbygui == 2 || !mpctx->demuxer || !mpctx->demuxer->audio)
		return -1;
	int id = mpctx->demuxer->audio->id, cur = -1, n = 0;
	for(int i = 0; i < MAX_A_STREAMS; i++)
		if(mpctx->demuxer->a_streams[i])
		{
			if(i == id) cur = n;
			n++;
		}
	*count = n;
	if(id >= 0 && lang && len > 0)
	{
		char l[40] = "";
		demuxer_audio_lang(mpctx->demuxer, id, l, sizeof(l));
		if(strcmp(l, MSGTR_Unknown) != 0)
			snprintf(lang, len, "%s", l);
	}
	return cur;
}

// WiiMC+ (24/11, the panel "Audio and subtitles"): the tracks of a kind
// (0 audio, 1 subtitles) with their names: a language code (isLang 1) or a
// file name (0). Returns how many; *cur the one in use (-1 none / off).
// Read by the GUI thread, as wiiGetAudioTrack.
int wiiListTracks(int kind, char names[][48], int *isLang, int max, int *cur)
{
	int n = 0;
	*cur = -1;
	if(!playing_file || controlledbygui == 2 || !mpctx->demuxer)
		return 0;
	if(kind == 0)
	{
		if(!mpctx->demuxer->audio)
			return 0;
		int id = mpctx->demuxer->audio->id;
		for(int i = 0; i < MAX_A_STREAMS && n < max; i++)
			if(mpctx->demuxer->a_streams[i])
			{
				char l[40] = "";
				demuxer_audio_lang(mpctx->demuxer, i, l, sizeof(l));
				snprintf(names[n], 48, "%s", strcmp(l, MSGTR_Unknown) ? l : "");
				isLang[n] = 1;
				if(i == id) *cur = n;
				n++;
			}
		return n;
	}
	// not listed: the forced subtitles (they come by themselves, select_subtitle)
	// and the empty numbers of a DVD (mp_sub_name_at gives -1)
	int shown, total = mp_sub_count(mpctx, &shown);
	for(int i = 0; i < total && n < max; i++)
	{
		if(mp_sub_forced_at(mpctx, i))
			continue;
		isLang[n] = mp_sub_name_at(mpctx, i, names[n], 48);
		if(isLang[n] < 0)
			continue;
		if(i == shown) *cur = n;
		n++;
	}
	return n;
}

// the place for the property "sub" of the n-th listed subtitles (-1 none)
static int wii_sub_pos_of(int index)
{
	char name[48];
	int shown, total = mp_sub_count(mpctx, &shown);
	for(int i = 0, n = 0; i < total; i++)
	{
		if(mp_sub_forced_at(mpctx, i) || mp_sub_name_at(mpctx, i, name, sizeof(name)) < 0)
			continue;
		if(n++ == index)
			return i;
	}
	return -1;
}

// WiiMC+: what the disc says the n-th listed subtitles are for (0: not said)
int wiiSubKind(int index)
{
	extern int mp_sub_dvd_kind_at(MPContext *mpctx, int pos);
	int pos;
	if(!playing_file || controlledbygui == 2 || !mpctx->demuxer)
		return 0;
	pos = wii_sub_pos_of(index);
	return pos < 0 ? 0 : mp_sub_dvd_kind_at(mpctx, pos);
}

// WiiMC+: a track chosen in the panel (index as wiiListTracks; subtitles
// -1 = none). Audio: as many "next track" as needed (the next track never
// goes through "no sound", command.c); MPlayer's thread does them in order.
void wiiSelectTrack(int kind, int index)
{
	char names[16][48];
	int isLang[16], cur;
	int n = wiiListTracks(kind, names, isLang, 16, &cur);
	if(kind == 0)
	{
		if(n < 2 || index < 0 || index >= n || cur < 0 || index == cur)
			return;
		for(int s = (index - cur + n) % n; s > 0; s--)
			wiiSetProperty(MP_CMD_SWITCH_AUDIO, 0);
		return;
	}
	if(index < -1 || index >= n)
		return;
	// "none" brings back the forced subtitles chosen by themselves, if any
	int pos = index < 0 ? wii_forced_pos : wii_sub_pos_of(index);
	mp_cmd_t *cmd = calloc(1, sizeof(*cmd));
	cmd->id = MP_CMD_SUB_SELECT;
	cmd->name = strdup("sub");
	cmd->nargs = 1;
	cmd->args[0].type = MP_CMD_ARG_INT;
	cmd->args[0].v.i = pos; // the property "sub" is set to it (-1 none)
	mp_input_queue_cmd(cmd);
}

// the subtitles shown, as mplayer writes them ("(1) eng", "disabled"); for
// the window shown by the Up key
void wiiGetSubText(char *buf, int len)
{
	buf[0] = 0;
	if(!playing_file || controlledbygui == 2)
		return;
	char *s = NULL;
	if(mp_property_do("sub", M_PROPERTY_PRINT, &s, mpctx) == M_PROPERTY_OK && s)
	{
		snprintf(buf, len, "%s", s);
		free(s);
	}
}

// debug panel: state of the read-ahead cache (and FTP counters)
void wiiGetCacheDebug(char * buf, int len)
{
	if(!playing_file || controlledbygui == 2 || !mpctx->stream)
		return;
	cache_debug_info(mpctx->stream, buf, len);
}

void wiiGetNetDebug(char * buf, int len)
{
	if(!playing_file || controlledbygui == 2)
		return;
	if(strncmp(fileplaying, "ftp", 3) == 0)
		ftpGetStats(buf, len);
}

void wiiGetFPS(char * buf)
{
	if(!playing_file || controlledbygui == 2)
		return;

	sh_audio_t *const sh_audio = mpctx->sh_audio;
    sh_video_t *const sh_video = mpctx->sh_video;

	sprintf(buf, "%dx%d %5.3f %dkHz %dch",
			sh_video->disp_w, sh_video->disp_h, sh_video->fps, sh_audio ? sh_audio->samplerate / 1000 : 0, sh_audio ? sh_audio->channels : 0);

	// make use of this debug setting
	//debug_30fps = true;

	//(int)(sh_audio->i_bps * 8 / 1000), (int)(sh_video->i_bps * 8 / 1024)
}

void wiiSetDVDDevice(char * dev)
{
	if(dvd_device)
	{
		free(dvd_device);
		dvd_device = NULL;
	}

	if(!dev)
		return;

	dvd_device = strdup(dev);
}

bool wiiAudioOnly()
{
	if(!playing_file || controlledbygui == 2)
		return false;

	if(mpctx->sh_video || !mpctx->sh_audio || mpctx->eof)
		return false;

	return true;
}

char * wiiGetMetaTitle()
{
	//if(mpctx->sh_audio->format == 22127) { // OGG VORBIS
		//loop_st_point = ogg_loopstart != NULL ? atoi(ogg_loopstart) / mpctx->sh_audio->samplerate : 0;
		//return ogg_title;
	//}

	return get_metadata(META_INFO_TITLE);
}

char * wiiGetMetaArtist()
{
	return get_metadata(META_INFO_ARTIST);
}

char * wiiGetMetaAlbum()
{
	return get_metadata(META_INFO_ALBUM);
}

char * wiiGetMetaYear()
{
	return get_metadata(META_INFO_YEAR);
}

extern int screenheight;
extern int screenwidth;

void wiiUpdatePointer(int x, int y)
{
	x=(int)x*(double)vo_screenwidth/screenwidth;
	y=(int)y*(double)vo_screenheight/screenheight;

	// only when it moves: a command every frame (and a search of the buttons
	// for each) slowed the disc's menu down (user 07/12)
	static int lastx = -1000, lasty = -1000;
	if (abs(x - lastx) < 3 && abs(y - lasty) < 3)
		return;
	lastx = x;
	lasty = y;

	mp_cmd_t *cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_SET_MOUSE_POS;
	cmd->name=strdup("set_mouse_pos");
	cmd->nargs = 2;
	cmd->args[0].v.i = x;
	cmd->args[1].v.i = y;
	mp_input_queue_cmd(cmd);
}

void wiiDVDNav(int command)
{
	if (!playing_file || controlledbygui == 2)
		return;

	if(!mpctx->stream || mpctx->stream->type != STREAMTYPE_DVDNAV)
	{
		printf("dvdnav: key %d not sent (not a disc menu: %s)\n", command, mpctx->stream ? "dvd://" : "no stream");
		return;
	}

	mp_cmd_t *cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_DVDNAV;
	cmd->name=strdup("dvdnav");
	cmd->nargs = 1;

	switch(command)
	{
		case MP_CMD_DVDNAV_UP:
			cmd->args[0].v.s = strdup("up"); break;
		case MP_CMD_DVDNAV_DOWN:
			cmd->args[0].v.s = strdup("down"); break;
		case MP_CMD_DVDNAV_LEFT:
			cmd->args[0].v.s = strdup("left"); break;
		case MP_CMD_DVDNAV_RIGHT:
			cmd->args[0].v.s = strdup("right"); break;
		case MP_CMD_DVDNAV_MENU:
			cmd->args[0].v.s = strdup("menu"); break;
		case MP_CMD_DVDNAV_SELECT:
			cmd->args[0].v.s = strdup("select"); break;
		case MP_CMD_DVDNAV_PREVMENU:
			cmd->args[0].v.s = strdup("prev"); break;
		case MP_CMD_DVDNAV_MOUSECLICK:
			cmd->args[0].v.s = strdup("mouse"); break;
	}
	mp_input_queue_cmd(cmd);
}

#include "libdvdnav/dvdnav/dvdnav.h"

typedef struct {
  dvdnav_t *       dvdnav;              /* handle to libdvdnav stuff */
  char *           filename;            /* path */
  unsigned int     duration;            /* in milliseconds */
  int              mousex, mousey;
  int              title;
  unsigned int     spu_clut[16];
  dvdnav_highlight_event_t hlev;
  int              still_length;        /* still frame duration */
  unsigned int     state;
} dvdnav_priv_t;

bool wiiPlayingDVD()
{
	if(!playing_file || !mpctx->stream)
		return false;

	if (mpctx->stream->type == STREAMTYPE_DVD || mpctx->stream->type == STREAMTYPE_DVDNAV)
		return true;

	return false;
}

bool wiiInDVDMenu()
{
	if(!playing_file || controlledbygui != 0)
		return false;

	if(!mpctx->stream || !mpctx->stream->priv || mpctx->stream->type != STREAMTYPE_DVDNAV)
		return false;

	dvdnav_priv_t* priv = mpctx->stream->priv;
	if(dvdnav_is_domain_vts(priv->dvdnav)) // playing video
		return false;

	return true;
}

void wiiSetCacheFill(int fill)
{
	orig_stream_cache_min_percent = fill;

	// only change fill for local streams
	if(filename && !wii_is_web(filename) && strncmp(filename,"mms:",5) != 0)
		stream_cache_min_percent = fill;
}

void wiiSetVolNorm0()
{
	//static const char nul_byte[1] = { 0x00 };
	//m_config_set_option(mconfig,"af_clr", nul_byte);

	mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_AF_CLR;
	cmd->name=strdup("af_clr");
	mp_input_queue_cmd(cmd);
}

void wiiSetVolNorm1()
{
	//m_config_set_option(mconfig,"af","volnorm=1:2.25");

	mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_AF_SWITCH;
	cmd->name=strdup("af_switch");
	mp_input_queue_cmd(cmd);
	cmd->args[0].v.s = strdup("volnorm=1:0.25");
}

void wiiSetVolNorm2()
{
	//m_config_set_option(mconfig,"af","volnorm=2:0.25");

	mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_AF_SWITCH;
	cmd->name=strdup("af_switch");
	mp_input_queue_cmd(cmd);
	cmd->args[0].v.s = strdup("volnorm=2:0.25");
}

void wiiSetLoopOn()
{
	if(mpctx->sh_video)
		m_config_set_option(mconfig,"loop","0");
	else
		m_config_set_option(mconfig,"loop","-1");
}

void wiiTHP()
{
	thp_vid = true;
}

// reserves in seconds (Settings): videos from home/devices, web videos, radios
void wiiSetReserves(int video, int online, int radio)
{
	if(video > 0) wii_video_reserve_sec = video;
	if(online > 0) wii_online_reserve_sec = online;
	if(radio > 0) wii_radio_reserve_sec = radio;
}

void wiiSetOnlineCacheFill(int fill)
{
	online_stream_cache_min_percent = fill;

	// only change fill for online streams
	if(filename && (wii_is_web(filename) || strncmp(filename,"mms:",5) == 0))
		stream_cache_min_percent = fill;
}

void wiiSetAutoResume(int enable)
{
	enable_restore_points = enable;
}

void wiiSetVolume(int vol)
{
	if(!mpctx->sh_audio)
		return;

	mixer_setvolume(&mpctx->mixer, vol, vol);
	
#if 1
//	printf("howMany: %d,,", vol);

	// Wii U volume using audio filter
	static vu16* const _vWii = (vu16*)0xCD8005A0;
	if (*_vWii == 0xCAFE) {
	//if (*_vWii != 0xCAFE) { //for dolphin testing
	mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=MP_CMD_AF_SWITCH;
	cmd->name=strdup("af_switch");
	mp_input_queue_cmd(cmd);
	char wiiu[16];
	//sprintf(wiiu, "volume=%d", vol<1?-99:vol/5); //control is very off
	int volAF = 0;
	if(vol > -1 && vol < 10)
		volAF = -16;
	else if(vol > 9 && vol < 20)
		volAF = -8;
	else if(vol > 19 && vol < 30)
		volAF = -6;
	else if(vol > 29 && vol < 40)
		volAF = -4;
	else if(vol > 39 && vol < 50)
		volAF = -2;
	else if(vol > 49 && vol < 60)
		volAF = 0;
	else if(vol > 59 && vol < 70)
		volAF = 2;
	else if(vol > 69 && vol < 80)
		volAF = 4;
	else if(vol > 79 && vol < 100)
		volAF = 8;
	else if(vol == 100)
		volAF = 16;
	
	sprintf(wiiu, "volume=%d", volAF); //control is not as accurate but works well
	cmd->args[0].v.s = strdup(wiiu);
	}
#endif
}

void wiiSetProperty(int command, float value)
{
	static float current_audio_delay = 0;
	
	mp_cmd_t * cmd = calloc( 1,sizeof( *cmd ) );
	cmd->id=command;
	cmd->nargs = 1;

	switch(command)
	{
		case MP_CMD_FRAMEDROPPING:
			cmd->name = strdup("frame_drop"); break;
		case MP_CMD_SWITCH_RATIO:
			cmd->name = strdup("switch_ratio"); ass_force_reload = 1; /*force_load_font = 1;*/ break;
		case MP_CMD_SWITCH_AUDIO:
			cmd->name = strdup("switch_audio"); break;
		case MP_CMD_AUDIO_DELAY:
			cmd->name = strdup("audio_delay"); break;
		case MP_CMD_SUB_VISIBILITY:
			cmd->name = strdup("sub_visibility"); break;
		case MP_CMD_SUB_DELAY:
			cmd->name = strdup("sub_delay"); break;
		case MP_CMD_SUB_SELECT:
			cmd->name = strdup("sub"); break;
		case MP_CMD_SUB_STEP:
			cmd->name = strdup("sub_step"); break;
	}

	switch(command)
	{
		case MP_CMD_SWITCH_AUDIO:
		case MP_CMD_SUB_SELECT:
			cmd->nargs = 0;
			break;
		case MP_CMD_FRAMEDROPPING:
			if(force_frame_dropping >= 0)
				cmd->args[0].v.i = force_frame_dropping;
			else
				cmd->args[0].v.i = (int)value;
			break;
		case MP_CMD_SUB_VISIBILITY:
			cmd->args[0].v.i = (int)value;
			break;
		case MP_CMD_AUDIO_DELAY:
			// MPlayer expects a relative value, so we need to convert
			cmd->args[0].v.f = value - current_audio_delay;
			current_audio_delay = value;
			break;
		default:
			cmd->args[0].v.f = value;
			break;
	}
	mp_input_queue_cmd(cmd);
}

void wiiSetCodepage(char *cp)
{
	if(!sub_visibility)
		return;

	if(sub_cp == NULL && cp[0] == 0) return; //cp not changed

	if(sub_cp)
	{
		if(strcmp(sub_cp,cp)==0) return; //cp not changed
		free(sub_cp);
	}

	if(cp == NULL || cp[0] == 0)
		sub_cp = NULL;
	else
		sub_cp = strdup(cp);

	//reload_subtitles();
	ass_force_reload = 1;
	//force_load_font = 1;
	vo_osd_changed(OSDTYPE_SUBTITLE);
}

void wiiSetAudioLanguage(char *lang)
{
	if(audio_lang && lang[0] != 0 && strcmp(lang, audio_lang) == 0)
		return;

	if(audio_lang)
		free(audio_lang);

	if(lang[0] == 0)
		audio_lang = NULL;
	else
		audio_lang = strdup(lang);
}

void wiiSetSubtitleLanguage(char *lang)
{
	if(!sub_visibility)
		return;

	if(dvdsub_lang && lang[0] != 0 && strcmp(lang, dvdsub_lang) == 0)
		return;

	if(dvdsub_lang)
		free(dvdsub_lang);

/*	if(lang[0] == 101 && lang[1] == 115) // es = Espa
		ext_lang = 1;
	else if (lang[0] == 101 && lang[1] == 110) // en = English
		ext_lang = 0;
	else
		ext_lang = 0; */

	if(lang[0] == 0)
		dvdsub_lang = NULL;
	else
		dvdsub_lang = strdup(lang);
	ass_force_reload = 1;
	//force_load_font = 1;

	vo_osd_changed(OSDTYPE_SUBTITLE);
}

void wiiSetSubtitleColor(char *color)
{
	if(!sub_visibility)
		return;

	if(ass_color && strcmp(color, ass_color) == 0)
		return;

	if(ass_color) free(ass_color);
	ass_color = strdup(color);
	if(ass_border_color) free(ass_border_color);
	if(strcmp(color, "00000000") == 0)
		ass_border_color = strdup("FFFFFF00");
	else
		ass_border_color = strdup("00000000");

	ass_force_reload = 1;
	//force_load_font = 1;
	reload_subtitles();
	vo_osd_changed(OSDTYPE_SUBTITLE);
}

float mplayer_ass_font_scale=1;

void wiiSetSubtitleSize(float size)
{
	if(!sub_visibility)
		return;

	if(mplayer_ass_font_scale == size)
		return;
	mplayer_ass_font_scale = size;
#ifdef CONFIG_ASS
	ass_force_reload = 1;
	//text_font_scale_factor = size;
	//osd_font_scale_factor = size;
	//force_load_font = 1;
#else
	text_font_scale_factor = size;
	osd_font_scale_factor = size;
	//force_load_font = 1;
#endif	
	vo_osd_changed(OSDTYPE_SUBTITLE);
}

bool wiiFindRestorePoint(char *filename, char *partitionlabel)
{
	int i;
	char *aux_partitionlabel;
	static char szEmptyStr[] = "";
	
	if(!filename)
		return false;
	
	aux_partitionlabel = (partitionlabel) ? partitionlabel : szEmptyStr;

	for(i=0; i<MAX_RESTORE_POINTS; i++)
	    if (match_restore_point(i, filename, aux_partitionlabel))
			return true;
	return false;
}

void wiiLoadRestorePoints(char *buffer, int size)
{
	int n, c, i = 0, lineptr = 0, fields;
	char *line = NULL, *pc;

	for(i=0; i<MAX_RESTORE_POINTS; i++)
	{
		restore_points[i].filename[0]='\0';
		restore_points[i].partitionlabel[0]='\0';
		restore_points[i].position=0;
		restore_points[i].hasPartitionlabel=false;
	}

	i=0;

	while(lineptr < size && i < MAX_RESTORE_POINTS)
	{
		// setup next line
		if(line)
		{
			free(line);
			line=NULL;
		}
		c = 0;
		while(lineptr+c <= size)
		{
			if(lineptr+c == size || buffer[lineptr+c] == '\n')
			{
				if(c == 0)
					break;
				
				line = strndup(&buffer[lineptr], c);
				
				if(!line)
					break;

				if(line[c-1] == '\r') line[c-1] = 0;
				break;
			}
			c++;
		}

		lineptr += c+1;
		
		if(!line)
			continue;
		
		pc = line;
		fields = 1;
		while (*pc) {
		    if (*pc == '\t') {
		        fields++;
		    }
		    pc++;
		}
		if (fields == 2) {
		    // "old" format: <filename>\t<position>
		    n = sscanf(line,"%[^\t]\t%i", restore_points[i].filename, &(restore_points[i].position));
		    if (n!=2)
		        continue;
		    restore_points[i].partitionlabel[0] = '\0';
		    restore_points[i].hasPartitionlabel = false;
		} else if (fields == 3) {
		    // "new" format: <filename>\t<position>\t<partitionlabel>
			n = sscanf(line,"%[^\t]\t%i%*[\t]%[^\n]", restore_points[i].filename, &(restore_points[i].position), restore_points[i].partitionlabel);
	    	if (n!=3) {
	    	    // empty patitionlabel
		        restore_points[i].partitionlabel[0] = '\0';
    		    n = sscanf(line,"%[^\t]\t%i\t", restore_points[i].filename, &(restore_points[i].position));
                if (n!=2)
    		        continue;
    		}
		    restore_points[i].hasPartitionlabel = true;
		} else {
		    // malformed restore point
		    continue;
		}
		i++;
	}
	if(line) free(line);
}

char * wiiSaveRestorePoints(char * path)
{
	int i;
	char tmppath[MAXPATHLEN+100];
	char *buff = mem2_malloc(MAX_RESTORE_POINTS*1024 + 1024, MEM2_OTHER);

	if(!buff)
		return NULL;

	buff[0] = 0;

	for(i=0; i<MAX_RESTORE_POINTS; i++)
	{
		if(restore_points[i].filename[0]=='\0')
			continue;
        
        if (restore_points[i].hasPartitionlabel)
		    sprintf(tmppath,"%s\t%i\t%s\n", restore_points[i].filename, restore_points[i].position, restore_points[i].partitionlabel);
		else
		    sprintf(tmppath,"%s\t%i\n", restore_points[i].filename, restore_points[i].position);
		    
		strcat(buff,tmppath);
	}
	return buff;
}

#endif
