/****************************************************************************
 * WiiMC
 *
 * crashscreen.c
 * The crash screen visible even when the picture was blanked (fix219/220)
 *
 * A crash while the picture is black (VIDEO_SetBlack: a video being closed,
 * the screen going back to the menu, the paused video's blank screen) showed
 * nothing: the Wii stayed black and restarted by itself 30 s later
 * (__exception_setreload(30) in wiimc.cpp), with no registers or addresses
 * to find the cause (user's report: B on a TV channel).
 *
 * libogc2's dispatcher calls c_default_exceptionhandler() (another object
 * file, so the linker's --wrap reaches it, see the Makefile). That handler
 * draws into the current framebuffer but never turns the picture on.
 *
 * fix219 called VIDEO_SetBlack(false) + VIDEO_Flush() here, which was not
 * enough (still black, user's test): VIDEO_Flush() only marks the video
 * registers as changed, the VI retrace interrupt writes them, and an
 * exception runs with interrupts off. fix220 turned interrupts on for 0.1 s:
 * the Wii then hung for good (other threads ran in the middle of a crash).
 * Now the retrace handler of libogc2 (IRQ_GetHandler) is called directly,
 * twice, with interrupts still off: it writes the changed registers (it does
 * so even when no display interrupt is pending, checked in the
 * disassembly). WiiMC's own pre-retrace callback (video.cpp, it flips
 * framebuffers) is removed first, so the crash screen stays in the
 * framebuffer the handler draws into. No memory is allocated, no file is
 * written.
 ***************************************************************************/

#include <gccore.h>
#include <ogc/context.h>
#include <ogc/irq.h>

extern void udelay(u32 usec);
void __real_c_default_exceptionhandler(frame_context *ctx);

void __wrap_c_default_exceptionhandler(frame_context *ctx)
{
	irq_handler_t retrace = IRQ_GetHandler(IRQ_PI_VI);

	VIDEO_SetPreRetraceCallback(NULL);
	VIDEO_SetPostRetraceCallback(NULL);
	VIDEO_SetBlack(false);
	VIDEO_Flush();
	if(retrace)
	{
		retrace(IRQ_PI_VI, ctx); // writes the registers marked by VIDEO_Flush
		udelay(20000);           // a frame later, once more
		retrace(IRQ_PI_VI, ctx);
	}

	__real_c_default_exceptionhandler(ctx);
}
