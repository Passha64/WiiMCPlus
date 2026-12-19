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

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <sys/types.h>
#include <sys/stat.h>
#if !defined(__MINGW32__) && !defined(GEKKO)
#include <sys/ioctl.h>
#include <sys/wait.h>
#endif
#include <fcntl.h>
#include <strings.h>
#include <assert.h>

#include "config.h"

#if HAVE_WINSOCK2_H
#include <winsock2.h>
#endif

#include "mp_msg.h"
#include "help_mp.h"
#include "osdep/shmem.h"
#include "osdep/timer.h"
#include "network.h"
#include "stream.h"
#include "libmpdemux/demuxer.h"
#include "libavutil/common.h"
#include "libavutil/intreadwrite.h"

#include "m_option.h"
#include "m_struct.h"

#include "cache2.h"
#ifdef GEKKO
#include "../../devices/netmanager.h" // a lost connection: the rule of netretry.cpp
#endif

static int (*stream_check_interrupt_cb)(int time) = NULL;

extern const stream_info_t stream_info_bd;
extern const stream_info_t stream_info_vcd;
extern const stream_info_t stream_info_cdda;
extern const stream_info_t stream_info_netstream;
extern const stream_info_t stream_info_pnm;
extern const stream_info_t stream_info_asf;
extern const stream_info_t stream_info_rtsp;
extern const stream_info_t stream_info_rtp;
extern const stream_info_t stream_info_udp;
extern const stream_info_t stream_info_http1;
#ifdef GEKKO
extern const stream_info_t stream_info_hls; // stream_hls.c: TV channels (fix211)
#endif
extern const stream_info_t stream_info_http2;
extern const stream_info_t stream_info_dvb;
extern const stream_info_t stream_info_tv;
extern const stream_info_t stream_info_radio;
extern const stream_info_t stream_info_pvr;
extern const stream_info_t stream_info_ftp;
extern const stream_info_t stream_info_vstream;
extern const stream_info_t stream_info_dvdnav;
extern const stream_info_t stream_info_smb;
extern const stream_info_t stream_info_sdp;
extern const stream_info_t stream_info_rtsp_sip;

extern const stream_info_t stream_info_cue;
extern const stream_info_t stream_info_null;
extern const stream_info_t stream_info_mf;
extern const stream_info_t stream_info_ffmpeg;
extern const stream_info_t stream_info_file;
extern const stream_info_t stream_info_ifo;
extern const stream_info_t stream_info_dvd;
extern const stream_info_t stream_info_bluray;

static const stream_info_t* const auto_open_streams[] = {
  &stream_info_bd,
#ifdef CONFIG_VCD
  &stream_info_vcd,
#endif
#ifdef CONFIG_CDDA
  &stream_info_cdda,
#endif
#ifdef CONFIG_NETWORKING
  #if !defined(GEKKO)
  &stream_info_netstream,
  #endif
#ifdef GEKKO
  &stream_info_hls, // before http: takes only .m3u8 addresses
#endif
  &stream_info_http1,
  &stream_info_asf,
  &stream_info_pnm,
  #if !defined(GEKKO)
  &stream_info_rtsp,
  #endif
#ifdef CONFIG_LIVE555
  &stream_info_sdp,
  &stream_info_rtsp_sip,
#endif
  &stream_info_rtp,
  &stream_info_udp,
  &stream_info_http2,
#endif
#ifdef CONFIG_DVBIN
  &stream_info_dvb,
#endif
#ifdef CONFIG_TV
  &stream_info_tv,
#endif
#ifdef CONFIG_RADIO
  &stream_info_radio,
#endif
#ifdef CONFIG_PVR
  &stream_info_pvr,
#endif
#ifdef CONFIG_FTP
  &stream_info_ftp,
#endif
#ifdef CONFIG_VSTREAM
  &stream_info_vstream,
#endif
#ifdef CONFIG_LIBSMBCLIENT
  &stream_info_smb,
#endif
  &stream_info_cue,
#ifdef CONFIG_DVDREAD
  &stream_info_ifo,
  &stream_info_dvd,
#endif
#ifdef CONFIG_DVDNAV
  &stream_info_dvdnav,
#endif
#ifdef CONFIG_LIBBLURAY
  &stream_info_bluray,
#endif
#ifdef CONFIG_FFMPEG
  &stream_info_ffmpeg,
#endif

  &stream_info_null,
  &stream_info_mf,
  &stream_info_file,
  NULL
};

static stream_t* open_stream_plugin(const stream_info_t* sinfo, const char* filename,
                                    int mode, char** options, int* file_format,
                                    int* ret, char** redirected_url)
{
  void* arg = NULL;
  stream_t* s;
  m_struct_t* desc = (m_struct_t*)sinfo->opts;

  // Parse options
  if(desc) {
    arg = m_struct_alloc(desc);
    if(sinfo->opts_url) {
      m_option_t url_opt =
	{ "stream url", arg , CONF_TYPE_CUSTOM_URL, 0, 0 ,0, sinfo->opts };
      if(m_option_parse(&url_opt,"stream url",filename,arg,M_CONFIG_FILE) < 0) {
	mp_msg(MSGT_OPEN,MSGL_ERR, MSGTR_URLParsingFailed,filename);
	m_struct_free(desc,arg);
	return NULL;
      }
    }
    if(options) {
      int i;
      for(i = 0 ; options[i] != NULL ; i += 2) {
	mp_msg(MSGT_OPEN,MSGL_DBG2, "Set stream arg %s=%s\n",
	       options[i],options[i+1]);
	if(!m_struct_set(desc,arg,options[i],options[i+1]))
	  mp_msg(MSGT_OPEN,MSGL_WARN, MSGTR_FailedSetStreamOption,
		 options[i],options[i+1]);
      }
    }
  }
  s = new_stream(-2,-2);
  s->capture_file = NULL;
  s->url=strdup(filename);
  s->flags |= mode;
  *ret = sinfo->open(s,mode,arg,file_format);
  if((*ret) != STREAM_OK) {
#ifdef CONFIG_NETWORKING
    if (*ret == STREAM_REDIRECTED && redirected_url) {
        if (s->streaming_ctrl && s->streaming_ctrl->url
            && s->streaming_ctrl->url->url)
          *redirected_url = strdup(s->streaming_ctrl->url->url);
        else
          *redirected_url = NULL;
    }
    streaming_ctrl_free(s->streaming_ctrl);
#endif
    free(s->url);
    free(s);
    return NULL;
  }
  if(s->type <= -2)
    mp_msg(MSGT_OPEN,MSGL_WARN, MSGTR_StreamNeedType);
  if(s->flags & MP_STREAM_SEEK && !s->seek)
    s->flags &= ~MP_STREAM_SEEK;
  if(s->seek && !(s->flags & MP_STREAM_SEEK))
    s->flags |= MP_STREAM_SEEK;

  s->mode = mode;

  mp_msg(MSGT_OPEN,MSGL_V, "STREAM: [%s] %s\n",sinfo->name,filename);
  mp_msg(MSGT_OPEN,MSGL_V, "STREAM: Description: %s\n",sinfo->info);
  mp_msg(MSGT_OPEN,MSGL_V, "STREAM: Author: %s\n", sinfo->author);
  mp_msg(MSGT_OPEN,MSGL_V, "STREAM: Comment: %s\n", sinfo->comment);

  return s;
}


stream_t* open_stream_full(const char* filename,int mode, char** options, int* file_format) {
  int i,j,l,r;
  const stream_info_t* sinfo;
  stream_t* s;
  char *redirected_url = NULL;

  for(i = 0 ; auto_open_streams[i] ; i++) {
    sinfo = auto_open_streams[i];
    if(!sinfo->protocols) {
      mp_msg(MSGT_OPEN,MSGL_WARN, MSGTR_StreamProtocolNULL, sinfo->name);
      continue;
    }
    for(j = 0 ; sinfo->protocols[j] ; j++) {
      l = strlen(sinfo->protocols[j]);
      // l == 0 => Don't do protocol matching (ie network and filenames)
      if((l == 0 && !strstr(filename, "://")) ||
         ((strncasecmp(sinfo->protocols[j],filename,l) == 0) &&
		      (strncmp("://",filename+l,3) == 0))) {
	*file_format = DEMUXER_TYPE_UNKNOWN;
	s = open_stream_plugin(sinfo,filename,mode,options,file_format,&r,
				&redirected_url);
	if(s) return s;
	if(r == STREAM_REDIRECTED && redirected_url) {
	  mp_msg(MSGT_OPEN,MSGL_V, "[%s] open %s redirected to %s\n",
		 sinfo->info, filename, redirected_url);
	  s = open_stream_full(redirected_url, mode, options, file_format);
	  free(redirected_url);
	  return s;
	}
	else if(r != STREAM_UNSUPPORTED) {
	  mp_msg(MSGT_OPEN,MSGL_ERR, MSGTR_FailedToOpen,filename);
	  return NULL;
	}
	break;
      }
    }
  }

  mp_msg(MSGT_OPEN,MSGL_ERR, MSGTR_StreamCantHandleURL,filename);
  return NULL;
}

stream_t* open_output_stream(const char* filename, char** options) {
  int file_format; //unused
  if(!filename) {
    mp_msg(MSGT_OPEN,MSGL_ERR,MSGTR_StreamNULLFilename);
    return NULL;
  }

  return open_stream_full(filename,STREAM_WRITE,options,&file_format);
}

//=================== STREAMER =========================

void stream_capture_do(stream_t *s)
{
  if (fwrite(s->buffer, s->buf_len, 1, s->capture_file) < 1) {
    mp_msg(MSGT_GLOBAL, MSGL_ERR, MSGTR_StreamErrorWritingCapture,
           strerror(errno));
    fclose(s->capture_file);
    s->capture_file = NULL;
  }
}

static int stream_reconnect(stream_t *s)
{
#define MAX_RECONNECT_RETRIES 5
#define RECONNECT_SLEEP_MS 1000
    int retry = 0;
    off_t pos = s->pos;
    // Seeking is used as a hack to make network streams
    // reopen the connection, ideally they would implement
    // e.g. a STREAM_CTRL_RECONNECT to do this
    do {
        if (retry >= MAX_RECONNECT_RETRIES)
            return 0;
        if (retry) usec_sleep(RECONNECT_SLEEP_MS * 1000);
        retry++;
        s->eof=1;
        stream_reset(s);
    } while (stream_seek_internal(s, pos) >= 0 || s->pos != pos); // seek failed
    return 1;
}

#ifdef GEKKO
// network reconnect support (http): set by the player after a long pause, so
// the next read reopens the connection at the current position; the fd of the
// connection being read is kept so the player can wake up a blocked recv()
volatile int stream_net_reconnect = 0;

// the stream of a channel's list or key being read whole (stream_hls.c):
// its end is where the server closes (fix270)
stream_t *wii_hls_text_stream = NULL;
volatile int stream_net_active_fd = -1;
extern int controlledbygui;
extern int wii_hls_active;
volatile int wii_radio_reconnecting = 0; // the cache thread is connecting a radio again
volatile int wii_radio_try_fd = -1;      // its new connection, while it waits for the answer (http.c)
volatile unsigned wii_radio_try_ms = 0;  // since when
volatile int wii_radio_gave_up = 0;      // ... and gave up after 30 s (mplayer.c: the message)
volatile int wii_radio_put_off = 0; // fix548: put off by the menu, to do again at Resume
static volatile unsigned wii_net_data_ms = 0; // the last data from the network

// the supervisor (main/player.cpp): MPlayer is stuck; a read waiting on the
// network gets an error at once (the socket is closed), so the file can end
void wii_stream_kick(void)
{
  extern int net_shutdown(int s, unsigned int how);
  extern volatile int wii_test_hang; // mplayer.c: the test's "stuck read" ends too
  int fd = stream_net_active_fd;
  if(wii_test_hang != 2) // 2: stuck for good (the test "video-bloccato-sempre")
    wii_test_hang = 0;
  printf("player: supervisor: %s\n", fd >= 0 ? "the network read is stopped (socket closed)" : "no network read to stop");
  if(fd >= 0)
    net_shutdown(fd, 2);
}

// a live radio whose server keeps the connection open and sends nothing: the
// read waits (the receive timeout is not always kept). After 8 s without data
// the connection is closed, the read fails and the radio reconnects. Called
// by whoever waits for its data (cache_read, the player's buffering loop)
void wii_radio_kick(stream_t *s)
{
  extern int net_shutdown(int s, unsigned int how);
  unsigned now;
  int fd = stream_net_active_fd;
  // reconnecting: the new connection waits for the server's answer with no
  // limit of its own; closed after 8 s of silence, the next try follows
  if(wii_radio_reconnecting)
  {
    int tfd = wii_radio_try_fd;
    now = (unsigned)GetTimerMS();
    if(tfd >= 0 && now - wii_radio_try_ms >= 8000)
    {
      printf("radio: no answer to the reconnection for 8 s, closing it\n");
      wii_radio_try_ms = now;
      net_shutdown(tfd, 2);
    }
    return;
  }
  if(!s || s->type != STREAMTYPE_STREAM || s->end_pos > 0 || s->seek || wii_hls_active ||
     wii_radio_gave_up || fd < 0 || !wii_net_data_ms)
    return;
  now = (unsigned)GetTimerMS();
  if(now - wii_net_data_ms < 8000)
    return;
  printf("radio: nothing for 8 s, closing the connection\n");
  wii_net_data_ms = now; // once every 8 s
  net_shutdown(fd, 2);
}
// set by the cache thread while it reads: reconnecting only makes sense while
// playing. Playlist parsing (online media folders) seeks around in pages from
// servers that cannot seek, and retrying there stalled the menu for minutes.
volatile int stream_net_in_cache = 0;
extern int stop_cache_thread; // cache2.c: set when the cache (file) is being closed
volatile int wii_stream_closing = 0; // set by the player when the file has ended (mplayer.c)
int wii_net_read_errors = 0; // failed network reads of the current file (reset per file in mplayer.c)

// A connection lost while playing (web video, DLNA video, radio): the network
// manager's rule decides how long to wait and what for (netretry.cpp,
// docs/NETWORK.md "Lost while playing"); here only the tries are made.
volatile int wii_net_gave_up = 0;            // NET_RETRY_NO_NETWORK / NO_SERVER: the file ends with a message, never the next one (mplayer.c)
volatile int wii_stream_reconnecting = 0;    // the cache thread is waiting for / connecting a video again
static NetRetry wii_video_retry;             // the lost connection of the video, until data comes again
static int wii_video_retrying = 0;
static unsigned wii_retry_data_since = 0;   // a radio: sound again since (ms), 0: not yet
// a web file whose server answers and closes without a single byte (RiiTube
// with a live it does not send: "200 OK", then nothing, user's log 02/12).
// Before, it was retried as a lost radio for 75 s, then "format not
// recognized". Now 3 empty answers in a row (the first and 2 tries) end the
// file with its own message (mplayer.c, menu_errors.cpp: WII_NET_EMPTY)
#define WII_EMPTY_ANSWERS_MAX 3
static int wii_empty_answers = 0;
volatile int wii_net_empty = 0;             // given up: the server sends nothing (mplayer.c)
// a web file sent with no length and no seek (RiiTube: yt-dlp's output as it
// comes) whose first bytes are a container that ends (MP4, Matroska, AVI,
// FLV): when the server closes the connection cleanly the file is all here.
// Before, it was taken for a radio that lost its connection: asked for again
// and again for a minute (each time converted again by RiiTube), then "the
// server does not answer" (user's log 28/11). Read by mplayer.c (seek)
int wii_stream_finite = 0;
// its length once the server closed cleanly (0: still coming). The cache
// thread reads its own copy of the stream: the player's copy does not see
// the end_pos set here, so it is told this way
volatile long long wii_stream_complete = 0;
// the last answer of a web server: "application/octet-stream" (or no type)
// and no length, a file sent as it is made (http.c). RiiTube's Dailymotion
// and some Vimeo videos come as MPEG-TS, whose start does not say it ends
int wii_http_octet = 0;

// a new file: nothing left of the last one's lost connection (mplayer.c)
void wii_stream_new_file(void)
{
  if(wii_video_retrying)
    NetRetryEnd(&wii_video_retry);
  wii_video_retrying = 0;
  wii_retry_data_since = 0;
  wii_stream_reconnecting = 0;
  wii_net_gave_up = 0;
  wii_empty_answers = 0;
  wii_net_empty = 0;
  wii_stream_finite = 0;
  wii_stream_complete = 0;
}

// the first bytes of a web stream: a container with an end (see above)
static int wii_finite_container(const unsigned char *b, int n)
{
  if(n >= 8 && (!memcmp(b + 4, "ftyp", 4) || !memcmp(b + 4, "moov", 4) || !memcmp(b + 4, "mdat", 4) ||
                !memcmp(b + 4, "free", 4) || !memcmp(b + 4, "wide", 4)))
    return 1; // MP4, MOV
  if(n >= 4 && b[0] == 0x1a && b[1] == 0x45 && b[2] == 0xdf && b[3] == 0xa3)
    return 1; // Matroska, WebM
  if(n >= 4 && (!memcmp(b, "RIFF", 4) || !memcmp(b, "FLV", 3)))
    return 1;
  return 0;
}

// the player is closing the file (B, Home, next file): every wait gives up
static bool wii_player_stops(void)
{
  return stop_cache_thread || wii_stream_closing || controlledbygui == 2;
}

static const char *wii_stream_host(stream_t *s)
{
  static char dev[16];
  int n = 0;
  if(s->streaming_ctrl && s->streaming_ctrl->url && s->streaming_ctrl->url->hostname)
    return s->streaming_ctrl->url->hostname;
  // a file on a network device ("smb1:/...", "ftp1:/..."): the device's
  // name, a server in the home network for the rule (no dot)
  while(s->url && s->url[n] && s->url[n] != ':' && n < (int)sizeof(dev) - 1)
  {
    dev[n] = s->url[n];
    n++;
  }
  dev[n] = 0;
  return dev;
}

// a file on a network share (SMB, FTP): MPlayer reads it as a file, the
// device (smb2_devoptab.c, ftp_devoptab.c) talks to the server
static int wii_device_file(stream_t *s)
{
  return s->type == STREAMTYPE_FILE && s->url &&
    (!strncmp(s->url, "smb", 3) || !strncmp(s->url, "ftp", 3));
}

// a video over http (seekable, with a length) or a file on a share (SMB,
// FTP: the device reconnects at the next read; 19/11, the user: "as Online
// Media and DLNA") lost its connection before the end: connect again at the
// same position, as long as the rule says. True:
// connected again (the next read goes on from there). False: given up (the
// reason in wii_net_gave_up) or the file is closing. Before (up to 389): 8
// tries in about 8 s, then the end of the file - and the next episode
static int wii_video_reconnect(stream_t *s)
{
  off_t pos = s->pos;
  NetRetryResult res;
  if(wii_net_gave_up)
    return 0; // given up once: the file ends with the message, no new wait
  if(!wii_video_retrying)
  {
    NetRetryBegin(&wii_video_retry, wii_stream_host(s));
    wii_video_retrying = 1;
    printf("stream: connection lost at %lld/%lld (%s)\n", (long long)pos, (long long)s->end_pos, wii_video_retry.host);
  }
  wii_stream_reconnecting = 1;
  for(;;)
  {
    res = NetRetryWait(&wii_video_retry, wii_player_stops);
    if(res != NET_RETRY_AGAIN)
      break;
    printf("stream: reconnecting at %lld\n", (long long)pos);
    if(s->seek(s, pos) > 0 && s->fd >= 0)
    {
      wii_stream_reconnecting = 0;
      return 1; // the rule ends at the first data (stream_read_internal)
    }
  }
  wii_stream_reconnecting = 0;
  if(res == NET_RETRY_STOPPED && !wii_stream_closing && controlledbygui != 2)
  {
    // only the cache thread stopped: the video went to the menu (Home). Not
    // the end of the file: the wait goes on when the video does (the next
    // read fails again and comes back here, the same wait and its times)
    printf("stream: the video went to the menu, the wait goes on with it\n");
    return 1;
  }
  NetRetryEnd(&wii_video_retry);
  wii_video_retrying = 0;
  if(res == NET_RETRY_NO_NETWORK || res == NET_RETRY_NO_SERVER)
    wii_net_gave_up = res;
  return 0;
}
#endif

int stream_read_internal(stream_t *s, void *buf, int len)
{
#ifdef GEKKO
  static int _try=0;
#endif
  int orig_len = len;
  // we will retry even if we already reached EOF previously.
  switch(s->type){
  case STREAMTYPE_STREAM:
#ifdef CONFIG_NETWORKING
    if( s->streaming_ctrl!=NULL && s->streaming_ctrl->streaming_read ) {
#ifdef GEKKO
      if(stream_net_in_cache && stream_net_reconnect && s->seek && s->end_pos > 0 && s->pos < s->end_pos) {
        stream_net_reconnect = 0;
        printf("stream: reconnecting at %lld after a long pause\n", (long long)s->pos);
        s->seek(s, s->pos);
      }
      // already at the end of the file: don't ask the server for more. A
      // server that keeps the connection open (archive.org) sends nothing and
      // the read waited for its timeout, so the cache thread could not follow
      // the demuxer back to the start after it read the ID3 tag at the end of
      // an MP3: the seek failed and the file was "not supported"
      if(s->end_pos > 0 && s->pos >= s->end_pos) {
        s->eof=1;
        s->buf_pos=s->buf_len=0;
        return 0;
      }
      stream_net_active_fd = s->fd;
#endif
      len=s->streaming_ctrl->streaming_read(s->fd, buf, len, s->streaming_ctrl);
      // no length, no seek: what kind of file it is, from its start
      if(s->pos == 0 && len >= 8 && s->end_pos <= 0 && !s->seek && !wii_hls_active)
      {
        wii_stream_finite = wii_finite_container((unsigned char *)buf, len) || wii_http_octet;
        if(wii_stream_finite)
          printf("stream: a file with no length and no seek (%s)\n",
            wii_finite_container((unsigned char *)buf, len) ? "a container with an end" : "sent as octet-stream");
      }
      if (s->streaming_ctrl->status == streaming_stopped_e &&
          (!s->end_pos || s->pos == s->end_pos))
        s->eof = 1;
    } else
#endif
    if (s->fill_buffer)
      len = s->fill_buffer(s, buf, len);
    else
      len = read(s->fd, buf, len);
    break;
  case STREAMTYPE_DS:
    len = demux_read_data((demux_stream_t*)s->priv, buf, len);
    break;


  default:
#ifdef GEKKO
    // a file on a share read while playing: the device gives up at once,
    // the network manager's rule waits (netretry.cpp)
    if(stream_net_in_cache && wii_device_file(s))
    {
      NetPlaybackReadBegin();
      len= s->fill_buffer ? s->fill_buffer(s, buf, len) : 0;
      NetPlaybackReadEnd();
      break;
    }
#endif
    len= s->fill_buffer ? s->fill_buffer(s, buf, len) : 0;
  }
#ifdef GEKKO
  // a list or a key of a TV channel read whole (stream_hls.c, fix270): the
  // server sends no length and closes when done. That is the end, not a
  // lost connection: reconnecting fetched the list again and again (each
  // time appended) until the server answered 416 (Pluto TV)
  if(len<=0 && s == wii_hls_text_stream)
  {
    s->eof=1;
    s->buf_pos=s->buf_len=0;
    return 0;
  }
  // a live radio (no length, no seek): the server closed the connection or
  // sent nothing for 10 s (the receive timeout). Connect again to the same
  // address every 2 s for 30 s; the player shows "Reconnecting..." and waits
  // (docs/NETWORK.md). Before: the end of the stream, the radio stopped
  if(len==0 && s->type==STREAMTYPE_STREAM && s->end_pos<=0 && !s->seek && wii_stream_finite && s->pos > 0 &&
     !wii_radio_put_off && // fix548: our own closing at the menu, not the end of the file
     s->streaming_ctrl && s->streaming_ctrl->status == streaming_stopped_e)
  {
    // its length is known now: later reads stop here (stream_read_internal's
    // first check), the cache and the seeks know where the file ends
    printf("stream: the server sent the whole file (%lld bytes) and closed: the download is over\n", (long long)s->pos);
    s->end_pos = s->pos;
    wii_stream_complete = s->pos;
    s->eof=1;
    s->buf_pos=s->buf_len=0;
    return 0;
  }
  if(len<=0 && s->type==STREAMTYPE_STREAM && s->end_pos<=0 && !s->seek && stream_net_in_cache && wii_radio_gave_up)
  {
    s->eof=1; // given up once: it stays so (the file ends with the message)
    s->buf_pos=s->buf_len=0;
    return 0;
  }
  if(len<=0 && s->type==STREAMTYPE_STREAM && s->end_pos<=0 && !s->seek && stream_net_in_cache &&
     !wii_hls_active && !stop_cache_thread && !wii_stream_closing && controlledbygui != 2)
  {
    extern int http_live_reconnect(stream_t *s);
    NetRetryResult res = NET_RETRY_AGAIN;
    unsigned start = (unsigned)GetTimerMS(); // u64 on the Wii: kept to 32 bits on both sides
    int r = 0, n = 0;
    // not one byte of this file yet and the server closed cleanly: an empty
    // answer. After the third, nothing to wait for (see wii_empty_answers)
    if(s->pos == 0 && len == 0 && s->streaming_ctrl && s->streaming_ctrl->status == streaming_stopped_e &&
       ++wii_empty_answers >= WII_EMPTY_ANSWERS_MAX)
    {
      printf("radio: the server answered %d times without sending anything, stopped\n", wii_empty_answers);
      if(wii_video_retrying)
        NetRetryEnd(&wii_video_retry);
      wii_video_retrying = 0;
      wii_radio_gave_up = 1; // later reads end at once (above)
      wii_net_empty = 1;
      s->eof=1;
      s->buf_pos=s->buf_len=0;
      return 0;
    }
    wii_radio_reconnecting = 1;
    wii_radio_put_off = 0;
    printf("radio: connection lost (%s), reconnecting\n",
      len == 0 && s->streaming_ctrl && s->streaming_ctrl->status == streaming_stopped_e ? "closed by the server" : "closed or no data");
    // how long and what for: the network manager's rule (netretry.cpp). The
    // same wait goes on until sound comes again: a server that answers and
    // closes at once (user's log 19/11: every second for 20 s, "Reconnecting"
    // and "Buffering" swapping) gets its tries spaced out and its minute,
    // instead of a new wait at each answer
    wii_retry_data_since = 0; // lost again: the 5 s of sound start over
    if(!wii_video_retrying)
    {
      NetRetryBegin(&wii_video_retry, wii_stream_host(s));
      wii_video_retrying = 1;
    }
    for(;;)
    {
      res = NetRetryWait(&wii_video_retry, wii_player_stops);
      if(res != NET_RETRY_AGAIN)
        break;
      n++;
      printf("radio: try %d: connecting\n", n);
      r = http_live_reconnect(s);
      printf("radio: try %d: %s\n", n, r > 0 ? "answered" : (r == 0 ? "no answer" : "not an http radio"));
      if(r != 0)
        break;
    }
    wii_radio_reconnecting = 0;
    if(r <= 0)
    {
      NetRetryEnd(&wii_video_retry); // given up or stopped
      wii_video_retrying = 0;
    }
    s->buf_pos=s->buf_len=0;
    if(r > 0)
    {
      // answered: the wait ends with the first sound (below, as a video)
      wii_net_data_ms = (unsigned)GetTimerMS();
      printf("radio: reconnected after %u.%u s (%d tries)\n", ((unsigned)GetTimerMS() - start) / 1000, ((unsigned)GetTimerMS() - start) % 1000 / 100, n);
      s->eof=0;
      return 0; // the cache thread reads again
    }
    if(res == NET_RETRY_NO_NETWORK || res == NET_RETRY_NO_SERVER)
    {
      printf("radio: given up (%s), stopped\n", res == NET_RETRY_NO_NETWORK ? "no network" : "no answer from the server");
      wii_radio_gave_up = 1;
      wii_net_gave_up = res;
    }
    // fix548: stopped by the menu (PauseAndGotoGUI: B, Home), not by the
    // closing of the file: the video stays paused, not ended; Resume reads
    // again and the reconnection starts over
    if(r == 0 && stop_cache_thread && !wii_stream_closing && controlledbygui != 2 &&
       res != NET_RETRY_NO_NETWORK && res != NET_RETRY_NO_SERVER)
    {
      printf("radio: reconnection put off, the video is paused in the menu\n");
      wii_radio_put_off = 1;
      return 0;
    }
    if(r == 0)
    {
      s->eof=1;
      return 0;
    }
    // r < 0: not an http radio (mms...): as before
  }
  // http stream ended before the end of the file: the server closed the
  // connection (long pause, timeout, network hiccup). Reconnect at the current
  // position instead of treating it as the end of the file. (The generic code
  // below "reconnected" with stream_seek_internal(s, s->pos), which does
  // nothing when the position does not change.)
  // the real end of the file: nothing to reconnect. The code below used to
  // "reconnect" at the end position: the server answered 416 (range not
  // satisfiable) and the stream was left broken, so the demuxer could no
  // longer seek back (MP3 over http: ID3 tag read at the end, then "format
  // not supported"); every online folder also paid an extra connection
  // count network reads that failed before the end of the file: if the file
  // then can't be opened it was the connection (server busy or limiting us),
  // not the format
  if(len<=0 && s->type==STREAMTYPE_STREAM && !(s->end_pos>0 && s->pos>=s->end_pos) &&
     !wii_stream_closing && !stop_cache_thread)
    wii_net_read_errors++;
  // a file on a share whose read failed before its end: the same rule as a
  // web video (before: the device waited 15 s at a time inside the read, a
  // seek meanwhile froze the picture and the supervisor closed the video,
  // user's log 19/11)
  if(len<=0 && stream_net_in_cache && wii_device_file(s) && s->end_pos>0 && s->pos<s->end_pos &&
     !stop_cache_thread && !wii_stream_closing)
  {
    s->buf_pos=s->buf_len=0;
    s->eof = wii_video_reconnect(s) ? 0 : 1;
    return 0;
  }
  if(len<=0 && s->type==STREAMTYPE_STREAM && s->end_pos>0 && s->pos>=s->end_pos)
  {
    s->eof=1;
    s->buf_pos=s->buf_len=0;
    return 0;
  }
  if(len<=0 && stream_net_in_cache && s->type==STREAMTYPE_STREAM && s->seek && s->end_pos>0 && s->pos<s->end_pos &&
     !wii_hls_active && // a piece of a TV channel: the channel decides (stream_hls.c, hls_wait_connection)
     !stop_cache_thread && !wii_stream_closing) // the file is being closed: don't reconnect
  {
    s->buf_pos=s->buf_len=0;
    s->eof = wii_video_reconnect(s) ? 0 : 1;
    return 0;
  }
  // the file is being closed (end of film, next/previous, stop): a failed
  // read is just the connection we interrupted on purpose. Reconnecting here
  // made the player wait for the server and froze the screen when changing
  // video over http
  if(len<=0 && s->type==STREAMTYPE_STREAM &&
     (wii_stream_closing || (stream_net_in_cache && stop_cache_thread))) // network only: local files keep their read retry
  {
    s->eof=1;
    s->buf_pos=s->buf_len=0;
    return 0;
  }
  // a disc's menu (dvdnav): no data is a still picture or a wait of the
  // disc, not a read error. MPlayer shows the last picture and goes on
  // (mp_dvdnav_restore_smpi); the retry below went back and read again
  // (stream_reset + seek), thousands of times: a sub-menu stayed with the old
  // picture and the pointer slow (user 07/12, "episode selection")
  if(len==0 && s->type==STREAMTYPE_DVDNAV)
  {
    s->eof=1;
    s->buf_pos=s->buf_len=0;
    return 0;
  }
  if(len==0)
  {
  	 if(_try < 3 || _try % 100 == 0) // a DVD menu jumping tries hundreds of times: not a line each in the log
  	   printf("stream error len==0, try: %i\n",_try);
    if(_try>3)
      s->eof=1;
    else if(_try == 0)
    {
      off_t pos = s->pos;
      stream_reset(s);
      stream_seek_internal(s, pos);
      printf("stream error seek\n");
    }
    _try++;
    s->buf_pos=s->buf_len=0;
    return 0;
  }
  if(len<0)
  {
    s->eof=1;
    
    if(s->type == STREAMTYPE_DVDNAV)
      return 0;
    
    s->buf_pos=s->buf_len=0;
    if(s->error==0 && (errno==EIO || errno==ENOSYS))
    {
      s->error=1;
      off_t pos = s->pos;
      stream_reset(s);
      stream_seek_internal(s, pos);
      printf("stream error2 seek\n");
    }
    printf("stream s->error: %i\n",s->error);
    return 0;
  }

#else
  if(len<=0){
    // do not retry if this looks like proper eof
    if (s->eof || (s->end_pos && s->pos == s->end_pos))
      goto eof_out;
    // dvdnav has some horrible hacks to "suspend" reads,
    // we need to skip this code or seeks will hang.
    if (s->type == STREAMTYPE_DVDNAV)
      goto eof_out;

    // just in case this is an error e.g. due to network
    // timeout reset and retry
    if (!stream_reconnect(s))
      goto eof_out;
    // make sure EOF is set to ensure no endless loops
    s->eof=1;
    return stream_read_internal(s, buf, orig_len);

eof_out:
    s->eof=1;
    return 0;
  }
#endif
  // When reading succeeded we are obviously not at eof.
  // This e.g. avoids issues with eof getting stuck when lavf seeks in MPEG-TS
  s->eof=0;
  s->pos+=len;
#ifdef GEKKO
  if(s->type == STREAMTYPE_STREAM)
    wii_net_data_ms = (unsigned)GetTimerMS();
  if(wii_video_retrying)
  {
    // a video: the first data ends the wait. A radio: 5 s of sound (a
    // server that answers, sends a little and closes keeps the same wait
    // and its spaced tries, user's log 19/11)
    unsigned now = (unsigned)GetTimerMS();
    int radio = s->type == STREAMTYPE_STREAM && s->end_pos <= 0;
    if(radio && !wii_retry_data_since)
      wii_retry_data_since = now ? now : 1;
    if(!radio || now - wii_retry_data_since >= 5000)
    {
      printf("stream: reconnected, data again at %lld\n", (long long)s->pos);
      NetRetryEnd(&wii_video_retry);
      wii_video_retrying = 0;
      wii_retry_data_since = 0;
    }
  }
  _try=0;
#endif  
  return len;
}

int stream_fill_buffer(stream_t *s){
  int len = stream_read_internal(s, s->buffer, STREAM_BUFFER_SIZE);
  if (len <= 0)
    return 0;
  s->buf_pos=0;
  s->buf_len=len;
//  printf("[%d]",len);fflush(stdout);
  if (s->capture_file)
    stream_capture_do(s);
  return len;
}

int stream_write_buffer(stream_t *s, unsigned char *buf, int len) {
  int rd;
  if(!s->write_buffer)
    return -1;
  rd = s->write_buffer(s, buf, len);
  if(rd < 0)
    return -1;
  s->pos += rd;
#ifdef GEKKO
  if(rd != len)
    return -1;
#else
  assert(rd == len && "stream_write_buffer(): unexpected short write");
#endif
  return rd;
}

int stream_seek_internal(stream_t *s, off_t newpos)
{
if(newpos==0 || newpos!=s->pos){
  switch(s->type){
  case STREAMTYPE_STREAM:
    //s->pos=newpos; // real seek
    // Some streaming protocol allow to seek backward and forward
    // A function call that return -1 can tell that the protocol
    // doesn't support seeking.
#ifdef CONFIG_NETWORKING
    if(s->seek) { // new stream seek is much cleaner than streaming_ctrl one
      if(!s->seek(s,newpos)) {
      	mp_msg(MSGT_STREAM,MSGL_ERR, MSGTR_StreamSeekFailed);
      	return 0;
      }
      break;
    }

    if( s->streaming_ctrl!=NULL && s->streaming_ctrl->streaming_seek ) {
      if( s->streaming_ctrl->streaming_seek( s->fd, newpos, s->streaming_ctrl )<0 ) {
        mp_msg(MSGT_STREAM,MSGL_INFO,MSGTR_StreamNotSeekable);
        return 1;
      }
      break;
    }
#endif
    if(newpos<s->pos){
      mp_msg(MSGT_STREAM,MSGL_INFO,MSGTR_StreamCannotSeekBackward);
      return 1;
    }
    break;
  default:
    // This should at the beginning as soon as all streams are converted
    if(!s->seek)
      return 0;
    // Now seek
    if(!s->seek(s,newpos)) {
      mp_msg(MSGT_STREAM,MSGL_ERR, MSGTR_StreamSeekFailed);
      return 0;
    }
  }
//   putchar('.');fflush(stdout);
//} else {
//   putchar('%');fflush(stdout);
}
  return -1;
}

int stream_seek_long(stream_t *s,off_t pos){
  int res;
off_t newpos=0;

//  if( mp_msg_test(MSGT_STREAM,MSGL_DBG3) ) printf("seek_long to 0x%X\n",(unsigned int)pos);

  s->buf_pos=s->buf_len=0;

  if(s->mode == STREAM_WRITE) {
    if(!s->seek || !s->seek(s,pos))
      return 0;
    return 1;
  }

  if(s->sector_size)
      newpos = (pos/s->sector_size)*s->sector_size;
  else
      newpos = pos&(~((off_t)STREAM_BUFFER_SIZE-1));

if( mp_msg_test(MSGT_STREAM,MSGL_DBG3) ){
  mp_msg(MSGT_STREAM,MSGL_DBG3, "s->pos=%"PRIX64"  newpos=%"PRIX64"  new_bufpos=%"PRIX64"  buflen=%X  \n",
    (int64_t)s->pos,(int64_t)newpos,(int64_t)pos,s->buf_len);
}
  pos-=newpos;

  res = stream_seek_internal(s, newpos);
  if (res >= 0)
    return res;

  while(s->pos<newpos){
    if(stream_fill_buffer(s)<=0) break; // EOF
  }

while(stream_fill_buffer(s) > 0 && pos >= 0) {
  if(pos<=s->buf_len){
    s->buf_pos=pos; // byte position in sector
    return 1;
  }
  pos -= s->buf_len;
}

//  if(pos==s->buf_len) printf("XXX Seek to last byte of file -> EOF\n");

  mp_msg(MSGT_STREAM,MSGL_V,"stream_seek: WARNING! Can't seek to 0x%"PRIX64" !\n",(int64_t)(pos+newpos));
  return 0;
}


void stream_reset(stream_t *s){
  if(s->eof){
    s->pos=0;
    s->buf_pos=s->buf_len=0;
    s->eof=0;
  }
  if(s->control) s->control(s,STREAM_CTRL_RESET,NULL);
  //stream_seek(s,0);
}

int stream_control(stream_t *s, int cmd, void *arg){
  if(!s->control) return STREAM_UNSUPPORTED;
#ifdef CONFIG_STREAM_CACHE
  if (s->cache_pid)
    return cache_do_control(s, cmd, arg);
#endif
  return s->control(s, cmd, arg);
}

stream_t* new_memory_stream(unsigned char* data,int len){
  stream_t *s;

  if(len < 0)
    return NULL;
  s=calloc(1, sizeof(stream_t)+len);
  s->fd=-1;
  s->type=STREAMTYPE_MEMORY;
  s->buf_pos=0; s->buf_len=len;
  s->start_pos=0; s->end_pos=len;
  stream_reset(s);
  s->pos=len;
  memcpy(s->buffer,data,len);
  return s;
}

stream_t* new_stream(int fd,int type){
  stream_t *s=calloc(1, sizeof(stream_t));
  if(s==NULL) return NULL;

#if HAVE_WINSOCK2_H
  {
    WSADATA wsdata;
    int temp = WSAStartup(0x0202, &wsdata); // there might be a better place for this (-> later)
    mp_msg(MSGT_STREAM,MSGL_V,"WINSOCK2 init: %i\n", temp);
  }
#endif

  s->fd=fd;
  s->type=type;
  s->buf_pos=s->buf_len=0;
  s->start_pos=s->end_pos=0;
  s->priv=NULL;
  s->url=NULL;
  s->cache_pid=0;
  stream_reset(s);
  return s;
}

void free_stream(stream_t *s){
//  printf("\n*** free_stream() called ***\n");
#ifdef CONFIG_STREAM_CACHE
    cache_uninit(s);
#endif
  if (s->capture_file) {
    fclose(s->capture_file);
    s->capture_file = NULL;
  }

  if(s->close) s->close(s);
  if(s->fd>0){
    /* on unix we define closesocket to close
       on windows however we have to distinguish between
       network socket and file */
    if(s->url && strstr(s->url,"://"))
      closesocket(s->fd);
    else close(s->fd);
  }
#if HAVE_WINSOCK2_H
  mp_msg(MSGT_STREAM,MSGL_V,"WINSOCK2 uninit\n");
  WSACleanup(); // there might be a better place for this (-> later)
#endif
  // Disabled atm, i don't like that. s->priv can be anything after all
  // streams should destroy their priv on close
  //free(s->priv);
  free(s->url);
  free(s);
}

stream_t* new_ds_stream(demux_stream_t *ds) {
  stream_t* s = new_stream(-1,STREAMTYPE_DS);
  s->priv = ds;
  return s;
}

void stream_set_interrupt_callback(int (*cb)(int)) {
    stream_check_interrupt_cb = cb;
}

int stream_check_interrupt(int time) {
    if(!stream_check_interrupt_cb) {
        usec_sleep(time * 1000);
        return 0;
    }
    return stream_check_interrupt_cb(time);
}

/**
 * Helper function to read 16 bits little-endian and advance pointer
 */
static uint16_t get_le16_inc(const uint8_t **buf)
{
  uint16_t v = AV_RL16(*buf);
  *buf += 2;
  return v;
}

/**
 * Helper function to read 16 bits big-endian and advance pointer
 */
static uint16_t get_be16_inc(const uint8_t **buf)
{
  uint16_t v = AV_RB16(*buf);
  *buf += 2;
  return v;
}

/**
 * Find a termination character in buffer
 * \param buf buffer to search
 * \param len amount of bytes to search in buffer, may not overread
 * \param utf16 chose between UTF-8/ASCII/other and LE and BE UTF-16
 *              0 = UTF-8/ASCII/other, 1 = UTF-16-LE, 2 = UTF-16-BE
 */
static const uint8_t *find_term_char(const uint8_t *buf, int len, uint8_t term, int utf16)
{
  uint32_t c;
  const uint8_t *end = buf + len;
  switch (utf16) {
  case 0:
    return (uint8_t *)memchr(buf, term, len);
  case 1:
    while (buf < end - 1) {
      GET_UTF16(c, buf < end - 1 ? get_le16_inc(&buf) : 0, return NULL;)
      if (buf <= end && c == term)
        return buf - 1;
    }
    break;
  case 2:
    while (buf < end - 1) {
      GET_UTF16(c, buf < end - 1 ? get_be16_inc(&buf) : 0, return NULL;)
      if (buf <= end && c == term)
        return buf - 1;
    }
    break;
  }
  return NULL;
}

/**
 * Copy a number of bytes, converting to UTF-8 if input is UTF-16
 * \param dst buffer to copy to
 * \param dstsize size of dst buffer
 * \param src buffer to copy from
 * \param len amount of bytes to copy from src
 * \param utf16 chose between UTF-8/ASCII/other and LE and BE UTF-16
 *              0 = UTF-8/ASCII/other, 1 = UTF-16-LE, 2 = UTF-16-BE
 */
static int copy_characters(uint8_t *dst, int dstsize,
                           const uint8_t *src, int *len, int utf16)
{
  uint32_t c;
  uint8_t *dst_end = dst + dstsize;
  const uint8_t *end = src + *len;
  switch (utf16) {
  case 0:
    if (*len > dstsize)
      *len = dstsize;
    memcpy(dst, src, *len);
    return *len;
  case 1:
    while (src < end - 1 && dst_end - dst > 8) {
      uint8_t tmp;
      GET_UTF16(c, src < end - 1 ? get_le16_inc(&src) : 0, ;)
      PUT_UTF8(c, tmp, *dst++ = tmp;)
    }
    *len -= end - src;
    return dstsize - (dst_end - dst);
  case 2:
    while (src < end - 1 && dst_end - dst > 8) {
      uint8_t tmp;
      GET_UTF16(c, src < end - 1 ? get_be16_inc(&src) : 0, ;)
      PUT_UTF8(c, tmp, *dst++ = tmp;)
    }
    *len -= end - src;
    return dstsize - (dst_end - dst);
  }
  return 0;
}

uint8_t *stream_read_until(stream_t *s, uint8_t *mem, int max,
                           uint8_t term, int utf16)
{
  int len;
  const unsigned char *end;
  unsigned char *ptr = mem;
  if (max < 1) return NULL;
  max--; // reserve one for 0-termination
  do {
    len = s->buf_len-s->buf_pos;
    // try to fill the buffer
    if(len <= 0 &&
       (!cache_stream_fill_buffer(s) ||
        (len = s->buf_len-s->buf_pos) <= 0)) break;
    end = find_term_char(s->buffer+s->buf_pos, len, term, utf16);
    if(end) len = end - (s->buffer+s->buf_pos) + 1;
    if(len > 0 && max > 0) {
      int l = copy_characters(ptr, max, s->buffer+s->buf_pos, &len, utf16);
      max -= l;
      ptr += l;
      if (!len)
        break;
    }
    s->buf_pos += len;
  } while(!end);
  ptr[0] = 0;
  if(s->eof && ptr == mem) return NULL;
  return mem;
}
