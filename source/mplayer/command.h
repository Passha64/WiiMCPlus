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

#ifndef MPLAYER_COMMAND_H
#define MPLAYER_COMMAND_H

struct MPContext;
struct mp_cmd;

int run_command(struct MPContext *mpctx, struct mp_cmd *cmd);
char *property_expand_string(struct MPContext *mpctx, char *str);
void property_print_help(void);

// WiiMC+ (24/11, the panel "Audio and subtitles"): how many subtitles the
// file has (files, vobsub, the file's own) and the one shown (-1 none)
int mp_sub_count(struct MPContext *mpctx, int *shown);
// the name of subtitle pos (0..count-1): a language code ("ita") and 1, or
// the name of its file and 0; "" and 1 when nothing is known
int mp_sub_name_at(struct MPContext *mpctx, int pos, char *buf, int len);
// WiiMC+: the subtitles at this place are "forced" (only the foreign parts and
// the signs): a track flagged forced, or a file named "x.forced.srt"
int mp_sub_forced_at(struct MPContext *mpctx, int pos);

#endif /* MPLAYER_COMMAND_H */
