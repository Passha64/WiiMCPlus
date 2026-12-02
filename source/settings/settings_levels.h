/****************************************************************************
 * WiiMC+
 * settings_levels.h - settings made of others (user 27/11)
 *
 * A few choices of the settings pages set more saved settings together, so
 * one name says what they do:
 * - Pointer Stability: Free / Normal / Stable / Very Stable sets
 *   pointerSteady, pointerStableClick and pointerStickyRows;
 * - Heavy Video Smoothness (files): Best Quality / Normal / Smoothest sets
 *   frameDropping and skipLoop;
 * - Channel Smoothness (online): Quality / Smoothness sets onlineFrameDrop
 *   and onlineSkipLoop.
 * The saved settings stay as they were (settings.xml, the player read
 * them); Get says the level they make (the nearest one), Set writes it.
 ***************************************************************************/

#ifndef _SETTINGS_LEVELS_H_
#define _SETTINGS_LEVELS_H_

enum { STABILITY_FREE, STABILITY_NORMAL, STABILITY_STABLE, STABILITY_VERY, STABILITY_LEVELS };
int PointerStabilityGet();
void PointerStabilitySet(int level);

enum { SMOOTH_QUALITY, SMOOTH_NORMAL, SMOOTH_MOST, SMOOTH_LEVELS };
int VideoSmoothGet();
void VideoSmoothSet(int level);

enum { CHANNEL_QUALITY, CHANNEL_NORMAL, CHANNEL_SMOOTH, CHANNEL_LEVELS }; // Normal: user 02/12 (also the web videos of Online Media)
int ChannelSmoothGet();   // TV channels
void ChannelSmoothSet(int level);
int OnlineVideoSmoothGet(); // the web videos of Online Media (user 02/12)
void OnlineVideoSmoothSet(int level);

#endif
