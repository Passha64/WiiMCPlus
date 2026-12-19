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

// Initial draft of my new cache system...
// Note it runs in 2 processes (using fork()), but doesn't require locking!!
// TODO: seeking, data consistency checking

#define READ_USLEEP_TIME 10000
#define FILL_USLEEP_TIME 50000
#define PREFILL_SLEEP_TIME 200
#define CONTROL_SLEEP_TIME 200

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/types.h>
#include <unistd.h>
#include <errno.h>

#include "libavutil/avutil.h"
#include "osdep/shmem.h"
#include "osdep/timer.h"
#if defined(__MINGW32__)
#include <windows.h>
static void ThreadProc( void *s );
#elif defined(__OS2__)
#define INCL_DOS
#include <os2.h>
static void ThreadProc( void *s );
#elif defined(PTHREAD_CACHE)
#include <pthread.h>
static void *ThreadProc(void *s);
#elif defined(GEKKO)
#ifndef MAXPATHLEN
#define MAXPATHLEN 1024
#endif

#include <ogcsys.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/mutex.h>
#include "../../utils/mem2_manager.h"

static void *ThreadProc(void *s);
extern unsigned char *global_buffer;
static void *cachearg = NULL;
static mutex_t cache_mutex = LWP_MUTEX_NULL;
int stop_cache_thread = 1;
extern void SuspendCacheThread();
extern void ResumeCacheThread();
extern bool CacheThreadSuspended();
extern void CheckMplayerNetwork();
extern void ShowProgress (const char *msg, int done, int total);
extern void ShowLoadingAction (const char *msg);
extern void HideLoadingAction (void);
extern void LoadingStatusBytes (unsigned int bytes);
static int cache_loading_shown = 0; // the prefill showed the "Loading..." window
#else
#include <sys/wait.h>
#define FORKED_CACHE 1
#endif
#ifndef FORKED_CACHE
#define FORKED_CACHE 0
#endif

#include "mp_msg.h"
#include "help_mp.h"

#include "stream.h"
#include "cache2.h"
#include "mp_global.h"

typedef struct {
  // constats:
  unsigned char *buffer;      // base pointer of the allocated buffer memory
  int buffer_size; // size of the allocated buffer memory
  int sector_size; // size of a single sector (2048/2324)
  int back_size;   // we should keep back_size amount of old bytes for backward seek
  int fill_limit;  // we should fill buffer only if space>=fill_limit
  int seek_limit;  // keep filling cache if distance is less that seek limit
#if FORKED_CACHE
  pid_t ppid; // parent PID to detect killed parent
#endif
  // filler's pointers:
  int eof;
  off_t min_filepos; // buffer contain only a part of the file, from min-max pos
  off_t max_filepos;
  off_t offset;      // filepos <-> bufferpos  offset value (filepos of the buffer's first byte)
  // reader's pointers:
  off_t read_filepos;
  // commands/locking:
//  int seek_lock;   // 1 if we will seek/reset buffer, 2 if we are ready for cmd
//  int fifo_flag;  // 1 if we should use FIFO to notice cache about buffer reads.
  // callback
  stream_t* stream;
  volatile int control;
  volatile unsigned control_uint_arg;
  volatile double control_double_arg;
  volatile struct stream_lang_req control_lang_arg;
  volatile int control_res;
  volatile double stream_time_length;
  volatile double stream_time_pos;
  volatile off_t stream_time_filepos; // where the stream was when stream_time_pos was read
  // the time of the places read into the cache (a DVD, user 08/12: one press
  // back came to the same place, the time asked was the one of the disc's
  // reading, seconds ahead of the picture): the reader's time is the one of
  // the last place at or before it
#define TIME_MARKS 256
  volatile off_t time_mark_pos[TIME_MARKS];
  volatile double time_mark_time[TIME_MARKS];
  volatile unsigned time_marks; // written so far (the ring keeps the last TIME_MARKS)
} cache_vars_t;

float cache_fill_status=0;

static void cache_flush(cache_vars_t *s)
{
  s->offset= // FIXME!?
  s->min_filepos=s->max_filepos=s->read_filepos; // drop cache content :(
}

extern int getMESS;
extern int getWeird;
extern int wii_hls_active; // stream_hls.c: a TV channel is open (fix270)
extern volatile int wii_radio_reconnecting; // stream.c: a radio connecting again (up to 30 s)
void wii_radio_kick(stream_t *s); // stream.c: a radio stalled 8 s: close its connection
extern int waitReload;
extern int cntReconnect;

// ---- debug counters (shown with debug=4 in settings.xml) ----
static int cache_dbg_eof_reason = 0;      // why s->eof was set: 1 read=0, 2 >500 errors, 3 error with low fill
static unsigned cache_dbg_fills = 0;      // successful reads by the cache thread
static unsigned cache_dbg_waits = 0;      // times the player waited 10ms for data
static unsigned cache_dbg_mess = 0;       // times the "getMESS" bail-out fired
static unsigned cache_dbg_direct = 0;     // player reads that bypassed the cache
// result of stream_enable_cache for the current file:
// -9 not attempted, -1 no memory, 0 prefill interrupted, 1 running, 2 stream non-cacheable
int cache_dbg_enable = -9;

// download speed of the source, measured on the time the cache thread spends
// waiting inside read() (so idle time with a full cache doesn't count)
static unsigned long long cache_spd_bytes = 0;
static unsigned cache_spd_ms = 0;
static float cache_speed = 0; // bytes per second, 0 = not measured yet

float cache_get_speed(void) { return cache_speed; }

// the same into the log every 10 s (user 14/12: the Wii's Wi-Fi and LAN
// adapter compared): bytes over the time spent inside the reads
static unsigned long long cache_log_bytes = 0;
static unsigned cache_log_ms = 0, cache_log_reads = 0;
static unsigned long long cache_log_last = 0; // GetTimerMS() is 64 bit on the Wii

static void cache_speed_sample(int len, unsigned ms)
{
  if(len <= 0) return;
  cache_log_bytes += len;
  cache_log_ms += ms;
  cache_log_reads++;
  if(GetTimerMS() - cache_log_last >= 10000) {
    if(cache_log_last && cache_log_ms) {
      // straight to the log with write(): this thread's own stdout buffer
      // kept the line from the log on the Wii
      char line[200];
      int n = snprintf(line, sizeof(line), "cache: reading from the source: %u KB in %u ms of reading, %u KB/s (%u reads of %u KB, %u ms each)\n",
        (unsigned)(cache_log_bytes / 1024), cache_log_ms,
        (unsigned)(cache_log_bytes * 1000 / cache_log_ms / 1024), cache_log_reads,
        (unsigned)(cache_log_bytes / cache_log_reads / 1024), cache_log_ms / cache_log_reads);
      if(n > 0) write(1, line, n < (int)sizeof(line) ? n : (int)sizeof(line) - 1);
    }
    cache_log_bytes = 0;
    cache_log_ms = cache_log_reads = 0;
    cache_log_last = GetTimerMS();
  }
  cache_spd_bytes += len;
  cache_spd_ms += ms;
  if(cache_spd_ms >= 1000) {
    float inst = (float)cache_spd_bytes * 1000.0f / (float)cache_spd_ms;
    cache_speed = cache_speed > 0 ? cache_speed * 0.6f + inst * 0.4f : inst;
    cache_spd_bytes = 0;
    cache_spd_ms = 0;
  }
}
extern int stream_cache_size;
extern int controlledbygui;

void cache_debug_reset(void)
{
  cache_dbg_eof_reason = 0;
  cache_dbg_fills = cache_dbg_waits = cache_dbg_mess = cache_dbg_direct = 0;
  cache_spd_bytes = 0;
  cache_spd_ms = 0;
  cache_speed = 0;
}

void cache_debug_info(stream_t *st, char *buf, int len)
{
  cache_vars_t *s;

  if(!st) { snprintf(buf, len, "cache: no stream"); return; }
  if(!st->cache_pid || !st->cache_data) {
    snprintf(buf, len, "cache: OFF (enable:%d size:%dKB)  direct reads:%u",
      cache_dbg_enable, stream_cache_size, cache_dbg_direct);
    return;
  }
  s = st->cache_data;
  snprintf(buf, len, "cache rd:%.1fMB fill:%.1fMB spd:%dKB/s eof:%d(r%d) reads:%u waits:%u direct:%u",
    (double)s->read_filepos/1048576.0, (double)(s->max_filepos - s->read_filepos)/1048576.0,
    (int)(cache_speed/1024), s->eof, cache_dbg_eof_reason, cache_dbg_fills, cache_dbg_waits, cache_dbg_direct);
}

#ifdef GEKKO
// set by a seek outside the cached data: the cache thread has to reconnect
// (http: a new request with a Range header, often more than a second) before
// any data comes, so cache_read must not give up after the usual 0.8 s
static volatile int cache_seek_wait = 0;
extern volatile int wii_stream_closing;
extern int wii_net_read_errors;
#endif

// stream read over the network: http/ftp streams, or a file on a network
// device (smbN:, ftpN:, dlna:)
static int wii_cache_on_network(stream_t *st)
{
	if(st->type == STREAMTYPE_STREAM)
		return 1;
	if(st->type == STREAMTYPE_FILE && st->url &&
	   (!strncmp(st->url, "smb", 3) || !strncmp(st->url, "ftp", 3) || !strncmp(st->url, "dlna:", 5)))
		return 1;
	return 0;
}

static int cache_read(cache_vars_t *s, unsigned char *buf, int size)
{
  int total=0;
#ifdef GEKKO
  int seek_waits=0;
#endif
  
  while(size>0 ){
    int pos,newb,len;

	if(getMESS != 0) { //this loop is significant but not all there is to the bug
		//getWeird = size; //2048
		return 0;
	}
	if(getWeird > 80) { //assume no longer playing audio
		getWeird = 0;
		getMESS = 1; //forces 3 loops to exit, allowing mplayer to still work
		cache_dbg_mess++;
		// from now on every read returns nothing: MPlayer takes it as the end
		printf("cache: no data for 0.8 s at %lld (eof %d), reads stop (getMESS)\n",
			(long long)s->read_filepos, s->eof);
		// no data from the network: if the file can't be opened now, say it
		// was the connection, not the format
		if(s->stream && s->stream->type == STREAMTYPE_STREAM)
			wii_net_read_errors++;
	}
	++getWeird;
	
  //printf("CACHE2_READ: 0x%X <= 0x%X <= 0x%X  \n",s->min_filepos,s->read_filepos,s->max_filepos);

    if(s->read_filepos>=s->max_filepos || s->read_filepos<s->min_filepos){
	// eof?
	if(s->eof) break;

	// waiting for buffer fill...
	cache_dbg_waits++;
#ifdef GEKKO
	// after a seek: wait up to 15 s for the data. Over the network the
	// cache thread may need more than the usual 0.8 s: http reconnects, and
	// files on a share (smb/ftp/dlna devices, "files" for MPlayer) need a
	// round trip - an MP4 with its index at the end, read for the first time
	// over WiFi, came up as "format not recognized"
	// fix270: also all along a TV channel (HLS): between two pieces the
	// list is read again and the next piece connected, over https more than
	// 0.8 s; with 0.8 s the channel was taken as ended (Pluto TV, "no video")
	// and a live radio (a web stream with no length): a gap of a second in
	// the data over the internet is normal; with 0.8 s it was taken as the
	// end of the stream and the next song of the playlist started (user's
	// report, vocaloid.radioca.st). Up to 15 s now, "Buffering" meanwhile
	// and while the connection is waited for (the network manager's rule,
	// netretry.cpp: up to 10 minutes): the player stays here, e.g. after a
	// seek outside the cache; it keeps drawing "Connection lost" and the seek
	// is done when the connection is back. Before: the picture froze and the
	// supervisor closed the video after 20 s (FTP, user's log 19/11)
	{
	extern volatile int wii_stream_reconnecting; // stream.c
	extern int wii_net_wait_tick(void);          // mplayer.c: draws the wait, 1: the user asks for the menu
	if((cache_seek_wait || wii_hls_active || wii_stream_reconnecting ||
	    (s->stream && s->stream->type == STREAMTYPE_STREAM && s->stream->end_pos <= 0)) &&
	   s->stream && wii_cache_on_network(s->stream) &&
	   !stop_cache_thread && !wii_stream_closing && controlledbygui != 2 &&
	   (seek_waits < 1500 || wii_radio_reconnecting || wii_stream_reconnecting))
	{
		wii_radio_kick(s->stream);
		seek_waits++;
		getWeird = 0;
		if(wii_stream_reconnecting && wii_net_wait_tick())
			return total; // a command of the user (menu, stop): the main loop takes it
	}
	}
#endif
	usec_sleep(READ_USLEEP_TIME); // 10ms
	continue; // try again...
    }	
    newb=s->max_filepos-s->read_filepos; // new bytes in the buffer

//    printf("*** newb: %d bytes ***\n",newb);

    pos=s->read_filepos - s->offset;
    if(pos<0) pos+=s->buffer_size; else
    if(pos>=s->buffer_size) pos-=s->buffer_size;

    if(newb>s->buffer_size-pos) newb=s->buffer_size-pos; // handle wrap...
    if(newb>size) newb=size;

    // check:
    //if(s->read_filepos<s->min_filepos) mp_msg(MSGT_CACHE,MSGL_ERR,"Ehh. s->read_filepos<s->min_filepos !!! Report bug...\n");

    // len=write(mem,newb)
    //printf("Buffer read: %d bytes\n",newb);
    
	if(newb<=0 || pos<0 || pos+newb > s->buffer_size) // very very odd error
    {
    	//debug_str="Ehh. very very odd error !!! Report bug...\n";
    	printf("Ehh. very very odd error !!! Report bug... pos: %i  newb: %i\n",pos,newb);
    	continue;
	}
    memcpy(buf,&s->buffer[pos],newb);
#ifdef GEKKO
    cache_seek_wait = 0;
#endif
    buf+=newb;
    len=newb;
    // ...

    s->read_filepos+=len;
    size-=len;
    total+=len;

  }
  
  //reset
  getWeird = 0;
  
#ifndef GEKKO
  cache_fill_status=(s->max_filepos-s->read_filepos)/(s->buffer_size / 100);
#else
  // a live radio: the cache thread updates the fill only when data arrives;
  // with a server that stalls it stayed at the last value and the player
  // never saw the reserve run out (docs/NETWORK.md)
  // and a video whose connection was lost: the cache thread waits for the
  // network manager's rule (netretry.cpp) and updates nothing; the player
  // must see the cache run low to pause with "Connection lost" before it is
  // empty (an empty cache ended the file: getMESS, bench 19/11)
  {
    extern volatile int wii_stream_reconnecting; // stream.c
    // any network file (web, share): a read of the cache thread can take
    // long (a share reconnecting), the fill must not stay at its last value
    if(s->stream && wii_cache_on_network(s->stream) &&
       (s->stream->type != STREAMTYPE_STREAM || s->stream->end_pos <= 0 || wii_stream_reconnecting) && !s->eof)
      cache_fill_status=(s->max_filepos-s->read_filepos)*100.0/s->buffer_size;
  }
#endif
  return total;
}

static int cache_fill(cache_vars_t *s)
{
#ifdef GEKKO
  if(!s)
	  return 0;
  if(s->eof)
  {
      // at the end of the file nothing more to read, unless the demuxer
      // jumped outside what is cached (e.g. back to the start after reading
      // the ID3 tag at the end of an MP3): then seek again instead of staying
      // stuck at the end
      if(s->read_filepos >= s->min_filepos && s->read_filepos <= s->max_filepos)
      {
          cache_fill_status=-1;
          return 0;
      }
      s->eof=0;
      s->stream->eof=0;
      s->stream->error=0;
  }
#endif

  int back,back2,newb,space,len,pos;
  off_t read=s->read_filepos;
  int read_chunk;
  int wraparound_copy = 0;

  if(read<s->min_filepos || read>s->max_filepos){
      // seek...
      //mp_msg(MSGT_CACHE,MSGL_DBG2,"Out of boundaries... seeking to 0x%"PRIX64"  \n",(int64_t)read);
      // streaming: drop cache contents only if seeking backward or too much fwd:
      if(s->stream->type!=STREAMTYPE_STREAM ||
          read<s->min_filepos || read>=s->max_filepos+s->seek_limit)
      {
    	cache_flush(s);
        if(s->stream->eof) stream_reset(s->stream);
        stream_seek_internal(s->stream,read);
        //mp_msg(MSGT_CACHE,MSGL_DBG2,"Seek done. new pos: 0x%"PRIX64"  \n",(int64_t)stream_tell(s->stream));
      }
  }

  // calc number of back-bytes:
  back=read - s->min_filepos;
  if(back<0) back=0; // strange...
  if(back>s->back_size) back=s->back_size;

  // calc number of new bytes:
  newb=s->max_filepos - read;
  if(newb<0) newb=0; // strange...

  // calc free buffer space:
  space=s->buffer_size - (newb+back);

  if(space<s->fill_limit){
//    printf("Buffer is full (%d bytes free, limit: %d)\n",space,s->fill_limit);
#ifdef GEKKO
	  if(s->eof) cache_fill_status=-1;
  	else cache_fill_status=(s->max_filepos-s->read_filepos)*100.0/s->buffer_size;
#endif
    return 0; // no fill...
  }
  // calc bufferpos:
  pos=s->max_filepos - s->offset;
  if(pos>=s->buffer_size) pos-=s->buffer_size; // wrap-around


//  printf("### read=0x%X  back=%d  newb=%d  space=%d  pos=%d\n",read,back,newb,space,pos);

  // try to avoid wrap-around. If not possible due to sector size
  // do an extra copy.
  if(space>s->buffer_size-pos) {
    if (s->buffer_size-pos >= s->sector_size) {
      space=s->buffer_size-pos;
    } else {
      space = s->sector_size;
      wraparound_copy = 1;
    }
  }

  // limit one-time block size
  read_chunk = s->stream->read_chunk;
  if (!read_chunk) read_chunk = 4*s->sector_size;
  space = FFMIN(space, read_chunk);

#if 1
  // back+newb+space <= buffer_size
  back2=s->buffer_size-(space+newb); // max back size
  if(s->min_filepos<(read-back2)) s->min_filepos=read-back2;
#else
  s->min_filepos=read-back; // avoid seeking-back to temp area...
#endif

  unsigned rd_t0 = GetTimerMS();
  { extern volatile int stream_net_in_cache; stream_net_in_cache = 1; }
  if (wraparound_copy) {
      int to_copy;
      len = stream_read_internal(s->stream, s->stream->buffer, space);
      to_copy = FFMIN(len, s->buffer_size-pos);
      memcpy(s->buffer + pos, s->stream->buffer, to_copy);
      memcpy(s->buffer, s->stream->buffer + to_copy, len - to_copy);
    } else
  len = stream_read_internal(s->stream, &s->buffer[pos], space);
  { extern volatile int stream_net_in_cache; stream_net_in_cache = 0; }
  cache_speed_sample(len, GetTimerMS() - rd_t0);
#ifdef GEKKO
  if(len==0) 
  {
  	if(s->stream->error>0)
	{
		s->stream->error++; //count read error
		
		if(s->stream->error>500) //num retries
		{
			printf("error > 500. eof = 1\n");
			s->eof=1;
			cache_dbg_eof_reason=2;
		}
		else		
		{
		  //retry if we have cache
		  cache_fill_status=(s->max_filepos-s->read_filepos)*100.0/s->buffer_size;
		  if(cache_fill_status<5)
		  {	  
	  		s->eof=1;
	  		cache_dbg_eof_reason=3;
	  		cache_fill_status=-1;  		
	  		printf("error: %i cache_fill_status<5  eof=1\n",s->stream->error);
	  	  }
	  	  else 
		  {
			extern char fileplaying[MAXPATHLEN];
			//s->eof=0;
				printf("retry read (%f): %i -> %s \n",cache_fill_status,s->stream->error,fileplaying);
				
				// the Wii lost its own network (no IP): start it again. Was SMB
				// only; DLNA, FTP and web files need it too (fix301)
				if(s->stream->error>3 && (strncmp(fileplaying,"smb",3)==0 ||
					strncmp(fileplaying,"ftp",3)==0 || strncmp(fileplaying,"http",4)==0))
					CheckMplayerNetwork();
		  }
  	    }
	}
  	else if(!s->stream->eof)
  	{
  		// the stream is retrying/reconnecting (http connection closed by the
  		// server, e.g. after a long pause): it is not the end of the file yet
  		cache_fill_status=(s->max_filepos-s->read_filepos)*100.0/s->buffer_size;
  		cache_dbg_eof_reason=4;
  	}
  	else if(s->read_filepos != read)
  	{
  		// the demuxer seeked while we were reading (e.g. back to the start
  		// after the ID3 tag at the end): this end of file is not for the
  		// new position, the next fill seeks there
  		cache_fill_status=0;
  	}
  	else
  	{
  		cache_fill_status=-1;  	
  		printf("error. eof = 1 (pos %lld end %lld read %lld max %lld, status %d, fd %d)\n",
  			(long long)s->stream->pos, (long long)s->stream->end_pos, (long long)read,
  			(long long)s->max_filepos,
  			(s->stream->type == STREAMTYPE_STREAM && s->stream->streaming_ctrl) ? s->stream->streaming_ctrl->status : -1,
  			s->stream->fd);
  		s->eof=1;
  		cache_dbg_eof_reason=1;
  	}
  }
  else { s->stream->error=0; cache_dbg_fills++; }
#else
  s->eof= !len;
#endif
  s->max_filepos+=len;
#ifdef GEKKO
  if(len > 0) LoadingStatusBytes(len); // "Received N KB" while it opens (fix206)
#endif
  if(pos+len>=s->buffer_size){
      // wrap...
      s->offset+=s->buffer_size;
  }
#ifdef GEKKO
  if(s->eof) cache_fill_status=-1;
  else cache_fill_status=(s->max_filepos-s->read_filepos)*100.0/s->buffer_size;
#endif
  return len;

}

static int cache_execute_control(cache_vars_t *s) {
  double double_res;
  unsigned uint_res;
  int needs_flush = 0;
  static u64 last;
  u64 now;
#ifdef GEKKO
  if(!s || !s->stream)
	  return 0;
#endif
  int quit = s->control == -2;
  if (quit || !s->stream->control) {
    s->stream_time_length = 0;
    s->stream_time_pos = MP_NOPTS_VALUE;
    s->control_res = STREAM_UNSUPPORTED;
    s->control = -1;
    return !quit;
  }
  
  now = GetTimerMS();
  if (now - last > 99) {
    double len, pos;
    if (s->stream->control(s->stream, STREAM_CTRL_GET_TIME_LENGTH, &len) == STREAM_OK)
      s->stream_time_length = len;
    else
      s->stream_time_length = 0;
    if (s->stream->control(s->stream, STREAM_CTRL_GET_CURRENT_TIME, &pos) == STREAM_OK) {
      s->stream_time_pos = pos;
      s->stream_time_filepos = s->stream->pos;
      if (s->stream->type == STREAMTYPE_DVD || s->stream->type == STREAMTYPE_DVDNAV) {
        unsigned i = s->time_marks % TIME_MARKS;
        s->time_mark_pos[i] = s->stream->pos;
        s->time_mark_time[i] = pos;
        s->time_marks++;
      }
    } else
      s->stream_time_pos = MP_NOPTS_VALUE;
#if FORKED_CACHE
    // if parent PID changed, main process was killed -> exit
    if (s->ppid != getppid()) {
      mp_msg(MSGT_CACHE, MSGL_WARN, "Parent process disappeared, exiting cache process.\n");
      return 0;
    }
#endif
    last = now;
  }
  if (s->control == -1) return 1;
  switch (s->control) {
    case STREAM_CTRL_SEEK_TO_TIME:
      needs_flush = 1;
      double_res = s->control_double_arg;
    case STREAM_CTRL_GET_CURRENT_TIME:
    case STREAM_CTRL_GET_ASPECT_RATIO:
      s->control_res = s->stream->control(s->stream, s->control, &double_res);
      s->control_double_arg = double_res;
      break;
    case STREAM_CTRL_SEEK_TO_CHAPTER:
    case STREAM_CTRL_SET_ANGLE:
      needs_flush = 1;
      uint_res = s->control_uint_arg;
    case STREAM_CTRL_GET_NUM_CHAPTERS:
    case STREAM_CTRL_GET_CURRENT_CHAPTER:
    case STREAM_CTRL_GET_NUM_ANGLES:
    case STREAM_CTRL_GET_ANGLE:
      s->control_res = s->stream->control(s->stream, s->control, &uint_res);
      s->control_uint_arg = uint_res;
      break;
    case STREAM_CTRL_GET_LANG:
      s->control_res = s->stream->control(s->stream, s->control, (void *)&s->control_lang_arg);
      break;
    default:
      s->control_res = STREAM_UNSUPPORTED;
      break;
  }
  if (s->control_res == STREAM_OK && needs_flush) {
    s->time_marks = 0; // a jump in time: the marks before are of another place
    s->read_filepos = s->stream->pos;
    s->eof = s->stream->eof;
    cache_flush(s);
  }
  s->control = -1;
  return 1;
}

static cache_vars_t* cache_init(int size,int sector){
  int num;
#if !defined(__MINGW32__) && !defined(PTHREAD_CACHE) && !defined(__OS2__) && !defined(GEKKO)
  cache_vars_t* s=shmem_alloc(sizeof(cache_vars_t));
#else
  cache_vars_t* s=malloc(sizeof(cache_vars_t));
#endif
  if(s==NULL) return NULL;

  memset(s,0,sizeof(cache_vars_t));
  num=size/sector;
  if(num < 16){
     num = 16;
  }//32kb min_size
  s->buffer_size=num*sector;
  s->sector_size=sector;
  printf("s->buffer_size: %i  sector: %i\n",s->buffer_size,sector);
#if !defined(__MINGW32__) && !defined(PTHREAD_CACHE) && !defined(__OS2__) && !defined(GEKKO)
  s->buffer=shmem_alloc(s->buffer_size);
#else
  s->buffer=global_buffer;
#endif

  if(s->buffer == NULL){
#if !defined(__MINGW32__) && !defined(PTHREAD_CACHE) && !defined(__OS2__) && !defined(GEKKO)
    shmem_free(s,sizeof(cache_vars_t));
#else
    free(s);
#endif
    return NULL;
  }
  s->fill_limit=8*sector;
#if defined(GEKKO)
  s->back_size=s->buffer_size/4; // 1/4 back  3/4 forward
#else
  s->back_size=s->buffer_size/2;
#endif
#if FORKED_CACHE
  s->ppid = getpid();
#endif
  return s;
}

void cache_uninit(stream_t *s) {
  cache_vars_t* c = s->cache_data;
  
#if defined(GEKKO)
  if(!s->cache_pid) return; 
  if(!CacheThreadSuspended())
  {
    cache_do_control(s, -2, NULL);
    stop_cache_thread = 1;
    // a network read waiting for a slow server kept the cache thread (and so
    // the player, screen and pointer) stuck here: wake it up
    if(s->type == STREAMTYPE_STREAM)
    {
      extern volatile int stream_net_active_fd;
      extern int net_shutdown(int s, unsigned int how);
      int fd = stream_net_active_fd;
      if(fd >= 0)
        net_shutdown(fd, 2);
    }
    // wait for the cache thread to stop before the stream is freed. The old
    // code gave up as soon as a read had timed out (getMESS) and the stream,
    // its connection data (shared with the thread's copy) and the cache were
    // freed while the thread was still reconnecting: it then wrote into freed
    // memory and the next malloc crashed (DSI in mspace_malloc, typically when
    // changing video over http/DLNA)
    {
      u64 t0 = gettime();
      int waited_ms = 0, next_kick = 250;
      while(!CacheThreadSuspended()) {
        usleep(1000);
        if(getMESS != 0) {
          getMESS = 0;
          waitReload = 1; //this flag allows a reload after some time has passed to reconnect stream
          ++cntReconnect;
        }
        waited_ms = ticks_to_millisecs(diff_ticks(t0, gettime()));
        // a reconnection may have opened a new socket: keep waking it up
        if(s->type == STREAMTYPE_STREAM && waited_ms >= next_kick)
        {
          next_kick = waited_ms + 250;
          extern volatile int stream_net_active_fd;
          extern int net_shutdown(int s, unsigned int how);
          int fd = stream_net_active_fd;
          if(fd >= 0)
            net_shutdown(fd, 2);
        }
        if(waited_ms > 20000)
          break;
      }
      if(!CacheThreadSuspended())
      {
        // still running after 20 s: leave what it uses allocated (a small
        // leak) rather than free it under its feet
        printf("cache_uninit: cache thread still busy, its data is kept\n");
        s->cache_pid = 0;
        s->cache_data = NULL;
        if(s->type == STREAMTYPE_STREAM)
          s->streaming_ctrl = NULL;
        cachearg = NULL;
        return;
      }
    }
  }
  s->cache_pid = 0;
  cachearg = NULL;
#else  
  if(s->cache_pid) {
#if defined(__MINGW32__) || defined(PTHREAD_CACHE) || defined(__OS2__) || defined(GEKKO)
    cache_do_control(s, -2, NULL);
#else
    kill(s->cache_pid,SIGKILL);
    waitpid(s->cache_pid,NULL,0);
#endif
	s->cache_pid = 0;
  }
#endif //GEKKO

if(!c) return;
#if defined(GEKKO)
  if(c->stream)
    free(c->stream);
  c->buffer=NULL;
  free(s->cache_data);
  s->cache_data=NULL;
  s->cache_pid=0;
#else
#if defined(__MINGW32__) || defined(PTHREAD_CACHE) || defined(__OS2__)
  free(c->stream);
  free(c->buffer);
  c->buffer = NULL;
  free(s->cache_data);
#else
  shmem_free(c->buffer,c->buffer_size);
  c->buffer = NULL;
  shmem_free(s->cache_data,sizeof(cache_vars_t));
#endif
  s->cache_data = NULL;
#endif //GEKKO
}


static void exit_sighandler(int x){
  // close stream
  exit(0);
}

/**
 * \return 1 on success, 0 if the function was interrupted and -1 on error
 */
int stream_enable_cache(stream_t *stream,int size,int min,int seek_limit){
  int ss = stream->sector_size ? stream->sector_size : STREAM_BUFFER_SIZE;
  int res = -1;
  cache_vars_t* s;
#ifdef GEKKO
  cache_fill_status=-1;
  cache_dbg_enable=-1;
  // a new file: the stall flags of the previous one start again from zero.
  // getMESS stayed 1 after a file whose last reads had waited (its natural
  // end, or a seek over SMB): every read of the next file returned nothing,
  // its picture stayed frozen and it "ended" after a few seconds, then
  // started again (MP4 with the index at the end, MLO 01x08 -> 01x09)
  getMESS = 0;
  getWeird = 0;
#endif
  if (stream->flags & STREAM_NON_CACHEABLE) {
#ifdef GEKKO
    cache_dbg_enable=2;
#endif
    //mp_msg(MSGT_CACHE,MSGL_STATUS,"\rThis stream is non-cacheable\n");
    return 1;
  }
#ifdef GEKKO
  if(cache_mutex == LWP_MUTEX_NULL)
    LWP_MutexInit(&cache_mutex, false);	
#endif
  s=cache_init(size,ss);
  if(s == NULL) return -1;
  stream->cache_data=s;
  s->stream=stream; // callback
  s->seek_limit=seek_limit;
  s->stream->error=0;
  s->read_filepos=0;

  //make sure that we won't wait from cache_fill
  //more data than it is allowed to fill
  if (s->seek_limit > s->buffer_size - s->fill_limit ){
     s->seek_limit = s->buffer_size - s->fill_limit;
  }
  if (min > s->buffer_size - s->fill_limit) {
     min = s->buffer_size - s->fill_limit;
  }

#if FORKED_CACHE
  if((stream->cache_pid=fork())){
    if ((pid_t)stream->cache_pid == -1)
      stream->cache_pid = 0;
#else
  {
    stream_t* stream2=malloc(sizeof(stream_t));
    memcpy(stream2,s->stream,sizeof(stream_t));
    s->stream=stream2;    
#if defined(__MINGW32__)
    stream->cache_pid = _beginthread( ThreadProc, 0, s );
#elif defined(__OS2__)
    stream->cache_pid = _beginthread( ThreadProc, NULL, 256 * 1024, s );
#elif defined(GEKKO)
	stop_cache_thread = 1;
	while(!CacheThreadSuspended()) {
		usleep(50);

		//if(getMESS != 0) { //this doesn't hit, but let's assume it's useful for edgecases
		//	return -1;
		//}
	}
	cachearg = s;
	stop_cache_thread = 0;
	ResumeCacheThread();
	stream->cache_pid = 1;
#else
    {
    pthread_t tid;
    pthread_create(&tid, NULL, ThreadProc, s);
    stream->cache_pid = 1;
    }
#endif
#endif
    if (!stream->cache_pid) {
        mp_msg(MSGT_CACHE, MSGL_ERR,
               "Starting cache process/thread failed: %s.\n", strerror(errno));
        goto err_out;
    }
    // wait until cache is filled at least prefill_init %
    mp_msg(MSGT_CACHE,MSGL_V,"CACHE_PRE_INIT: %"PRId64" [%"PRId64"] %"PRId64"  pre:%d  eof:%d  \n",
	(int64_t)s->min_filepos,(int64_t)s->read_filepos,(int64_t)s->max_filepos,min,s->eof);

    while(s->read_filepos<s->min_filepos || s->max_filepos-s->read_filepos<min){
	mp_msg(MSGT_CACHE,MSGL_STATUS,MSGTR_CacheFill,
	    100.0*(float)(s->max_filepos-s->read_filepos)/(float)(s->buffer_size),
	    (int64_t)s->max_filepos-s->read_filepos
	);

	//if(getMESS != 0) {
		//getWeird = 8;
		//return -1; //it's unlikely but let's assume in case of edgecases
	//}
	
#ifdef GEKKO
	if(s->stream->type == STREAMTYPE_STREAM && cntReconnect == 0)
		// the old bar was computed on a ~16 KB prefill and sat full and still
		// while the file was being opened: show an activity indicator instead
	{
		extern void wii_show_loading(void);
		ShowLoadingAction("Loading...");
		cache_loading_shown = 1;
		wii_show_loading(); // over the video when switching to the next one
	}
#endif
	if(s->eof) break; // file is smaller than prefill size
#ifdef GEKKO
	// opening given up with B: stop waiting at once. Before, only a queued
	// command ended this wait, so with a slow server "Cancelling..." stayed
	// until the prefill was complete (20 s and more)
	if(controlledbygui == 2) {
	  printf("cache: opening cancelled, prefill given up\n");
	  cache_dbg_enable=0;
	  res = 0;
	  goto err_out;
	}
#endif
	if(stream_check_interrupt(PREFILL_SLEEP_TIME)) {
#ifdef GEKKO
	  // a queued command is no reason to throw the cache away: without it
	  // network files are read by the player thread itself and stutter.
	  // Give up only if the user stopped playback.
	  if(controlledbygui != 2) {
	    usec_sleep(PREFILL_SLEEP_TIME * 1000);
	    continue;
	  }
	  cache_dbg_enable=0;
#endif
	  res = 0;
	  goto err_out;
        }
    }

    mp_msg(MSGT_CACHE,MSGL_STATUS,"\n");
#ifdef GEKKO
    cache_dbg_enable=1;
    if(cache_loading_shown) { cache_loading_shown = 0; HideLoadingAction(); }
#endif
    return 1; // parent exits

err_out:
#ifdef GEKKO
    if(cache_loading_shown) { cache_loading_shown = 0; HideLoadingAction(); }
#endif
    cache_uninit(stream);
    return res;
  }

#if defined(__MINGW32__) || defined(PTHREAD_CACHE) || defined(__OS2__) || defined(GEKKO)
}
#if defined(PTHREAD_CACHE) || defined(GEKKO)
static void *ThreadProc( void *s ){
#else
static void ThreadProc( void *s ){
#endif
#endif

#ifdef CONFIG_GUI
  use_gui = 0; // mp_msg may not use gui stuff in forked code
#endif
// cache thread mainloop:
#ifndef GEKKO
  signal(SIGTERM,exit_sighandler); // kill
#endif  
  do {
#ifdef GEKKO
    {
      extern int HeapCheck(const char *phase);
      static u64 last_check = 0;
      if(ticks_to_millisecs(diff_ticks(last_check, gettime())) > 500)
      {
        last_check = gettime();
        HeapCheck("cache thread");
      }
    }
#endif
    if(!cache_fill(s)){
	 usec_sleep(FILL_USLEEP_TIME); // idle
    }else usec_sleep(500);
#ifndef GEKKO
  } while (cache_execute_control(s));
#else
  //} while (cache_execute_control(s) && !stop_cache_thread && getMESS == 0); //not this, but let's assume due to edgecases
  } while (cache_execute_control(s) && !stop_cache_thread); //not this
#endif  
#if defined(__MINGW32__) || defined(__OS2__)
  _endthread();
#endif
#if defined(PTHREAD_CACHE) || defined(GEKKO) 
  return NULL;
#endif
  // make sure forked code never leaves this function
  exit(0);
}

#ifdef GEKKO
void *mplayercachethread(void *arg)
{
	while(1)
	{
		SuspendCacheThread();

		if(cachearg != NULL)
			ThreadProc(cachearg);
	}
	return NULL;
}
#endif

int cache_stream_fill_buffer(stream_t *s){
  int len;
  int sector_size;
  if(!s->cache_pid) { cache_dbg_direct++; return stream_fill_buffer(s); }

  if(s->pos!=((cache_vars_t*)s->cache_data)->read_filepos) mp_msg(MSGT_CACHE,MSGL_ERR,"!!! read_filepos differs!!! report this bug...\n");
  sector_size = ((cache_vars_t*)s->cache_data)->sector_size;
  if (sector_size > STREAM_MAX_SECTOR_SIZE) {
    mp_msg(MSGT_CACHE, MSGL_ERR, "Sector size %i larger than maximum %i\n", sector_size, STREAM_MAX_SECTOR_SIZE);
    sector_size = STREAM_MAX_SECTOR_SIZE;
  }

  len=cache_read(s->cache_data,s->buffer, sector_size);
  //printf("cache_stream_fill_buffer->read -> %d\n",len);

  if(len<=0){ s->eof=1; s->buf_pos=s->buf_len=0; return 0; }
  s->eof=0;
  s->buf_pos=0;
  s->buf_len=len;
  s->pos+=len;
//  printf("[%d]",len);fflush(stdout);
  return len;

}

#ifdef GEKKO
// the part of the file the cache holds, in bytes (lo up to hi): the seeks in
// a web file the server cannot seek go only there (mplayer.c, wiiSeek)
int wii_cache_range(stream_t *stream, off_t *lo, off_t *hi)
{
  cache_vars_t *s;
  if(!stream || !stream->cache_pid || !stream->cache_data)
    return 0;
  s = stream->cache_data;
  LWP_MutexLock(cache_mutex);
  *lo = s->min_filepos;
  *hi = s->max_filepos;
  LWP_MutexUnlock(cache_mutex);
  return 1;
}
#endif

int cache_stream_seek_long(stream_t *stream,off_t pos){
  cache_vars_t* s;
  off_t newpos;
  if(!stream->cache_pid) return stream_seek_long(stream,pos);
  LWP_MutexLock(cache_mutex);

  s=stream->cache_data;
//  s->seek_lock=1;

//  mp_msg(MSGT_CACHE,MSGL_DBG2,"CACHE2_SEEK: 0x%"PRIX64" <= 0x%"PRIX64" (0x%"PRIX64") <= 0x%"PRIX64"  \n",s->min_filepos,pos,s->read_filepos,s->max_filepos);

  newpos=pos/s->sector_size; newpos*=s->sector_size; // align
  stream->pos=s->read_filepos=newpos;
  s->eof=0; // !!!!!!!
#ifdef GEKKO
  cache_seek_wait = (newpos < s->min_filepos || newpos > s->max_filepos);
#endif

	LWP_MutexUnlock(cache_mutex);
  cache_stream_fill_buffer(stream);
	LWP_MutexLock(cache_mutex);

  pos-=newpos;
  if(pos>=0 && pos<=stream->buf_len){
    stream->buf_pos=pos; // byte position in sector
    LWP_MutexUnlock(cache_mutex);
    return 1;
  }
	LWP_MutexUnlock(cache_mutex);
//  stream->buf_pos=stream->buf_len=0;
//  return 1;

//  mp_msg(MSGT_CACHE,MSGL_V,"cache_stream_seek: WARNING! Can't seek to 0x%"PRIX64" !\n",pos+newpos);
  return 0;
}

int cache_do_control(stream_t *stream, int cmd, void *arg) {
  int pos_change = 0;
  cache_vars_t* s = stream->cache_data;
  switch (cmd) {
    case STREAM_CTRL_SEEK_TO_TIME:
      s->control_double_arg = *(double *)arg;
      s->control = cmd;
      pos_change = 1;
      break;
    case STREAM_CTRL_SEEK_TO_CHAPTER:
    case STREAM_CTRL_SET_ANGLE:
      s->control_uint_arg = *(unsigned *)arg;
      s->control = cmd;
      pos_change = 1;
      break;
    // the core might call these every frame, so cache them...
    case STREAM_CTRL_GET_TIME_LENGTH:
      *(double *)arg = s->stream_time_length;
      return s->stream_time_length ? STREAM_OK : STREAM_UNSUPPORTED;
    case STREAM_CTRL_GET_CURRENT_TIME:
      *(double *)arg = s->stream_time_pos;
      if (s->stream_time_pos == MP_NOPTS_VALUE)
        return STREAM_UNSUPPORTED;
      {
        // the mark of the place being read by the player (see time_marks)
        unsigned n = s->time_marks, k, from = n > TIME_MARKS ? n - TIME_MARKS : 0;
        off_t best = -1, rp = s->read_filepos;
        double t = 0;
        for (k = from; k < n; k++) {
          off_t p = s->time_mark_pos[k % TIME_MARKS];
          if (p <= rp && p > best && rp - p <= s->buffer_size) {
            best = p;
            t = s->time_mark_time[k % TIME_MARKS];
          }
        }
        if (best >= 0) {
          *(double *)arg = t;
          return STREAM_OK;
        }
      }
      // a DVD tells the time of the place read on the disc, up to the whole
      // cache (seconds) ahead of the reader: take away the part still in the
      // cache, at the title's average bytes per second
      if (s->stream->type == STREAMTYPE_DVD && s->stream_time_length > 0 &&
          s->stream->end_pos > s->stream->start_pos) {
        double rate = (s->stream->end_pos - s->stream->start_pos) / s->stream_time_length;
        off_t ahead = s->stream_time_filepos - s->read_filepos;
        if (ahead > 0 && ahead <= s->buffer_size && s->stream_time_pos > ahead / rate)
          *(double *)arg = s->stream_time_pos - ahead / rate;
      }
      return STREAM_OK;
    case STREAM_CTRL_GET_LANG:
      s->control_lang_arg = *(struct stream_lang_req *)arg;
    case STREAM_CTRL_GET_NUM_CHAPTERS:
    case STREAM_CTRL_GET_CURRENT_CHAPTER:
    case STREAM_CTRL_GET_ASPECT_RATIO:
    case STREAM_CTRL_GET_NUM_ANGLES:
    case STREAM_CTRL_GET_ANGLE:
    case -2:
      s->control = cmd;
      break;
    default:
      return STREAM_UNSUPPORTED;
  }
  while (s->control != -1) {
	usec_sleep(CONTROL_SLEEP_TIME);
	if(getMESS != 0) //significant loop
		return 0;
#ifdef GEKKO
	// the cache thread is waiting for a lost connection (netretry.cpp) and
	// runs this request only afterwards: meanwhile the wait is drawn (the
	// supervisor closed the video after 20 s without a picture, SMB bench
	// 19/11); a command of the user ends the wait for the request
	{
		extern volatile int wii_stream_reconnecting; // stream.c
		extern int wii_net_wait_tick(void);          // mplayer.c
		if(wii_stream_reconnecting && wii_net_wait_tick())
			return STREAM_UNSUPPORTED;
	}
#endif
  }

  if (s->control_res != STREAM_OK)
    return s->control_res;
  // We cannot do this on failure, since this would cause the
  // stream position to jump when e.g. STREAM_CTRL_SEEK_TO_TIME
  // is unsupported - but in that case we need the old value
  // to do the fallback seek.
  // This unfortunately can lead to slightly different behaviour
  // with and without cache if the protocol changes pos even
  // when an error happened.
  if (pos_change) {
    stream->pos = s->read_filepos;
    stream->eof = s->eof;
  }
  switch (cmd) {
    case STREAM_CTRL_GET_TIME_LENGTH:
    case STREAM_CTRL_GET_CURRENT_TIME:
    case STREAM_CTRL_GET_ASPECT_RATIO:
      *(double *)arg = s->control_double_arg;
      break;
    case STREAM_CTRL_GET_NUM_CHAPTERS:
    case STREAM_CTRL_GET_CURRENT_CHAPTER:
    case STREAM_CTRL_GET_NUM_ANGLES:
    case STREAM_CTRL_GET_ANGLE:
      *(unsigned *)arg = s->control_uint_arg;
      break;
    case STREAM_CTRL_GET_LANG:
      *(struct stream_lang_req *)arg = s->control_lang_arg;
      break;
  }
  return s->control_res;
}

//extern int getINFO;

int stream_read(stream_t *s,char* mem,int total)
{
  int len=total;
  if(!mem) return 0;
  while(len>0)
  {
    int x;
	
	//One bread ahead of the bread
/*	if(getINFO == 2) {
		getINFO = 0;
		return 0;
	}*/
	//if(getMESS != 0) //don't care, let's assume there's an edgecase that still fails rarely...
		//return 0;

    if(s->buf_len-s->buf_pos==0)
    {
      if(!cache_stream_fill_buffer(s)) 
	  {
	  	return total-len; // EOF or error
	  }
      x=s->buf_len-s->buf_pos;
    } 
    LWP_MutexLock(cache_mutex);
    x=s->buf_len-s->buf_pos;
    if(x>len) x=len;

    memcpy(mem,&s->buffer[s->buf_pos],x);
    s->buf_pos+=x; mem+=x; len-=x;
    LWP_MutexUnlock(cache_mutex);
  }
  return total;
}

int stream_error(stream_t *stream)
{
	if(!stream || !stream->cache_data)
		return 0;

	cache_vars_t *vars = (cache_vars_t *)stream->cache_data;
	return vars->stream->error;
}

#if 0
void refillcache(stream_t *stream,float min)
{
	cache_vars_t* s;
	int out=0;
	s=stream->cache_data;
	u64 t1;
	float old=0;
	t1 = GetTimerMS();

    while(cache_fill_status<min)
    {
		//printf("Cache fill: %5.2f%%  \n",(float)(100.0*(float)(cache_fill_status)/(float)(min)));
    	ShowProgress("Buffering...", (int)cache_fill_status, (int)min);
		if(s->eof) break; // file is smaller than prefill size
			
		if(out==0)out=stream_check_interrupt(PREFILL_SLEEP_TIME);
		else
		{ //remove others pause commands if you press pause several times
		  mp_cmd_t* cmd;
		  if((cmd = mp_input_get_cmd(PREFILL_SLEEP_TIME,0,1)) != NULL)
		  {
			  if(cmd->id==MP_CMD_PAUSE)
			  {
				  cmd = mp_input_get_cmd(0,0,0);
				  mp_cmd_free(cmd);
			  }
		  }

		}
		//printf("Cache fill: %5.2f%%  \n",cache_fill_status);
		if(cache_fill_status > 5 && out)
		{
			//printf("break Cache fill: %5.2f%%  \n",cache_fill_status);
			return ;
		}	
		
		//not needed, for security	
		if(old<cache_fill_status)t1 = GetTimerMS();
	    if(GetTimerMS()-t1>1500) return;
		old=cache_fill_status;
		usleep(50);
    }
    //printf("end Cache fill: %5.2f%%  \n",cache_fill_status);   
}
#endif
