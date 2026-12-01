/****************************************************************************
 * WiiMC+
 * keys.cpp - the keys manager: held keys and their repeat (keys.h,
 * docs/KEYS.md)
 ***************************************************************************/
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <stdio.h>

#include "keys.h"
#include "settings/settings.h" // scrollRepeat
#include "libwiigui/gui.h"      // SCROLL_DELAY_*

static u32 MsSince(u64 t, u64 now)
{
	return diff_usec(t, now) / 1000;
}

// --- repeat ---------------------------------------------------------------

bool KeyRepeatUpdate(KeyRepeat *r, int key)
{
	u64 now = gettime();
	if(key == 0)
	{
		r->key = 0;
		return false;
	}
	if(key != r->key) // pressed now (or another key without letting go)
	{
		r->key = key;
		r->since = r->last = now;
		return true;
	}
	if(r->every == 0)
		return false;

	u32 held = MsSince(r->since, now);
	u32 since = MsSince(r->last, now);
	u32 every = (r->fastAfter && held > r->fastAfter) ? r->fastEvery : r->every;
	bool due = r->strict ? (held > r->delay && since > every)
		: (held >= r->delay && since >= every);
	if(!due)
		return false;
	r->last = now;
	return true;
}

void KeyRepeatReset(KeyRepeat *r)
{
	r->key = 0;
}

u32 KeyRepeatHeldMs(const KeyRepeat *r)
{
	return r->key ? MsSince(r->since, gettime()) : 0;
}

// --- held long ------------------------------------------------------------

void KeyHoldDown(KeyHold *h)
{
	h->since = h->seen = gettime();
	if(h->since == 0)
		h->since = 1;
	h->done = false;
}

bool KeyHoldUp(KeyHold *h)
{
	bool shortPress = h->since != 0 && !h->done;
	h->since = 0;
	h->done = false;
	return shortPress;
}

bool KeyHoldDue(const KeyHold *h)
{
	return h->since != 0 && !h->done && MsSince(h->since, gettime()) >= h->ms;
}

void KeyHoldTaken(KeyHold *h)
{
	h->done = true;
	if(h->name)
		printf("keys: %s held %u ms\n", h->name, (unsigned)h->ms);
}

bool KeyHoldLong(KeyHold *h)
{
	if(!KeyHoldDue(h))
		return false;
	KeyHoldTaken(h);
	return true;
}

bool KeyHoldIsDown(const KeyHold *h)
{
	return h->since != 0;
}

void KeyHoldReset(KeyHold *h)
{
	h->since = 0;
	h->done = false;
}

int KeyHoldUpdate(KeyHold *h, bool down)
{
	u64 now = gettime();
	if(down)
		h->seen = now;
	else if(h->since && h->gap && MsSince(h->seen, now) < h->gap)
		down = true; // not seen for a moment: still held

	if(!down)
		return KeyHoldUp(h) ? KEY_SHORT : KEY_NOTHING;
	if(!h->since)
		KeyHoldDown(h);
	return KeyHoldLong(h) ? KEY_LONG : KEY_NOTHING;
}

// --- the arrows of the lists and menus ------------------------------------
// (moved from libwiigui/gui_trigger.cpp unchanged)
#define REPEAT_CONST_FIRST 350000 // us
#define REPEAT_CONST_NEXT   70000

static u32 ArrowFirst()
{
	return WiiSettings.scrollRepeat == 1 ? REPEAT_CONST_FIRST : SCROLL_DELAY_INITIAL;
}

static u32 ArrowNext(u32 d)
{
	if(WiiSettings.scrollRepeat == 1)
		return REPEAT_CONST_NEXT;
	if(d == SCROLL_DELAY_INITIAL)
		return SCROLL_DELAY_LOOP;
	if(d > SCROLL_DELAY_DECREASE)
		return d - SCROLL_DELAY_DECREASE;
	return d;
}

static u64 arrowLast[4]; // when the arrows of each remote last moved
static u32 arrowDelay[4]; // the wait for the next step (us)

bool KeyArrowStep(int chan, bool pressed, bool held)
{
	if(chan < 0 || chan > 3)
		chan = 0;
	if(pressed)
	{
		arrowLast[chan] = gettime();
		arrowDelay[chan] = ArrowFirst();
		return true;
	}
	if(!held)
		return false;
	u64 now = gettime();
	if(diff_usec(arrowLast[chan], now) <= arrowDelay[chan])
		return false;
	arrowLast[chan] = now;
	arrowDelay[chan] = ArrowNext(arrowDelay[chan]);
	return true;
}

// --- presses too close together (keys.h) ---------------------------------

u32 KeyDropBounces(u32 down, u32 held)
{
	static u64 lastDown[32]; // when each button was last taken as pressed
	static bool upSince[32]; // and if it was seen up since then (for the log)
	u64 now = gettime();
	u32 dropped = 0;

	for(int b = 0; b < 32; b++)
	{
		u32 bit = 1u << b;
		if(!(held & bit) && !(down & bit))
			upSince[b] = true;
		if(!(down & bit))
			continue;
		if(lastDown[b] != 0 && MsSince(lastDown[b], now) < KEY_BOUNCE_MS)
		{
			dropped |= bit;
			printf("keys: button %08x pressed again after %u ms (%s): dropped\n", (unsigned)bit,
				(unsigned)MsSince(lastDown[b], now), upSince[b] ? "released in between" : "never released");
			continue; // the time of the first press stays
		}
		lastDown[b] = now;
		upSince[b] = false;
	}
	return down & ~dropped;
}
