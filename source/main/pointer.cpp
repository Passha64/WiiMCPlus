/****************************************************************************
 * WiiMC+
 *
 * pointer.cpp
 * The Wii Remote pointer made easier to aim: see pointer.h. Runs inside
 * UpdatePads (input.cpp, under its lock), on the remote's data, before the
 * menus and the pointer drawing read it. With the three settings off the
 * pointer is exactly what the remote sent.
 ***************************************************************************/

#include <gccore.h>
#include <math.h>
#include <stdio.h>
#include <ogc/lwp_watchdog.h>

#include "settings.h"
#include "libwiigui/gui.h"
#include "pointer.h"

#define HISTORY          32   // positions kept (about half a second)
#define CLICK_LOOKBACK   80   // ms: Stable Click takes the position this long before A...
#define CLICK_HOLD       150  // ms: ...and keeps the pointer there this long
#define STICKY_MARGIN    10   // pixels past the edge of the selected row (rows are 32)

// Steady Pointer: "1 euro" filter (Casiez, Roussel, Vogel 2012): a low-pass
// whose cut-off rises with the speed, so the shaking of a still hand is
// smoothed and a real movement follows at once
struct SteadyLevel { float minCutoff, beta; };
static const SteadyLevel steadyLevels[] = {
	{ 0, 0 },          // POINTER_STEADY_OFF
	{ 1.5f, 0.008f },  // POINTER_STEADY_LIGHT
	{ 0.6f, 0.006f },  // POINTER_STEADY_STRONG
};
#define SPEED_CUTOFF 1.0f   // Hz, for the speed itself
#define SHAKE_SPEED  250.0f // pixels per second: below this it is the hand shaking, not
                            // a movement, and the filter stays closed

struct Sample { u64 ms; float x, y; };

static Sample history[HISTORY];
static int historyNext = 0, historyCount = 0;

static bool tracking = false;     // the pointer was on the screen at the last reading
static float fx, fy;              // filtered position
static float speed;               // filtered speed, pixels per second
static u64 lastMs;
static float writtenX, writtenY;  // what we put in the remote's data last time

static u64 holdUntil = 0;         // Stable Click: the pointer held until then...
static float holdX, holdY;        // ...here

static u64 NowMs()
{
	return ticks_to_millisecs(gettime());
}

static float Alpha(float cutoff, float dt)
{
	float tau = 1.0f / (2.0f * M_PI * cutoff);
	return 1.0f / (1.0f + tau / dt);
}

static void Remember(u64 now, float x, float y)
{
	history[historyNext].ms = now;
	history[historyNext].x = x;
	history[historyNext].y = y;
	historyNext = (historyNext + 1) % HISTORY;
	if(historyCount < HISTORY)
		historyCount++;
}

// the newest position at least CLICK_LOOKBACK old (or the oldest one kept)
static const Sample *Before(u64 now)
{
	const Sample *found = NULL;
	for(int i = 1; i <= historyCount; i++)
	{
		const Sample *s = &history[(historyNext - i + HISTORY) % HISTORY];
		found = s;
		if(now - s->ms >= CLICK_LOOKBACK)
			break;
	}
	return found;
}

void PointerFilter(WPADData *wp)
{
	if(!wp->ir.valid)
	{
		tracking = false;
		historyCount = 0;
		holdUntil = 0;
		return;
	}

	u64 now = NowMs();

	// a new reading of the remote, or the data we already changed (UpdatePads
	// is called by more than one thread, and the data stays as it is until
	// the remote sends again)
	bool fresh = !tracking || wp->ir.x != writtenX || wp->ir.y != writtenY;
	if(fresh)
	{
		float x = wp->ir.x, y = wp->ir.y;
		int level = WiiSettings.pointerSteady;
		if(tracking && level > POINTER_STEADY_OFF && level <= POINTER_STEADY_STRONG)
		{
			float dt = (now - lastMs) / 1000.0f;
			if(dt <= 0)
				dt = 1.0f / 60;
			if(dt > 0.2f)
			{
				// a long pause (a folder opening keeps the program busy): before,
				// the pointer started again from here, a jump the hand had not
				// made, with the shaking let through for a moment. Now it goes on
				// as after a normal reading: it stays still if the hand shook only,
				// and goes quickly but smoothly where the hand really went
				printf("pointer: %d ms without readings, filter goes on\n", (int)(dt * 1000));
				dt = 1.0f / 60;
				speed = 0;
			}
			{
				float v = sqrtf((x - fx) * (x - fx) + (y - fy) * (y - fy)) / dt;
				speed += Alpha(SPEED_CUTOFF, dt) * (v - speed);
				float moving = speed > SHAKE_SPEED ? speed - SHAKE_SPEED : 0;
				float a = Alpha(steadyLevels[level].minCutoff + steadyLevels[level].beta * moving, dt);
				fx += a * (x - fx);
				fy += a * (y - fy);
			}
		}
		else
		{
			fx = x;
			fy = y;
			speed = 0;
		}
		tracking = true;
		lastMs = now;
		Remember(now, fx, fy);
	}

	// Stable Click: pressing A tilts the remote down a little; the press
	// counts where the pointer was just before
	if(WiiSettings.pointerStableClick && (wp->btns_d & WPAD_BUTTON_A) && now >= holdUntil)
	{
		const Sample *s = Before(now);
		if(s)
		{
			holdX = s->x;
			holdY = s->y;
			holdUntil = now + CLICK_HOLD;
		}
	}

	if(now < holdUntil)
	{
		wp->ir.x = holdX;
		wp->ir.y = holdY;
	}
	else
	{
		wp->ir.x = fx;
		wp->ir.y = fy;
	}
	writtenX = wp->ir.x;
	writtenY = wp->ir.y;
}

int PointerStickyMargin()
{
	return WiiSettings.pointerStickyRows ? STICKY_MARGIN : 0;
}

bool PointerStickToRow(GuiTrigger *t, GuiElement *row, GuiTrigger *out)
{
	int margin = PointerStickyMargin();
	if(margin == 0 || !t || !row || !t->wpad->ir.valid || !row->IsVisible())
		return false;
	int x = t->wpad->ir.x, y = t->wpad->ir.y;
	int left = row->GetLeft(), top = row->GetTop();
	int width = row->GetWidth(), height = row->GetHeight();
	if(x < left || x >= left + width)
		return false; // beside the list (scroll bar, buttons): no help
	if(y >= top && y < top + height)
		return false; // already on it
	if(y < top - margin || y >= top + height + margin)
		return false; // well into another row
	*out = *t;
	out->wpaddata = *t->wpad;
	out->wpad = &out->wpaddata;
	out->wpaddata.ir.y = y < top ? top : top + height - 1;
	return true;
}

// ---------------------------------------------------------------------------
// Arrow buttons and the pointer (fix321)
// ---------------------------------------------------------------------------

#define KEYNAV_RELEASE 48 // pixels, a row and a half: a shaking hand stays well within

static bool keyNav = false;    // the arrows chose the row; the pointer waits
static bool keyNavRef = false; // where the pointer was is known
static int keyNavX, keyNavY;

void PointerKeyNav(const WPADData *wp)
{
	keyNav = true;
	keyNavRef = wp->ir.valid;
	keyNavX = wp->ir.x;
	keyNavY = wp->ir.y;
}

bool PointerHoverPaused(const WPADData *wp)
{
	if(!keyNav)
		return false;
	if(!wp->ir.valid)
		return true; // off the screen: it points at nothing anyway
	if(!keyNavRef)
	{
		// it was off the screen at the press: from where it comes back
		keyNavRef = true;
		keyNavX = wp->ir.x;
		keyNavY = wp->ir.y;
		return true;
	}
	int dx = (int)wp->ir.x - keyNavX, dy = (int)wp->ir.y - keyNavY;
	if(dx * dx + dy * dy < KEYNAV_RELEASE * KEYNAV_RELEASE)
		return true;
	keyNav = false; // the remote really moved: the pointer counts again
	return false;
}

// ---------------------------------------------------------------------------
// Row Size (fix322): row height and its text
// ---------------------------------------------------------------------------

int fileBrowserRows = 0;

int ListRowHeight()
{
	static const int h[] = { 32, 48, 40, 64 }; // Compact 32, Normal 48 (the drafts), Medium 40 (user 01/12); 3 unused
	return h[WiiSettings.listRowSize & 3];
}

int ListTextSize()
{
	static const int t[] = { 16, 20, 18, 28 }; // Compact 16 (user 01/12, was 18), Normal 20, Medium 18
	return t[WiiSettings.listRowSize & 3];
}

static int seenTop = -1, seenRowH = 32, seenRows = 0;
static int seenMid[16], seenMidN = -1; // ListSeenRows

void ListSeen(int top, int rowH, int rows)
{
	seenTop = top;
	seenRowH = rowH;
	seenRows = rows;
	seenMidN = -1; // evenly spaced again
}

// rows not evenly spaced (settings with section titles): the middle of each
void ListSeenRows(const int *mid, int rows)
{
	seenMidN = rows > 16 ? 16 : rows;
	for(int i = 0; i < seenMidN; i++)
		seenMid[i] = mid[i];
}

int ListRowY(int n)
{
	if(seenMidN >= 0)
		return (n >= 0 && n < seenMidN) ? seenMid[n] : -1;
	if(seenTop < 0 || n < 0 || n >= seenRows)
		return -1;
	return seenTop + n * seenRowH + seenRowH / 2;
}

int ListRowsFor(int rows32)
{
	int n = rows32 * 32 / ListRowHeight();
	return n < 1 ? 1 : n;
}
