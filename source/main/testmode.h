/****************************************************************************
 * WiiMC+
 *
 * testmode.h
 * Test build only (make TEST=1, defines WIIMC_TEST): plays a scenario of
 * presses read from <app folder>/test/scenario.txt, so that tools/test can
 * drive WiiMC+ in Dolphin without anybody at the remote. In a normal build
 * every function here is an empty inline and nothing is compiled in.
 * The scenario format is described in tools/test/README.md.
 ***************************************************************************/

#ifndef _TESTMODE_H_
#define _TESTMODE_H_

#include <stddef.h>
#include <stdbool.h>
#include <wiiuse/wpad.h>

#ifdef __cplusplus
extern "C" { // smb2_devoptab.c (C) uses the network ones
#endif

#ifdef WIIMC_TEST

// UpdatePads (input.cpp), right after the remote was read: the scenario's
// buttons and pointer replace what the remote sent
void TestModeApplyPads(WPADData *wp);
// UpdatePads, after pointer.cpp: what the menus will see (the scenario can
// measure how much the pointer moves, "misura-tremolio")
void TestModeSawPointer(const WPADData *wp);
// networkop.cpp, smb2_devoptab.c: after "rete-persa" in the scenario, the
// next network source or SMB connection fails once (TestModeNetworkDown) and
// the next check sees no IP once (TestModeNoIP), as when the Wii lost its
// network
bool TestModeNetworkDown();
bool TestModeNoIP();
// networkop.cpp: after "rete-giu <s>" the Wii has no IP for s seconds (NetHostIP)
bool TestModeNetGone();
// netretry.cpp: after "internet-giu <s>" the internet does not answer for s
// seconds (the Wii keeps its IP); after "internet-prova <ip>" the test
// servers (192.0.2.x) count as the internet and the look at the internet
// connects to ip:8080 instead of 1.1.1.1 (unreachable from Dolphin). ref
// may be NULL: only "is it set"
bool TestModeInternetGone();
bool TestModeInternetRef(char *ref, int len);
// netretry.cpp: after "attesa-rete <s>" the wait for a lost network lasts s
// seconds instead of 10 minutes (0: not set)
int TestModeNetWaitSec();
// the same for the devices only (smb2_devoptab.c, dlna.c), after
// "rete-persa-dispositivo": a connection inside a folder or a file fails
bool TestModeDeviceNetworkDown();
// after "rete-bloccata": the next 3 device connections get no answer while
// the Wii keeps its IP, as when its network got stuck (fix315)
bool TestModeDeviceStuck();
// safesave.c: after "taglia-salvataggio <n>" the next save stops after step
// n as if the power went (docs/SAFE-SAVING.md); 0 normally. Used once.
int TestModeSaveCut();
// every message written to stdout/stderr (wiimc.cpp): lets the scenario wait
// for a log line. Runs under the log's mutex: it must not print.
void TestModeSawOutput(const char *text, size_t len);

#else

static inline void TestModeApplyPads(WPADData *wp) { (void)wp; }
static inline void TestModeSawOutput(const char *text, size_t len) { (void)text; (void)len; }
static inline void TestModeSawPointer(const WPADData *wp) { (void)wp; }
static inline bool TestModeNetworkDown() { return false; }
static inline bool TestModeNoIP() { return false; }
static inline bool TestModeNetGone() { return false; }
static inline bool TestModeInternetGone() { return false; }
static inline bool TestModeInternetRef(char *ref, int len) { (void)ref; (void)len; return false; }
static inline int TestModeNetWaitSec() { return 0; }
static inline bool TestModeDeviceNetworkDown() { return false; }
static inline bool TestModeDeviceStuck() { return false; }
static inline int TestModeSaveCut() { return 0; }

#endif

#ifdef __cplusplus
}
#endif

#endif
