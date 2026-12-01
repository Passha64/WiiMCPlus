/****************************************************************************
 * WiiMC+
 * keys.h - the keys manager: held keys and their repeat (docs/KEYS.md)
 *
 * Before, every place that needed "a key held down" kept its own clocks:
 * the volume in Online Media, "+" held in the Music list, B held, 1 held,
 * the keys of the music player, A held on a song, the arrows of the screen
 * area, Home in a video. The times stay theirs; the counting is here:
 *  - KeyRepeat: a key that acts when it goes down and again while held
 *    (after a first wait, one step every so often, faster when held long);
 *  - KeyHold: a short press or a long one (one action when held long
 *    enough, written in the log).
 * Each place keeps its own KeyRepeat / KeyHold (state of one key); they are
 * not shared between threads.
 ***************************************************************************/
#ifndef _KEYS_H_
#define _KEYS_H_

#include <gctypes.h>

// --- repeat ---------------------------------------------------------------
// times in ms. delay: the first repeat comes when the key has been down this
// long; every: then one repeat every ...; fastAfter / fastEvery: held longer
// than fastAfter, one every fastEvery (0: never faster). every 0: no repeat.
struct KeyRepeat
{
	u32 delay, every, fastAfter, fastEvery;
	bool strict;     // the times must be passed (">"), not reached (">=")
	int key;         // the key held now, 0 none
	u64 since, last; // when it went down, when it last acted
};
#define KEY_REPEAT(delay, every) { (delay), (every), 0, 0, false, 0, 0, 0 }
#define KEY_REPEAT_FAST(delay, every, fastAfter, fastEvery) { (delay), (every), (fastAfter), (fastEvery), false, 0, 0, 0 }
#define KEY_REPEAT_STRICT(delay, every) { (delay), (every), 0, 0, true, 0, 0, 0 }

// key: which key is held now (any number but 0 that names it: a bit, a
// command), 0 for none. Another key without letting go counts as a new
// press. True when the key went down and at every repeat.
bool KeyRepeatUpdate(KeyRepeat *r, int key);
void KeyRepeatReset(KeyRepeat *r);
// how long the key has been held (ms), 0 if none
u32 KeyRepeatHeldMs(const KeyRepeat *r);

// --- held long ------------------------------------------------------------
enum { KEY_NOTHING = 0, KEY_SHORT, KEY_LONG };

struct KeyHold
{
	u32 ms;           // held this long: the long action
	u32 gap;          // KeyHoldUpdate: released only after this long without
	                  // the key (ms; a held key can look released for a
	                  // moment), 0: at once
	const char *name; // for the log ("keys: <name> held"), NULL: no line
	u64 since;        // down since (0: up)
	u64 seen;         // last time seen down (gap)
	bool done;        // the long action was taken for this press
};
#define KEY_HOLD(ms, name) { (ms), 0, (name), 0, 0, false }
#define KEY_HOLD_GAP(ms, gap, name) { (ms), (gap), (name), 0, 0, false }

// by events (when the place sees the press and the release itself)
void KeyHoldDown(KeyHold *h);
// the key went up: true for a short press (down, and the long action not
// taken). Without a press seen before: false
bool KeyHoldUp(KeyHold *h);
// held long enough and the long action not yet taken
bool KeyHoldDue(const KeyHold *h);
// the long action is taken (once per press; the line in the log)
void KeyHoldTaken(KeyHold *h);
// KeyHoldDue, then KeyHoldTaken: true once per press
bool KeyHoldLong(KeyHold *h);
bool KeyHoldIsDown(const KeyHold *h);
void KeyHoldReset(KeyHold *h);

// by the state of the key, read every turn: KEY_LONG once when it has been
// held long enough, KEY_SHORT when it went up before that
int KeyHoldUpdate(KeyHold *h, bool down);

// --- the arrows of the lists and menus ------------------------------------
// GuiTrigger::Up/Down/Left/Right (libwiigui). As libwiigui always did: one
// clock per remote (chan 0-3), shared by the four arrows and by every element
// that asks in the same turn: the first one that asks when a repeat is due
// takes it, the others see none until the next one. A press (pressed) is seen
// by all. The pace is Held Up/Down in Settings (scrollRepeat): Progressive,
// after 0.2 s faster and faster; Constant, after 0.35 s one every 70 ms.
// held: an arrow of this remote down (or pressed); true: move one step
bool KeyArrowStep(int chan, bool pressed, bool held);

// --- presses too close together (user 26/11) ------------------------------
// One click sometimes counted twice: Settings opened and the same click
// changed the language on the next screen. Nobody presses the same button
// twice within KEY_BOUNCE_MS (a fast finger taps 6-8 times a second, 125 ms
// or more apart): a second press of the same button that soon is the same
// press seen again, and is dropped (a line in the log, "keys: ... dropped").
// down / held: btns_d / btns_h of the remote just read; returns down without
// the presses dropped. UpdatePads only (one thread at a time).
#define KEY_BOUNCE_MS 100
u32 KeyDropBounces(u32 down, u32 held);

#endif
