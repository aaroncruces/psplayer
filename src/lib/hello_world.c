#include "hello_world.h"

#include <pspctrl.h>
#include <pspdebug.h>
#include <pspkernel.h>

#include "init_subsystems/init_debug_screen.h"
#include "init_subsystems/init_sampling_analog.h"
#include "init_subsystems/psp_callbacks.h"

/*
 * Prints the demo text using the PSP debug screen console.
 *
 * Requires init_debug_screen() to have already initialized the debug screen.
 */
static void show_hello_screen(void) {
	pspDebugScreenPrintf("\n\nnew message!");
	pspDebugScreenPrintf("\n\nPress CROSS to exit.");
}

/*
 * Blocks until the user presses CROSS.
 *
 * Reads one controller sample at a time, checks the button bitmask, then sleeps
 * briefly so the loop does not spin at full CPU speed.
 */
static void wait_for_cross(void) {
	SceCtrlData pad;

	while (1) {
		sceCtrlReadBufferPositive(&pad, 1);
		if (pad.Buttons & PSP_CTRL_CROSS) {
			break;
		}
		sceKernelDelayThread(10000);
	}
}

/*
 * Runs the current demo flow.
 *
 * Picks the init subsystems needed by this demo, displays a short message, waits
 * for CROSS, then asks the PSP runtime to exit back to the shell.
 */
int hello_world_run(void) {
	psp_setup_callbacks();
	init_debug_screen();
	init_sampling_analog();

	show_hello_screen();
	wait_for_cross();

	sceKernelExitGame();
	return 0;
}
