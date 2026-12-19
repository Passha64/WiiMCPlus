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

#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include "mp_msg.h"
#include "osdep/timer.h"
#include "input/input.h"
#include "stream.h"
#include "libmpdemux/demuxer.h"
#include <dvdnav/dvdnav.h>
#include "stream_dvdnav.h"
#include "libmpdemux/wii_cellpts.h"
int wii_dvdnav_seamless; // the last cell change went on by itself (mplayer.c keeps sound and times)
int wii_dvdnav_jumped;   // a seek or a jump by hand since the last cell change
#include "libvo/video_out.h"
#include "libavutil/common.h"
#include "sub/spudec.h"
#include "m_option.h"
#include "m_struct.h"
#include "help_mp.h"
#include "stream_dvd_common.h"

/* state flags */
typedef enum {
  NAV_FLAG_EOF                  = 1 << 0,  /* end of stream has been reached */
  NAV_FLAG_WAIT                 = 1 << 1,  /* wait event */
  NAV_FLAG_WAIT_SKIP            = 1 << 2,  /* wait skip disable */
  NAV_FLAG_CELL_CHANGE          = 1 << 3,  /* cell change event */
  NAV_FLAG_WAIT_READ_AUTO       = 1 << 4,  /* wait read auto mode */
  NAV_FLAG_WAIT_READ            = 1 << 5,  /* suspend read from stream */
  NAV_FLAG_VTS_DOMAIN           = 1 << 6,  /* vts domain */
  NAV_FLAG_SPU_SET              = 1 << 7,  /* spu_clut is valid */
  NAV_FLAG_STREAM_CHANGE        = 1 << 8,  /* title, chapter, audio or SPU */
  NAV_FLAG_AUDIO_CHANGE         = 1 << 9,  /* audio stream change event */
  NAV_FLAG_SPU_CHANGE           = 1 << 10, /* spu stream change event */
} dvdnav_state_t;

typedef struct {
  dvdnav_t *       dvdnav;              /* handle to libdvdnav stuff */
  char *           filename;            /* path */
  unsigned int     duration;            /* in milliseconds */
  int              mousex, mousey;
  int              title;
  unsigned int     spu_clut[16];
  dvdnav_highlight_event_t hlev;
  uint32_t         hl_action;           /* the chosen button's colours when pressed */
  unsigned int     hl_pressed_ms;       /* when a button was pressed (0: no) */
  unsigned int     clut_serial;         /* one more at each new colour table */
  int              still_length;        /* still frame duration */
  unsigned int     state;
} dvdnav_priv_t;

static struct stream_priv_s {
  int track;
  char* device;
} stream_priv_dflts = {
  0,
  NULL
};

#define ST_OFF(f) M_ST_OFF(struct stream_priv_s,f)
/// URL definition
static const m_option_t stream_opts_fields[] = {
  {"filename", 	ST_OFF(device), CONF_TYPE_STRING, 0, 0, 0, NULL },
  {"hostname", 	ST_OFF(track),  CONF_TYPE_INT, M_OPT_RANGE, 1, 99, NULL},
  { NULL, NULL, 0, 0, 0, 0,  NULL }
};
static const struct m_struct_st stream_opts = {
  "dvd",
  sizeof(struct stream_priv_s),
  &stream_priv_dflts,
  stream_opts_fields
};

static int seek(stream_t *s, off_t newpos);
static void show_audio_subs_languages(dvdnav_t *nav);


char wii_dvd_volume[64]; // the disc's name (volume label), menu_browse.cpp
static dvdnav_priv_t * new_dvdnav_stream(char * filename) {
  const char * title_str;
  dvdnav_priv_t *priv;

  if (!filename)
    return NULL;

  if (!(priv=calloc(1,sizeof(dvdnav_priv_t))))
    return NULL;

  if (!(priv->filename=strdup(filename))) {
    free(priv);
    return NULL;
  }

  dvd_set_speed(priv->filename, dvd_speed);

  if(dvdnav_open(&(priv->dvdnav),priv->filename)!=DVDNAV_STATUS_OK)
  {
    free(priv->filename);
    free(priv);
    return NULL;
  }

  if (!priv->dvdnav) {
    free(priv);
    return NULL;
  }

  if(1)	//from vlc: if not used dvdnav from cvs will fail
  {
    int len, event;
    char buf[2048];

    dvdnav_get_next_block(priv->dvdnav,buf,&event,&len);
    dvdnav_sector_search(priv->dvdnav, 0, SEEK_SET);
  }

  /* turn off dvdnav caching */
  dvdnav_set_readahead_flag(priv->dvdnav, 0);
  if(dvdnav_set_PGC_positioning_flag(priv->dvdnav, 1) != DVDNAV_STATUS_OK)
    mp_msg(MSGT_OPEN,MSGL_ERR,"stream_dvdnav, failed to set PGC positioning\n");
  /* report the title?! */
  wii_dvd_volume[0] = 0;
  if (dvdnav_get_title_string(priv->dvdnav,&title_str)==DVDNAV_STATUS_OK) {
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_DVD_VOLUME_ID=%s\n", title_str);
    // the disc's name, for the title of the video (user 08/12: "DVD")
    if (title_str)
      snprintf(wii_dvd_volume, sizeof(wii_dvd_volume), "%s", title_str);
    printf("dvdnav: the disc's name \"%s\"\n", wii_dvd_volume);
  }

  //dvdnav_event_clear(priv);

  return priv;
}

// the stream of the buttons' picture of the menu being read (-1: a film, or
// not a DVD): the demuxer keeps its packets whatever subtitles are chosen
// (user 08/12: at a menu's start its first picture was thrown away before
// the player chose the menu's stream, the box showed instead)
int wii_dvdnav_menu_sid = -1;

static void wii_menu_sid_update(dvdnav_priv_t *priv) {
  int p = -1;
  if (!dvdnav_is_domain_vts(priv->dvdnav)) {
    p = dvdnav_get_active_spu_stream(priv->dvdnav);
    p = p < 0 ? -1 : (p & 0x1f);
  }
  wii_dvdnav_menu_sid = p;
}

static void dvdnav_get_highlight (dvdnav_priv_t *priv, int display_mode) {
  pci_t *pnavpci = NULL;
  dvdnav_highlight_event_t *hlev = &(priv->hlev);
  int btnum;

  if (!priv || !priv->dvdnav)
    return;

  pnavpci = dvdnav_get_current_nav_pci (priv->dvdnav);
  if (!pnavpci)
    return;

  dvdnav_get_current_highlight (priv->dvdnav, &(hlev->buttonN));
  hlev->display = display_mode; /* show */
  // the old WiiMC always hid the chosen button here (GEKKO): then nothing
  // told which button the arrows had chosen (user 05/12)
  if (hlev->buttonN > 0 && pnavpci->hli.hl_gi.btn_ns > 0 && hlev->display) {
    for (btnum = 0; btnum < pnavpci->hli.hl_gi.btn_ns; btnum++) {
      btni_t *btni = &(pnavpci->hli.btnit[btnum]);

      if (hlev->buttonN == btnum + 1) {
        hlev->sx = FFMIN (btni->x_start, btni->x_end);
        hlev->ex = FFMAX (btni->x_start, btni->x_end);
        hlev->sy = FFMIN (btni->y_start, btni->y_end);
        hlev->ey = FFMAX (btni->y_start, btni->y_end);

        hlev->palette = (btni->btn_coln == 0) ? 0 :
          pnavpci->hli.btn_colit.btn_coli[btni->btn_coln - 1][0];
        priv->hl_action = (btni->btn_coln == 0) ? 0 :
          pnavpci->hli.btn_colit.btn_coli[btni->btn_coln - 1][1];
        break;
      }
    }
  } else { /* hide button or no button */
    hlev->sx = hlev->ex = 0;
    hlev->sy = hlev->ey = 0;
    hlev->palette = hlev->buttonN = 0;
    priv->hl_action = 0;
  }
}

static inline int dvdnav_get_duration (int length) {
  return (length == 255) ? 0 : length * 1000;
}

static int dvdnav_stream_read(dvdnav_priv_t * priv, unsigned char *buf, int *len) {
  int event = DVDNAV_NOP;

  *len=-1;
  if (dvdnav_get_next_block(priv->dvdnav,buf,&event,len)!=DVDNAV_STATUS_OK) {
    mp_msg(MSGT_OPEN,MSGL_V, "Error getting next block from DVD %d (%s)\n",event, dvdnav_err_to_string(priv->dvdnav) );
    *len=-1;
  }
  else if (event!=DVDNAV_BLOCK_OK) {
    if (event == DVDNAV_CELL_CHANGE || event == DVDNAV_SPU_STREAM_CHANGE || event == DVDNAV_VTS_CHANGE)
      wii_menu_sid_update(priv); // before the blocks of the new place are read
    // need to handle certain events internally (like skipping stills)
    switch (event) {
      case DVDNAV_NAV_PACKET:
        return event;
      case DVDNAV_STILL_FRAME: {
        dvdnav_still_event_t *still_event = (dvdnav_still_event_t *) buf;
        priv->still_length = still_event->length;
        /* set still frame duration */
        priv->duration = dvdnav_get_duration (priv->still_length);
        if (priv->still_length <= 1) {
          pci_t *pnavpci = dvdnav_get_current_nav_pci (priv->dvdnav);
          priv->duration = mp_dvdtimetomsec (&pnavpci->pci_gi.e_eltm);
        }
        break;
      }
      case DVDNAV_HIGHLIGHT: {
        dvdnav_get_highlight (priv, 1);
        break;
      }
      case DVDNAV_CELL_CHANGE: {
        dvdnav_cell_change_event_t *ev =  (dvdnav_cell_change_event_t*)buf;
        uint32_t nextstill;
        {
          // the film going on into its next cell by itself, or a jump
          // (wii_cellpts.c, user 08/12: sound thrown away at every cell)
          static int last_title = -1, last_cell = -1;
          int tit = 0, part = 0, seamless;
          if (dvdnav_current_title_info(priv->dvdnav, &tit, &part) != DVDNAV_STATUS_OK)
            tit = -1;
          seamless = dvdnav_is_domain_vts(priv->dvdnav) && tit > 0 && tit == last_title &&
                     ev->cellN > last_cell && !wii_dvdnav_jumped; // forward (a cell may be skipped, user 08/12: 2 -> 4)
          wii_dvdnav_seamless = seamless;
          if (seamless)
            wii_cellpts_go_on();
          else
            wii_cellpts_stop();
          mp_msg(MSGT_CPLAYER, MSGL_INFO, "dvdnav: cell %d of title %d (%s)\n", ev->cellN, tit,
                 seamless ? "the film goes on" : "a jump");
          last_title = dvdnav_is_domain_vts(priv->dvdnav) ? tit : -1;
          last_cell = ev->cellN;
          wii_dvdnav_jumped = 0;
        }

        priv->state &= ~NAV_FLAG_WAIT_SKIP;
        priv->state |= NAV_FLAG_STREAM_CHANGE;
        if(ev->pgc_length)
          priv->duration = ev->pgc_length/90;

        if (dvdnav_is_domain_vts(priv->dvdnav)) {
          mp_msg(MSGT_IDENTIFY, MSGL_INFO, "DVDNAV_TITLE_IS_MOVIE\n");
          priv->state &= ~NAV_FLAG_VTS_DOMAIN;
        } else {
          mp_msg(MSGT_IDENTIFY, MSGL_INFO, "DVDNAV_TITLE_IS_MENU\n");
          priv->state |= NAV_FLAG_VTS_DOMAIN;
        }

        nextstill = dvdnav_get_next_still_flag (priv->dvdnav);
        if (nextstill) {
          priv->duration = dvdnav_get_duration (nextstill);
          priv->still_length = nextstill;
          if (priv->still_length <= 1) {
            pci_t *pnavpci = dvdnav_get_current_nav_pci (priv->dvdnav);
            priv->duration = mp_dvdtimetomsec (&pnavpci->pci_gi.e_eltm);
          }
        }

        break;
      }
      case DVDNAV_SPU_CLUT_CHANGE: {
        memcpy(priv->spu_clut, buf, 16*sizeof(unsigned int));
        priv->state |= NAV_FLAG_SPU_SET;
        priv->clut_serial++;
        break;
      }
      case DVDNAV_WAIT: {
        if ((priv->state & NAV_FLAG_WAIT_SKIP) &&
            !(priv->state & NAV_FLAG_WAIT))
          dvdnav_wait_skip (priv->dvdnav);
        else
          priv->state |= NAV_FLAG_WAIT;
        break;
      }
      case DVDNAV_VTS_CHANGE: {
        priv->state &= ~NAV_FLAG_WAIT_SKIP;
        priv->state |= NAV_FLAG_STREAM_CHANGE;
        break;
      }
      case DVDNAV_SPU_STREAM_CHANGE: {
        priv->state |= NAV_FLAG_STREAM_CHANGE;
        break;
      }
    }

    *len=0;
  }
  return event;
}

static void update_title_len(stream_t *stream) {
  dvdnav_priv_t *priv = stream->priv;
  dvdnav_status_t status;
  uint32_t pos = 0, len = 0;

  status = dvdnav_get_position(priv->dvdnav, &pos, &len);
  if(status == DVDNAV_STATUS_OK && len) {
    stream->end_pos = (off_t) len * 2048;
    stream->seek = seek;
  } else {
    stream->seek = NULL;
    stream->end_pos = 0;
  }
}


static int seek(stream_t *s, off_t newpos) {
  wii_dvdnav_jumped = 1;
  uint32_t sector = 0;
  dvdnav_priv_t *priv = s->priv;

  if(s->end_pos && newpos > s->end_pos)
     newpos = s->end_pos;
  sector = newpos / 2048ULL;
  if(dvdnav_sector_search(priv->dvdnav, (uint64_t) sector, SEEK_SET) != DVDNAV_STATUS_OK)
    goto fail;

  s->pos = newpos;

  return 1;

fail:
  mp_msg(MSGT_STREAM,MSGL_INFO,"dvdnav_stream, seeking to %"PRIu64" failed: %s\n", newpos, dvdnav_err_to_string(priv->dvdnav));

  return 1;
}

static void stream_dvdnav_close(stream_t *s) {
  wii_dvdnav_menu_sid = -1;
  dvdnav_priv_t *priv = s->priv;
  dvdnav_close(priv->dvdnav);
  priv->dvdnav = NULL;
  dvd_set_speed(priv->filename, -1);
  free(priv);
}


static unsigned read_errs; // read errors in a row (fill_buffer)

static int fill_buffer(stream_t *s, char *but, int len)
{
    int event;

    dvdnav_priv_t* priv=s->priv;
    if (priv->state & NAV_FLAG_WAIT_READ) /* read is suspended */
      return -1;
    len=0;
    if(!s->end_pos)
      update_title_len(s);
    while(!len) /* grab all event until DVDNAV_BLOCK_OK (len=2048), DVDNAV_STOP or DVDNAV_STILL_FRAME */
    {
      event=dvdnav_stream_read(priv, s->buffer, &len);
      if(event==-1 || len==-1)
      {
        /* said once with the reason, then every 500 (user 09/12, a DVD
           copied as a folder: thousands of lines a second pushed the start
           out of the log); after 2000 in a row the DVD ends, as a disc that
           cannot be read, instead of a picture held until the 20 s stop */
        int32_t t = 0, p = 0;
        unsigned errs = ++read_errs;
        if (errs == 1 || errs % 500 == 0) {
          dvdnav_current_title_info(priv->dvdnav, &t, &p);
          printf("DVDNAV stream read error (%u in a row, title %d part %d): %s\n",
                 errs, (int)t, (int)p, dvdnav_err_to_string(priv->dvdnav));
        }
        if (errs >= 2000) {
          printf("DVDNAV: the DVD cannot be read any more, it ends\n");
          read_errs = 0;
          priv->state |= NAV_FLAG_EOF;
        }
        return 0;
      }
      read_errs = 0;
      if (event != DVDNAV_BLOCK_OK)
        dvdnav_get_highlight (priv, 1);
      switch (event) {
        case DVDNAV_STOP: {
          priv->state |= NAV_FLAG_EOF;
          return len;
        }
        case DVDNAV_BLOCK_OK:
        case DVDNAV_NAV_PACKET:
        case DVDNAV_STILL_FRAME:
          return len;
        case DVDNAV_WAIT: {
          if (priv->state & NAV_FLAG_WAIT)
            return len;
          break;
        }
        case DVDNAV_VTS_CHANGE: {
          int tit = 0, part = 0;
          dvdnav_vts_change_event_t *vts_event = (dvdnav_vts_change_event_t *)s->buffer;
          mp_msg(MSGT_CPLAYER,MSGL_INFO, "DVDNAV, switched to title: %d (%s)\r\n", vts_event->new_vtsN,
                 vts_event->new_domain == 2 ? "its film" : vts_event->new_domain == 8 ? "its menus" : vts_event->new_domain == 4 ? "the disc's menus" : "the start");
          priv->state |= NAV_FLAG_CELL_CHANGE;
          priv->state |= NAV_FLAG_AUDIO_CHANGE;
          priv->state |= NAV_FLAG_SPU_CHANGE;
          priv->state &= ~NAV_FLAG_WAIT_SKIP;
          priv->state &= ~NAV_FLAG_WAIT;
          s->end_pos = 0;
          update_title_len(s);
          show_audio_subs_languages(priv->dvdnav);
          if (priv->state & NAV_FLAG_WAIT_READ_AUTO)
            priv->state |= NAV_FLAG_WAIT_READ;
          if(dvdnav_current_title_info(priv->dvdnav, &tit, &part) == DVDNAV_STATUS_OK) {
            mp_msg(MSGT_CPLAYER,MSGL_V, "\r\nDVDNAV, NEW TITLE %d\r\n", tit);
            dvdnav_get_highlight (priv, 0);
            if(priv->title > 0 && tit != priv->title) {
              priv->state |= NAV_FLAG_EOF;
              return 0;
            }
          }
          break;
        }
        case DVDNAV_CELL_CHANGE: {
          priv->state |= NAV_FLAG_CELL_CHANGE;
          priv->state |= NAV_FLAG_AUDIO_CHANGE;
          priv->state |= NAV_FLAG_SPU_CHANGE;
          priv->state &= ~NAV_FLAG_WAIT_SKIP;
          priv->state &= ~NAV_FLAG_WAIT;
          if (priv->state & NAV_FLAG_WAIT_READ_AUTO)
            priv->state |= NAV_FLAG_WAIT_READ;
          if(priv->title > 0 && dvd_last_chapter > 0) {
            int tit=0, part=0;
            if(dvdnav_current_title_info(priv->dvdnav, &tit, &part) == DVDNAV_STATUS_OK && part > dvd_last_chapter) {
              priv->state |= NAV_FLAG_EOF;
              return 0;
            }
          }
          dvdnav_get_highlight (priv, 1);
        }
        break;
        case DVDNAV_AUDIO_STREAM_CHANGE:
          priv->state |= NAV_FLAG_AUDIO_CHANGE;
        break;
        case DVDNAV_SPU_STREAM_CHANGE:
          priv->state |= NAV_FLAG_SPU_CHANGE;
        break;
      }
  }
  mp_msg(MSGT_STREAM,MSGL_DBG2,"DVDNAV fill_buffer len: %d\n",len);
  return len;
}

static int mp_dvdnav_lang_from_sid(stream_t *stream, int sid);
static int mp_dvdnav_lang_from_aid(stream_t *stream, int sid);

static int control(stream_t *stream, int cmd, void* arg) {
  dvdnav_priv_t* priv=stream->priv;
  int tit, part;

  switch(cmd)
  {
    case STREAM_CTRL_SEEK_TO_CHAPTER:
    {
      int chap = *(unsigned int *)arg+1;

      if(chap < 1 || dvdnav_current_title_info(priv->dvdnav, &tit, &part) != DVDNAV_STATUS_OK)
        break;
      if(dvdnav_part_play(priv->dvdnav, tit, chap) != DVDNAV_STATUS_OK)
        break;
      return 1;
    }
    case STREAM_CTRL_GET_NUM_CHAPTERS:
    {
      if(dvdnav_current_title_info(priv->dvdnav, &tit, &part) != DVDNAV_STATUS_OK)
        break;
      if(dvdnav_get_number_of_parts(priv->dvdnav, tit, &part) != DVDNAV_STATUS_OK)
        break;
      if(!part)
        break;
      *(unsigned int *)arg = part;
      return 1;
    }
    case STREAM_CTRL_GET_CURRENT_CHAPTER:
    {
      if(dvdnav_current_title_info(priv->dvdnav, &tit, &part) != DVDNAV_STATUS_OK)
        break;
      *(unsigned int *)arg = part - 1;
      return 1;
    }
    case STREAM_CTRL_GET_TIME_LENGTH:
    {
      if(priv->duration || priv->still_length)
      {
        *(double *)arg = (double)priv->duration / 1000.0;
        return 1;
      }
      break;
    }
    case STREAM_CTRL_GET_ASPECT_RATIO:
    {
      uint8_t ar = dvdnav_get_video_aspect(priv->dvdnav);
      *(double *)arg = !ar ? 4.0/3.0 : 16.0/9.0;
      return 1;
    }
    case STREAM_CTRL_GET_CURRENT_TIME:
    {
      double tm;
      // in double (user 09/12: in float, 2390 s at the first picture of a
      // scene came out a hair below its start, the scene before was taken:
      // next went to the same scene again and again)
      tm = dvdnav_get_current_time(priv->dvdnav)/90000.0;
      if(tm != -1)
      {
        *(double *)arg = tm;
        return 1;
      }
      break;
    }
    case STREAM_CTRL_SEEK_TO_TIME:
    {
      double want = *(double *)arg;
      uint64_t tm = want > 0 ? want * 90000 : 0; // never below the start
      if(dvdnav_time_search(priv->dvdnav, tm) == DVDNAV_STATUS_OK)
        return 1;
      break;
    }
    case STREAM_CTRL_GET_NUM_ANGLES:
    {
        uint32_t curr, angles;
        if(dvdnav_get_angle_info(priv->dvdnav, &curr, &angles) != DVDNAV_STATUS_OK)
          break;
        *(int *)arg = angles;
        return 1;
    }
    case STREAM_CTRL_GET_ANGLE:
    {
        uint32_t curr, angles;
        if(dvdnav_get_angle_info(priv->dvdnav, &curr, &angles) != DVDNAV_STATUS_OK)
          break;
        *(int *)arg = curr;
        return 1;
    }
    case STREAM_CTRL_SET_ANGLE:
    {
        uint32_t curr, angles;
        int new_angle = *(int *)arg;
        if(dvdnav_get_angle_info(priv->dvdnav, &curr, &angles) != DVDNAV_STATUS_OK)
          break;
        if(new_angle>angles || new_angle<1)
            break;
        if(dvdnav_angle_change(priv->dvdnav, new_angle) != DVDNAV_STATUS_OK)
        return 1;
    }
    case STREAM_CTRL_GET_LANG:
    {
        struct stream_lang_req *req = arg;
        int lang = 0;
        switch(req->type) {
        case stream_ctrl_audio:
            lang = mp_dvdnav_lang_from_aid(stream, req->id);
            break;
        case stream_ctrl_sub:
            lang = mp_dvdnav_lang_from_sid(stream, req->id);
            break;
        }
        if (!lang)
            break;
        req->buf[0] = lang >> 8;
        req->buf[1] = lang;
        req->buf[2] = 0;
        return STREAM_OK;
    }
  }

  return STREAM_UNSUPPORTED;
}

static void identify_chapters(dvdnav_t *nav, uint32_t title)
{
  uint64_t *parts=NULL, duration=0;
  uint32_t n, i, t;
  n = dvdnav_describe_title_chapters(nav, title, &parts, &duration);
  if(parts) {
    t = duration / 90;
    mp_msg(MSGT_IDENTIFY, MSGL_V, "ID_DVD_TITLE_%d_LENGTH=%d.%03d\n", title, t / 1000, t % 1000);
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_DVD_TITLE_%d_CHAPTERS=%d\n", title, n);
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "TITLE %u, CHAPTERS: ", title);

    for(i=0; i<n; i++) {
      t = parts[i] /  90000;
      mp_msg(MSGT_IDENTIFY, MSGL_INFO, "%02d:%02d:%02d,", t/3600, (t/60)%60, t%60);
    }
    free(parts);
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "\n");
  }
}

static void identify(dvdnav_priv_t *priv, struct stream_priv_s *p)
{
  uint32_t titles=0, i;
  if(p->track <= 0) {
    dvdnav_get_number_of_titles(priv->dvdnav, &titles);
    for(i=1; i<=titles; i++)
      identify_chapters(priv->dvdnav, i);
  }
  else
    identify_chapters(priv->dvdnav, p->track);
}

static void show_audio_subs_languages(dvdnav_t *nav)
{
  uint8_t lg;
  uint16_t i, lang, format, id, channels;
  int base[7] = {128, 0, 0, 0, 160, 136, 0};
  for(i=0; i<8; i++)
  {
    char tmp[] = "unknown";
    lg = dvdnav_get_audio_logical_stream(nav, i);
    if(lg == 0xff) continue;
    channels = dvdnav_audio_stream_channels(nav, lg);
    if(channels == 0xFFFF)
      channels = 2; //unknown
    else
      channels--;
    lang = dvdnav_audio_stream_to_lang(nav, lg);
    if(lang != 0xFFFF)
    {
      tmp[0] = lang >> 8;
      tmp[1] = lang & 0xFF;
      tmp[2] = 0;
    }
    format = dvdnav_audio_stream_format(nav, lg);
    if(format == 0xFFFF || format > 6)
      format = 1; //unknown
    id = i + base[format];
    mp_msg(MSGT_OPEN,MSGL_STATUS,MSGTR_DVDaudioStreamInfo, i,
           dvd_audio_stream_types[format], dvd_audio_stream_channels[channels], tmp, id);
    if (lang != 0xFFFF && lang && tmp[0])
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_AID_%d_LANG=%s\n", id, tmp);
  }

  for(i=0; i<32; i++)
  {
    char tmp[] = "unknown";
    lg = dvdnav_get_spu_logical_stream(nav, i);
    if(lg == 0xff) continue;
    lang = dvdnav_spu_stream_to_lang(nav, i);
    if(lang != 0xFFFF)
    {
      tmp[0] = lang >> 8;
      tmp[1] = lang & 0xFF;
      tmp[2] = 0;
    }
    mp_msg(MSGT_OPEN,MSGL_STATUS,MSGTR_DVDsubtitleLanguage, lg, tmp);
    if (lang != 0xFFFF && lang && tmp[0])
        mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_SID_%d_LANG=%s\n", lg, tmp);
    { // diagnostics (user 08/12: tracks with one name): what else the disc says
      extern int dvdnav_spu_stream_info(dvdnav_t *, uint8_t, int *, int *, uint32_t *);
      static const char *kinds[16] = { "not said", "normal", "big letters", "for children", "?4",
        "captions", "big captions", "captions for children", "?8", "forced", "?10", "?11", "?12",
        "director's comments", "big director's comments", "director's comments for children" };
      int kind, ext;
      uint32_t c;
      if (lang != 0xFFFF && dvdnav_spu_stream_info(nav, i, &kind, &ext, &c))
        printf("dvdnav: subtitle track %d: language %s, kind %d (%s), extension %d, pictures 4:3 %d wide %d letterbox %d pan-scan %d%s\n",
               i, tmp, kind, kinds[kind & 15], ext, (int)((c >> 24) & 0x1f), (int)((c >> 16) & 0x1f),
               (int)((c >> 8) & 0x1f), (int)(c & 0x1f), c & 0x80000000 ? "" : " (not available)");
    }
  }
}

static int open_s(stream_t *stream,int mode, void* opts, int* file_format) {
  struct stream_priv_s* p = (struct stream_priv_s*)opts;
  char *filename;
  dvdnav_priv_t *priv;

  if(p->device) filename = p->device;
  else if(dvd_device) filename= dvd_device;
  else filename = DEFAULT_DVD_DEVICE;
  if(!(priv=new_dvdnav_stream(filename))) {
    mp_msg(MSGT_OPEN,MSGL_ERR,MSGTR_CantOpenDVD,filename, strerror(errno));
    return STREAM_UNSUPPORTED;
  }

  if(p->track > 0) {
    priv->title = p->track;
    if(dvdnav_title_play(priv->dvdnav, p->track) != DVDNAV_STATUS_OK) {
      mp_msg(MSGT_OPEN,MSGL_FATAL,"dvdnav_stream, couldn't select title %d, error '%s'\n", p->track, dvdnav_err_to_string(priv->dvdnav));
      return STREAM_UNSUPPORTED;
    }
    mp_msg(MSGT_IDENTIFY, MSGL_INFO, "ID_DVD_CURRENT_TITLE=%d\n", p->track);
  } else if (p->track == 0) {
    if(dvdnav_menu_call(priv->dvdnav, DVD_MENU_Root) != DVDNAV_STATUS_OK)
      dvdnav_menu_call(priv->dvdnav, DVD_MENU_Title);
  }
  if(mp_msg_test(MSGT_IDENTIFY, MSGL_INFO))
    identify(priv, p);
  if(p->track > 0)
    show_audio_subs_languages(priv->dvdnav);
  if(dvd_angle > 1)
    dvdnav_angle_change(priv->dvdnav, dvd_angle);

  stream->sector_size = 2048;
  stream->flags = STREAM_READ | MP_STREAM_SEEK;
  stream->fill_buffer = fill_buffer;
  stream->seek = seek;
  stream->control = control;
  stream->close = stream_dvdnav_close;
  stream->type = STREAMTYPE_DVDNAV;
  stream->priv=(void*)priv;
  *file_format = DEMUXER_TYPE_MPEG_PS;

  update_title_len(stream);
  if(!stream->pos && p->track > 0)
    mp_msg(MSGT_OPEN,MSGL_ERR, "INIT ERROR: couldn't get init pos %s\r\n", dvdnav_err_to_string(priv->dvdnav));

  mp_msg(MSGT_OPEN,MSGL_INFO, "Remember to disable MPlayer's cache when playing dvdnav:// streams (adding -nocache to your command line)\r\n");

  return STREAM_OK;
}


void mp_dvdnav_handle_input(stream_t *stream, int cmd, int *button) {
  wii_dvdnav_jumped = 1; // the next cell change is a jump
  dvdnav_priv_t * priv = stream->priv;
  dvdnav_t *nav = priv->dvdnav;
  dvdnav_status_t status=DVDNAV_STATUS_ERR;
  pci_t *pci = dvdnav_get_current_nav_pci(nav);

  if(cmd != MP_CMD_DVDNAV_SELECT && !pci)
    return;

  switch(cmd) {
    case MP_CMD_DVDNAV_UP:
      status = dvdnav_upper_button_select(nav, pci);
      break;
    case MP_CMD_DVDNAV_DOWN:
      status = dvdnav_lower_button_select(nav, pci);
      break;
    case MP_CMD_DVDNAV_LEFT:
      status = dvdnav_left_button_select(nav, pci);
      break;
    case MP_CMD_DVDNAV_RIGHT:
      status = dvdnav_right_button_select(nav, pci);
      break;
    case MP_CMD_DVDNAV_MENU:
      status = dvdnav_menu_call(nav,DVD_MENU_Root);
      break;
    case MP_CMD_DVDNAV_PREVMENU: {
      int title=0, part=0;

      dvdnav_current_title_info(nav, &title, &part);
      if(title) {
        if((status=dvdnav_menu_call(nav, DVD_MENU_Part)) == DVDNAV_STATUS_OK)
          break;
      }
      if((status=dvdnav_menu_call(nav, DVD_MENU_Title)) == DVDNAV_STATUS_OK)
        break;
      status=dvdnav_menu_call(nav, DVD_MENU_Root);
      }
      break;
    case MP_CMD_DVDNAV_SELECT:
      status = dvdnav_button_activate(nav, pci);
      break;
    case MP_CMD_DVDNAV_MOUSECLICK:
      /*
        this is a workaround: in theory the simple dvdnav_lower_button_select()+dvdnav_button_activate()
        should be enough (and generally it is), but there are cases when the calls to dvdnav_lower_button_select()
        and friends fail! Hence we have to call dvdnav_mouse_activate(priv->mousex, priv->mousey) with
        the coodinates saved by mp_dvdnav_update_mouse_pos().
        This last call always works well
      */
      status = dvdnav_mouse_activate(nav, pci, priv->mousex, priv->mousey);
      // the pointer is not on a button: A takes the button chosen with the
      // arrows (user 05/12: A did nothing in a disc menu)
      if(status != DVDNAV_STATUS_OK)
        status = dvdnav_button_activate(nav, pci);
      break;
    default:
      mp_msg(MSGT_CPLAYER, MSGL_V, "Unknown DVDNAV cmd %d\n", cmd);
      break;
  }

  if(status == DVDNAV_STATUS_OK) {
    // the button pressed: its colours "pressed" for a moment (user 08/12:
    // each disc lights its buttons its own way)
    if(cmd == MP_CMD_DVDNAV_SELECT || cmd == MP_CMD_DVDNAV_MOUSECLICK) {
      priv->hl_pressed_ms = GetTimerMS();
      if(!priv->hl_pressed_ms)
        priv->hl_pressed_ms = 1;
    }
    dvdnav_get_current_highlight(nav, button);
    // the box of the button chosen with the arrows, at once (only the
    // pointer showed it: user 05/12)
    dvdnav_get_highlight(priv, 1);
  }
  if(status != DVDNAV_STATUS_OK) // why a key does nothing in a disc's menu
    printf("dvdnav: key %d failed, button %d (%s)\n", cmd, *button, dvdnav_err_to_string(nav));
}

void mp_dvdnav_update_mouse_pos(stream_t *stream, int32_t x, int32_t y, int* button) {
  dvdnav_priv_t * priv = stream->priv;
  dvdnav_t *nav = priv->dvdnav;
  dvdnav_status_t status;
  pci_t *pci = dvdnav_get_current_nav_pci(nav);

  if(!pci) return;

  status = dvdnav_mouse_select(nav, pci, x, y);
  if(status != DVDNAV_STATUS_OK) {
    // not on a button: the nearest one, if the pointer is close to it (the
    // writings of a menu are thin, the pointer of the Wii shakes; user 05/12:
    // the buttons were hard to catch)
    int n, best = 0, bestd = 48 * 48; // up to 48 points of the picture away
    for(n = 0; n < pci->hli.hl_gi.btn_ns; n++) {
      btni_t *b = &pci->hli.btnit[n];
      int x0 = FFMIN(b->x_start, b->x_end), x1 = FFMAX(b->x_start, b->x_end);
      int y0 = FFMIN(b->y_start, b->y_end), y1 = FFMAX(b->y_start, b->y_end);
      int dx = x < x0 ? x0 - x : (x > x1 ? x - x1 : 0);
      int dy = y < y0 ? y0 - y : (y > y1 ? y - y1 : 0);
      if(dx * dx + dy * dy < bestd) {
        bestd = dx * dx + dy * dy;
        best = n + 1;
      }
    }
    if(best > 0)
      status = dvdnav_button_select(nav, pci, best);
  }
  if(status == DVDNAV_STATUS_OK) {
    dvdnav_get_current_highlight(nav, button);
    dvdnav_get_highlight(priv, 1);
  }
  else *button = -1;
  priv->mousex = x;
  priv->mousey = y;
}

static int mp_dvdnav_get_aid_from_format (stream_t *stream, int index, uint8_t lg) {
  dvdnav_priv_t * priv = stream->priv;
  uint8_t format;

  format = dvdnav_audio_stream_format(priv->dvdnav, lg);
  switch(format) {
  case DVDNAV_FORMAT_AC3:
    return index + 128;
  case DVDNAV_FORMAT_DTS:
    return index + 136;
  case DVDNAV_FORMAT_LPCM:
    return index + 160;
  case DVDNAV_FORMAT_MPEGAUDIO:
    return index;
  default:
    return -1;
  }

  return -1;
}

/**
 * \brief mp_dvdnav_aid_from_lang() returns the audio id corresponding to the language code 'lang'
 * \param stream: - stream pointer
 * \param lang: 2-characters language code[s], eventually separated by spaces of commas
 * \return -1 on error, current subtitle id if successful
 */
int mp_dvdnav_aid_from_lang(stream_t *stream, const unsigned char *language) {
  dvdnav_priv_t * priv = stream->priv;
  int k;
  uint8_t lg;
  uint16_t lang, lcode;

  while(language && strlen(language)>=2) {
    lcode = (language[0] << 8) | (language[1]);
    for(k=0; k<32; k++) {
      lg = dvdnav_get_audio_logical_stream(priv->dvdnav, k);
      if(lg == 0xff) continue;
      lang = dvdnav_audio_stream_to_lang(priv->dvdnav, lg);
      if(lang != 0xFFFF && lang == lcode)
        return mp_dvdnav_get_aid_from_format (stream, k, lg);
    }
    language += 2;
    while(language[0]==',' || language[0]==' ') ++language;
  }
  return -1;
}

/* WiiMC+: the audio and the subtitles the disc itself chose (its own menu
   of languages; user 07/12: "the language is chosen in the DVD's menu but
   it does not work"). Audio: the id of the demuxer (0x80 + stream for
   AC-3), -1 if none. Subtitles: the stream, -1 if none or hidden */
int mp_dvdnav_active_aid(stream_t *stream) {
  dvdnav_priv_t *priv = stream->priv;
  int p = dvdnav_get_active_audio_stream(priv->dvdnav);
  if (p < 0)
    return -1;
  return mp_dvdnav_get_aid_from_format(stream, p, p);
}

int mp_dvdnav_active_sid(stream_t *stream) {
  dvdnav_priv_t *priv = stream->priv;
  int p = dvdnav_get_active_spu_stream(priv->dvdnav);
  if (p < 0 || (p & 0x80)) // 0x80: hidden, only the forced ones
    return -1;
  return p & 0x1f;
}

/**
 * \brief mp_dvdnav_lang_from_aid() returns the language corresponding to audio id 'aid'
 * \param stream: - stream pointer
 * \param sid: physical subtitle id
 * \return 0 on error, otherwise language id
 */
static int mp_dvdnav_lang_from_aid(stream_t *stream, int aid) {
  uint8_t lg;
  uint16_t lang;
  dvdnav_priv_t * priv = stream->priv;

  if(aid < 0)
    return 0;
  lg = dvdnav_get_audio_logical_stream(priv->dvdnav, aid & 0x7);
  if(lg == 0xff) return 0;
  lang = dvdnav_audio_stream_to_lang(priv->dvdnav, lg);
  if(lang == 0xffff) return 0;
  return lang;
}


/**
 * \brief mp_dvdnav_sid_from_lang() returns the subtitle id corresponding to the language code 'lang'
 * \param stream: - stream pointer
 * \param lang: 2-characters language code[s], eventually separated by spaces of commas
 * \return -1 on error, current subtitle id if successful
 */
int mp_dvdnav_sid_from_lang(stream_t *stream, const unsigned char *language) {
  dvdnav_priv_t * priv = stream->priv;
  uint8_t lg, k;
  uint16_t lang, lcode;

  while(language && strlen(language)>=2) {
    lcode = (language[0] << 8) | (language[1]);
    for(k=0; k<32; k++) {
      lg = dvdnav_get_spu_logical_stream(priv->dvdnav, k);
      if(lg == 0xff) continue;
      lang = dvdnav_spu_stream_to_lang(priv->dvdnav, k);
      if(lang != 0xFFFF && lang == lcode) {
        return lg;
      }
    }
    language += 2;
    while(language[0]==',' || language[0]==' ') ++language;
  }
  return -1;
}

/**
 * \brief mp_dvdnav_lang_from_sid() returns the language corresponding to subtitle id 'sid'
 * \param stream: - stream pointer
 * \param sid: physical subtitle id
 * \return 0 on error, otherwise language id
 */
static int mp_dvdnav_lang_from_sid(stream_t *stream, int sid) {
    uint8_t k;
    uint16_t lang;
    dvdnav_priv_t *priv = stream->priv;
    if(sid < 0) return 0;
    for (k=0; k<32; k++)
        if (dvdnav_get_spu_logical_stream(priv->dvdnav, k) == sid)
            break;
    if (k == 32)
        return 0;
    lang = dvdnav_spu_stream_to_lang(priv->dvdnav, k);
    if(lang == 0xffff) return 0;
    return lang;
}

// what the disc says a subtitle track (its number) is for: 0 not said,
// 1 normal, 2 big letters, 3 children, 5 captions, 9 forced, 13 comments...
// (the extension code of the track, user 08/12: the disc's menu tells it)
int mp_dvdnav_kind_from_sid(stream_t *stream, int sid) {
  extern int dvdnav_spu_stream_info(dvdnav_t *, uint8_t, int *, int *, uint32_t *);
  dvdnav_priv_t *priv = stream->priv;
  int kind = 0, ext;
  uint32_t c;
  uint8_t k;
  if (sid < 0)
    return 0;
  for (k = 0; k < 32; k++)
    if (dvdnav_get_spu_logical_stream(priv->dvdnav, k) == sid)
      break;
  if (k == 32 || !dvdnav_spu_stream_info(priv->dvdnav, k, &kind, &ext, &c))
    return 0;
  return kind & 15;
}

// the forced subtitles (a track the disc declares "forced") in the language
// of the audio track aid: its number, -1 none (user 09/12: forced tracks
// hidden from the list and shown by themselves in the chosen language)
int mp_dvdnav_forced_sid(stream_t *stream, int aid) {
  extern int dvdnav_spu_stream_info(dvdnav_t *, uint8_t, int *, int *, uint32_t *);
  dvdnav_priv_t *priv = stream->priv;
  int alang = mp_dvdnav_lang_from_aid(stream, aid), found = -1, count = 0;
  uint8_t k, phys;
  for (k = 0; k < 32; k++) {
    int kind = 0, ext;
    uint32_t c;
    phys = dvdnav_get_spu_logical_stream(priv->dvdnav, k);
    if (phys == 0xff || !dvdnav_spu_stream_info(priv->dvdnav, k, &kind, &ext, &c) || (kind & 15) != 9)
      continue;
    count++;
    if (alang && dvdnav_spu_stream_to_lang(priv->dvdnav, k) == alang)
      return phys;
    if (found < 0)
      found = phys;
  }
  // the audio's language not known: the only forced track
  return !alang && count == 1 ? found : -1;
}

/**
 * \brief mp_dvdnav_number_of_subs() returns the count of available subtitles
 * \param stream: - stream pointer
 * \return 0 on error, something meaningful otherwise
 */
int mp_dvdnav_number_of_subs(stream_t *stream) {
  dvdnav_priv_t * priv = stream->priv;
  uint8_t lg, k, n=0;

  if (priv->state & NAV_FLAG_VTS_DOMAIN) return 0;
  for(k=0; k<32; k++) {
    lg = dvdnav_get_spu_logical_stream(priv->dvdnav, k);
    if(lg == 0xff) continue;
    if(lg >= n) n = lg + 1;
  }
  return n;
}

/**
 * \brief mp_dvdnav_get_spu_clut() returns the spu clut
 * \param stream: - stream pointer
 * \return spu clut pointer
 */
unsigned int *mp_dvdnav_get_spu_clut(stream_t *stream) {
    dvdnav_priv_t *priv = stream->priv;
    return (priv->state & NAV_FLAG_SPU_SET) ? priv->spu_clut : NULL;
}

/**
 * \brief mp_dvdnav_get_highlight() get dvdnav highlight struct
 * \param stream: - stream pointer
 * \param hl    : - highlight struct pointer
 */
void mp_dvdnav_get_highlight (stream_t *stream, nav_highlight_t *hl) {
  dvdnav_priv_t *priv = stream->priv;
  dvdnav_highlight_event_t hlev = priv->hlev;

  hl->sx = hlev.sx;
  hl->sy = hlev.sy;
  hl->ex = hlev.ex;
  hl->ey = hlev.ey;
  hl->palette = hlev.palette;
  hl->palette_chosen = hlev.palette;
  // pressed a moment ago: the colours of the disc for a pressed button
  hl->pressed = 0;
  if (priv->hl_pressed_ms) {
    if (GetTimerMS() - priv->hl_pressed_ms < 400 && priv->hl_action) {
      hl->palette = priv->hl_action;
      hl->pressed = 1;
    } else
      priv->hl_pressed_ms = 0;
  }
}

// the disc's colour table now and a count that changes with it
unsigned int *mp_dvdnav_spu_clut_now(stream_t *stream, unsigned int *serial) {
  dvdnav_priv_t *priv = stream->priv;
  *serial = priv->clut_serial;
  return (priv->state & NAV_FLAG_SPU_SET) ? priv->spu_clut : NULL;
}

// the audio tracks the menu (or title) now played declares, -1 unknown
int mp_dvdnav_audio_count(stream_t *stream) {
  extern int dvdnav_wii_pgc_audio_count(dvdnav_t *);
  dvdnav_priv_t *priv = stream->priv;
  return dvdnav_wii_pgc_audio_count(priv->dvdnav);
}

// the stream of the pictures of the menu now on screen (its buttons), -1: none
int mp_dvdnav_menu_spu_stream(stream_t *stream) {
  dvdnav_priv_t *priv = stream->priv;
  int p = dvdnav_get_active_spu_stream(priv->dvdnav);
  if (p < 0)
    return -1;
  return p & 0x1f;
}

/* The previous / next buttons of the bar on a DVD (user 08/12): the next
   scene, from the last scene the next episode (title); back: the start of
   the scene, within its first seconds (in_scene_s < 3) the scene before, from
   the first scene the previous episode. 1: moved, 0: nothing to do */
/* The scene being shown and how far into it, from the disc's scene times
   (user 09/12, the log: "754.9 s into the scene" just after a move, the
   scene's start taken from the player's times: back always started the same
   scene over). now_s: the place shown in the title. 0: not known (a title
   whose scenes are not one after the other) */
static int scene_from_times(dvdnav_t *nav, int tit, double now_s, int *part, double *in_scene) {
  static int c_tit = -1, c_n;
  static uint64_t *c_times;
  static dvdnav_t *c_nav;
  uint64_t dur;
  int i;
  if (c_nav != nav || c_tit != tit) {
    free(c_times);
    c_times = NULL;
    c_n = dvdnav_describe_title_chapters(nav, tit, &c_times, &dur);
    c_tit = tit;
    c_nav = nav;
  }
  if (c_n <= 0 || !c_times || now_s < 0)
    return 0;
  now_s += 0.05; // the first picture of a scene is in it (rounding)
  for (i = 0; i < c_n; i++) {
    double start = i ? c_times[i - 1] / 90000.0 : 0, end = c_times[i] / 90000.0;
    if (now_s >= start && (now_s < end || i == c_n - 1)) {
      if (now_s > end + 5)
        return 0; // past the last scene: the times do not fit this title
      *part = i + 1;
      *in_scene = now_s - start;
      return 1;
    }
  }
  return 0;
}

int mp_dvdnav_scene(stream_t *stream, int dir, double in_scene_s, double now_s) {
  dvdnav_priv_t *priv = stream->priv;
  dvdnav_t *nav = priv->dvdnav;
  int32_t tit = 0, part = 0, parts = 0, to_tit, to_part;
  uint32_t titles = 0;
  const char *what;
  int shown_part;
  double shown_in;

  if (dvdnav_current_title_info(nav, &tit, &part) != DVDNAV_STATUS_OK || tit <= 0 || part <= 0)
    return 0; // a menu
  if (dvdnav_get_number_of_titles(nav, &titles) != DVDNAV_STATUS_OK ||
      dvdnav_get_number_of_parts(nav, tit, &parts) != DVDNAV_STATUS_OK)
    return 0;
  // the scene shown, not the one being read ahead, by the disc's times
  if (scene_from_times(nav, tit, now_s, &shown_part, &shown_in) && shown_part <= parts) {
    part = shown_part;
    in_scene_s = shown_in;
  } else if (now_s >= 0)
    printf("dvdnav: scene times not known for title %d at %.1f s, the player's times used\n", tit, now_s);
  to_tit = tit;
  if (dir > 0) {
    if (part < parts) {
      to_part = part + 1; what = "the next scene";
    } else if ((uint32_t)tit < titles) {
      to_tit = tit + 1; to_part = 1; what = "the next episode";
    } else {
      printf("dvdnav: next: the last scene of the last title (%d of %u), nothing\n", tit, titles);
      return 0;
    }
  } else {
    if (in_scene_s >= 3.0 || (part == 1 && tit == 1)) {
      to_part = part; what = "the start of the scene";
    } else if (part > 1) {
      to_part = part - 1; what = "the scene before";
    } else {
      to_tit = tit - 1; to_part = 1; what = "the previous episode";
    }
  }
  wii_dvdnav_jumped = 1; // the next cell change is a jump
  if (dvdnav_part_play(nav, to_tit, to_part) != DVDNAV_STATUS_OK) {
    printf("dvdnav: %s (title %d scene %d) refused: %s\n", what, to_tit, to_part, dvdnav_err_to_string(nav));
    return 0;
  }
  printf("dvdnav: %s: title %d scene %d -> title %d scene %d (of %d, %.1f s into the scene)\n",
         what, tit, part, to_tit, to_part, parts, in_scene_s);
  return 1;
}

// the title and scene now (0: a menu)
int mp_dvdnav_title_part(stream_t *stream, int *title, int *part) {
  dvdnav_priv_t *priv = stream->priv;
  int32_t t = 0, p = 0;
  if (dvdnav_current_title_info(priv->dvdnav, &t, &p) != DVDNAV_STATUS_OK)
    t = p = 0;
  *title = t; *part = p;
  return t > 0;
}

void mp_dvdnav_switch_title (stream_t *stream, int title) {
  wii_dvdnav_jumped = 1; // the next cell change is a jump
  dvdnav_priv_t *priv = stream->priv;
  uint32_t titles;

  dvdnav_get_number_of_titles (priv->dvdnav, &titles);
  if (title > 0 && title <= titles)
    dvdnav_title_play (priv->dvdnav, title);
}

/**
 * \brief Check if end of stream has been reached
 * \param stream: - stream pointer
 * \return 1 on really eof
 */
int mp_dvdnav_is_eof (stream_t *stream) {
  return ((dvdnav_priv_t *) stream->priv)->state & NAV_FLAG_EOF;
}

/**
 * \brief Skip still frame
 * \param stream: - stream pointer
 * \return 0 on success
 */
int mp_dvdnav_skip_still (stream_t *stream) {
  dvdnav_priv_t *priv = stream->priv;
  if (priv->still_length == 0xff)
    return 1;
  dvdnav_still_skip(priv->dvdnav);
  return 0;
}

/**
 * \brief Skip wait event
 * \param stream: - stream pointer
 * \return 0 on success
 */
int mp_dvdnav_skip_wait (stream_t *stream) {
  dvdnav_priv_t *priv = stream->priv;
  if (!(priv->state & NAV_FLAG_WAIT))
    return 1;
  priv->state &= ~NAV_FLAG_WAIT;
  dvdnav_wait_skip(priv->dvdnav);
  return 0;
}

/**
 * \brief Set wait mode
 * \param stream  : - stream pointer
 * \param mode    : - if true, then suspend block read
 * \param automode: - if true, then VTS or cell change set wait mode
 */
void mp_dvdnav_read_wait (stream_t *stream, int mode, int automode) {
  dvdnav_priv_t *priv = stream->priv;
  if (mode == 0)
    priv->state &= ~NAV_FLAG_WAIT_READ;
  if (mode > 0)
    priv->state |= NAV_FLAG_WAIT_READ;
  if (automode == 0)
    priv->state &= ~NAV_FLAG_WAIT_READ_AUTO;
  if (automode > 0)
    priv->state |= NAV_FLAG_WAIT_READ_AUTO;
}

/**
 * \brief Check if cell has changed
 * \param stream: - stream pointer
 * \param clear : - if true, then clear cell change flag
 * \return 1 if cell has changed
 */
int mp_dvdnav_cell_has_changed (stream_t *stream, int clear) {
  dvdnav_priv_t *priv = stream->priv;
  if (!(priv->state & NAV_FLAG_CELL_CHANGE))
    return 0;
  if (clear) {
    priv->state &= ~NAV_FLAG_CELL_CHANGE;
    priv->state |= NAV_FLAG_STREAM_CHANGE;
  }
  return 1;
}

/**
 * \brief Check if audio has changed
 * \param stream: - stream pointer
 * \param clear : - if true, then clear audio change flag
 * \return 1 if audio has changed
 */
int mp_dvdnav_audio_has_changed (stream_t *stream, int clear) {
  dvdnav_priv_t *priv = stream->priv;

  if (!(priv->state & NAV_FLAG_AUDIO_CHANGE))
    return 0;

  if (clear)
    priv->state &= ~NAV_FLAG_AUDIO_CHANGE;

  return 1;
}

/**
 * \brief Check if SPU has changed
 * \param stream: - stream pointer
 * \param clear : - if true, then clear spu change flag
 * \return 1 if spu has changed
 */
int mp_dvdnav_spu_has_changed (stream_t *stream, int clear) {
  dvdnav_priv_t *priv =  stream->priv;

  if (!(priv->state & NAV_FLAG_SPU_CHANGE))
    return 0;

  if (clear)
    priv->state &= ~NAV_FLAG_SPU_CHANGE;

  return 1;
}

/* Notify if something has changed in stream
 * Can be related to title, chapter, audio or SPU
 */
int mp_dvdnav_stream_has_changed (stream_t *stream) {
  dvdnav_priv_t *priv = stream->priv;

  if (!(priv->state & NAV_FLAG_STREAM_CHANGE))
    return 0;

  priv->state &= ~NAV_FLAG_STREAM_CHANGE;
  return 1;
}

const stream_info_t stream_info_dvdnav = {
  "DVDNAV stream",
  "null",
  "",
  "",
  open_s,
  { "dvdnav", NULL },
  &stream_opts,
  1 // Urls are an option string
};
