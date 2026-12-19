/*
 * WiiMC+: one time line across the cells of a DVD film (user 08/12,
 * SpongeBob: every cell change threw the sound away and set the picture's
 * time to 0; the sound restarted ~1.3 s off and was chased for half a
 * minute, with the picture held every 2 s).
 *
 * The cells of a film often start their times again from about 0. When the
 * film goes on into the next cell by itself (stream_dvdnav.c says when),
 * nothing is thrown away: the times of the new cell are moved on so that
 * they follow the old ones. The jump is seen in the times themselves: the
 * first packet of a kind (picture, sound) whose time goes back by more than
 * half a second starts a new cell; the offset is worked out once, from that
 * first packet, and the other kinds take the same offset when their own
 * jump comes, so picture and sound keep the step the disc gives them.
 * A seek, a menu or a jump by hand clears it all (wii_cellpts_reset).
 */
#include <stdio.h>
#include "wii_cellpts.h"

#define KINDS 3            /* 0 picture, 1 sound, 2 subtitles */
#define MAX_EPOCHS 64

static int active;         /* a film going on across cells */
static double last[KINDS]; /* last time of each kind, before the offset */
static int seen[KINDS];
static int epoch[KINDS];
static int epochs;
static double offset[MAX_EPOCHS];

void wii_cellpts_reset(void)
{
	int k;
	if (epochs)
		printf("dvdnav: the cells' times back to the disc's (%d moves dropped)\n", epochs);
	active = 0;
	epochs = 0;
	offset[0] = 0;
	for (k = 0; k < KINDS; k++) {
		seen[k] = 0;
		epoch[k] = 0;
	}
}

void wii_cellpts_go_on(void)
{
	active = 1;
}

void wii_cellpts_stop(void)
{
	active = 0; // a jump: its times are not a next cell (the reset follows)
}

double wii_cellpts_fix(int kind, double pts)
{
	if (kind < 0 || kind >= KINDS)
		return pts;
	if (kind == 2) // subtitles are rare: the newest offset
		return pts + offset[epochs];
	if (seen[kind] && active && pts < last[kind] - 0.5) {
		if (epoch[kind] < epochs)
			epoch[kind]++; // the other kind found this cell first
		else if (epochs + 1 < MAX_EPOCHS) {
			// a new cell: its times follow the old ones (a frame later)
			epochs++;
			offset[epochs] = offset[epoch[kind]] + last[kind] + 0.04 - pts;
			epoch[kind] = epochs;
			printf("dvdnav: the next cell of the film: its times moved on by %.2f s (%s)\n",
			       offset[epochs], kind ? "sound first" : "picture first");
		}
	}
	seen[kind] = 1;
	last[kind] = pts;
	return pts + offset[epoch[kind]];
}

// diagnostics: the offsets the picture and the sound have now
void wii_cellpts_state(double *pic, double *snd, int *active_now)
{
	*pic = offset[epoch[0]];
	*snd = offset[epoch[1]];
	*active_now = active;
}
