/****************************************************************************
 * WiiMC+
 * settings_levels.cpp - settings made of others (settings_levels.h)
 ***************************************************************************/

#include "settings.h"
#include "settings_levels.h"

// each level adds a help to the one before (user 27/11)
int PointerStabilityGet()
{
	if(WiiSettings.pointerSteady == POINTER_STEADY_STRONG)
		return STABILITY_VERY;
	if(WiiSettings.pointerStickyRows)
		return STABILITY_STABLE;
	if(WiiSettings.pointerSteady == POINTER_STEADY_OFF && !WiiSettings.pointerStableClick)
		return STABILITY_FREE;
	return STABILITY_NORMAL;
}

void PointerStabilitySet(int level)
{
	switch(level)
	{
		case STABILITY_FREE: // no help
			WiiSettings.pointerSteady = POINTER_STEADY_OFF;
			WiiSettings.pointerStableClick = 0;
			WiiSettings.pointerStickyRows = 0;
			break;
		case STABILITY_STABLE: // + the rows keep the pointer
			WiiSettings.pointerSteady = POINTER_STEADY_LIGHT;
			WiiSettings.pointerStableClick = 1;
			WiiSettings.pointerStickyRows = 1;
			break;
		case STABILITY_VERY: // + more shaking filtered out
			WiiSettings.pointerSteady = POINTER_STEADY_STRONG;
			WiiSettings.pointerStableClick = 1;
			WiiSettings.pointerStickyRows = 1;
			break;
		default: // Normal: less shaking, the click does not slip
			WiiSettings.pointerSteady = POINTER_STEADY_LIGHT;
			WiiSettings.pointerStableClick = 1;
			WiiSettings.pointerStickyRows = 0;
			break;
	}
}

int VideoSmoothGet()
{
	if(WiiSettings.frameDropping == FRAMEDROPPING_ALWAYS || WiiSettings.skipLoop)
		return SMOOTH_MOST;
	if(WiiSettings.frameDropping == FRAMEDROPPING_DISABLED)
		return SMOOTH_QUALITY;
	return SMOOTH_NORMAL;
}

void VideoSmoothSet(int level)
{
	WiiSettings.frameDropping = level == SMOOTH_QUALITY ? FRAMEDROPPING_DISABLED :
		level == SMOOTH_MOST ? FRAMEDROPPING_ALWAYS : FRAMEDROPPING_AUTO;
	WiiSettings.skipLoop = level == SMOOTH_MOST ? 1 : 0;
}

// onlineSkipLoop: 0 the deblocking filter on, 1 off, 2 off only for H.264
// larger than 640x480 (the decoder decides: wii_auto_skiploop), like the
// files with "Normal" (user 02/12: YouTube at 360 lines showed squares)
// the same three levels for the TV channels and for the web videos of
// Online Media, each with its own pair of values (user 02/12)
static int OnlineLevelGet(int frameDrop, int skipLoop)
{
	if(frameDrop == FRAMEDROPPING_ALWAYS || skipLoop == 1)
		return CHANNEL_SMOOTH;
	return skipLoop == 2 ? CHANNEL_NORMAL : CHANNEL_QUALITY;
}

static void OnlineLevelSet(int level, int *frameDrop, int *skipLoop)
{
	*frameDrop = level == CHANNEL_SMOOTH ? FRAMEDROPPING_ALWAYS : FRAMEDROPPING_AUTO;
	*skipLoop = level == CHANNEL_SMOOTH ? 1 : level == CHANNEL_NORMAL ? 2 : 0;
}

int ChannelSmoothGet() { return OnlineLevelGet(WiiSettings.onlineFrameDrop, WiiSettings.onlineSkipLoop); }
void ChannelSmoothSet(int level) { OnlineLevelSet(level, &WiiSettings.onlineFrameDrop, &WiiSettings.onlineSkipLoop); }
int OnlineVideoSmoothGet() { return OnlineLevelGet(WiiSettings.onlineVideoFrameDrop, WiiSettings.onlineVideoSkipLoop); }
void OnlineVideoSmoothSet(int level) { OnlineLevelSet(level, &WiiSettings.onlineVideoFrameDrop, &WiiSettings.onlineVideoSkipLoop); }
