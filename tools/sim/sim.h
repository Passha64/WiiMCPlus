/* WiiMC+ simulator (tools/sim/README.md) */
#ifndef SIM_H
#define SIM_H
#include <gccore.h>
#define SIM_W 854   // the buffer: 640 drawn, 854 with SIM_WIDE (16:9, screenwidth)
#define SIM_H 480
void SimClear(GXColor c);
void SimResetMatrix();
bool SimSavePng(const char *path);

// the song "playing" (sim_player.cpp): data the screens ask the player for
struct SimSong
{
	double pos, length;
	bool paused;
	int kbps;
	int current; // its place in browserMusic
};
extern SimSong simSong;
extern const char *simCodec; // the codec the player found ("MP3")
extern const char *simPath; // the path the video bar shows (BrowserPathLabel)

// a screen's loop calls it each turn (SIM_FRAME, menu_internal.h): after a
// few turns it draws mainWindow into the picture; true then
bool SimFrame();
extern const char *simOut;
#endif
