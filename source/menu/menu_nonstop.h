/****************************************************************************
 * WiiMC+ "Non-stop music" (user 25/11): when the queue of the music is over
 * (Repeat off, the last song ended), a radio chosen by the user among the
 * favourite radios starts, so the music goes on. Set in Settings > Music
 * (WiiSettings.nonStop, nonStopUrl, nonStopName). "Favourite music" will be
 * the other choice when there are favourite songs.
 *
 * NonStopQueueOver: from the MPlayer thread (the queue ended, playback.cpp);
 * NonStopPoll: the menu thread (the music bar's update, in every list and in
 * the music player), starts the radio once the player has stopped.
 ***************************************************************************/
#ifndef _MENU_NONSTOP_H_
#define _MENU_NONSTOP_H_

#ifdef __cplusplus
extern "C" {
#endif
void NonStopQueueOver(); // the last song of the queue ended (Repeat off)
#ifdef __cplusplus
}
#endif

void NonStopPoll();
// the radio is in the favourite radios (user 25/11): NonStopPoll opens
// Online Media on that list and the list starts it, selected, as if chosen
// there (B from the player goes back to it, the arrows change station).
// True once, with its address and name, for the list that opens
bool NonStopTakeStart(char *url, int ulen, char *name, int nlen);
// what starts at the end of the queue: true and its name when on
bool NonStopNext(char *name, int len);
// Settings > Music: on / off (on without a radio asks for one) and the radio
void NonStopSwitch();
void NonStopChooseRadio();

#endif
