/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * input.h
 * Wii/GameCube controller management
 ***************************************************************************/

#ifndef _INPUT_H_
#define _INPUT_H_

#include <gccore.h>
#include <wiiuse/wpad.h>
#include "utils/3ds.h"
#include "keys.h" // the keys manager: held keys and their repeat

#define PI 				3.14159265f
#define PADCAL			30

void SetupPads();
void UpdatePads();
// keys of the Wii Remote (and of the Classic Controller on it) held at the
// end of the last UpdatePads. Threads that do not call UpdatePads themselves
// (main thread: menu loops) read this, not WPAD_Data()->btns_h: libogc2
// rewrites that struct event by event while it reads them, and from another
// thread the Classic Controller keys came and went (fix187: "+" held and X
// did nothing with the Classic Controller, while they worked with the remote)
extern volatile u32 remoteHeld;
// set by the power button of the Wii Remote when it must only turn off the
// remote (setting remotePower, fix188); UpdatePads turns it off
extern volatile bool remotePowerOff;
void DisableRumble();
void EnableRumble();
void ShutoffRumble();
void RequestRumble(int i);
void DoRumble(int i);
void MPlayerInput();

typedef KeyHold HomeState; // one per place that reads Home (static: starts at zero)
bool RemoteHomePressed(HomeState *s); // Home really pressed (60 ms, remote connected)

// Moving in a file with the left / right arrows (fix178, user's request: as
// the volume). A press moves 5 s; held, the point keeps moving, faster the
// longer the key is held. The file jumps once, when the key goes up (a jump
// every moment would choke a video). While a key is held seekPreview is the
// point the file will jump to, and the bars show it; otherwise it is -1.
// Video: MPlayerInput (MPlayer thread). Music player: MenuPlayer (main thread).
struct SeekScrub { int dir; KeyRepeat rep; u64 call; double target; };
// a press moves 5 s; held 400 ms, the point moves every 100 ms
#define SEEK_SCRUB_INIT { 0, KEY_REPEAT(400, 100), 0, -1 }
extern volatile double seekPreview;
// dir: the arrow held now (-1 left, 1 right, 0 none); pos and len: of the
// file. Returns the second to jump to when the key went up, else -1.
double SeekScrubUpdate(SeekScrub *s, int dir, double pos, double len);

#endif
