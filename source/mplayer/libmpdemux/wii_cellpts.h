#ifndef WII_CELLPTS_H
#define WII_CELLPTS_H
/* WiiMC+: one time line across the cells of a DVD film (wii_cellpts.c) */
void wii_cellpts_reset(void);           /* a seek, a menu, a jump: times as they are */
void wii_cellpts_go_on(void);           /* the film goes on into its next cell */
void wii_cellpts_stop(void);            /* a cell change that is a jump */
double wii_cellpts_fix(int kind, double pts);
void wii_cellpts_state(double *pic, double *snd, int *active_now); // diagnostics /* 0 picture, 1 sound, 2 subtitles */
#endif
