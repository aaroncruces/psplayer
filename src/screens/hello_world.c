#include "hello_world.h"

#include <pspctrl.h>
#include <pspdebug.h>
#include <pspkernel.h>

#include "lib/init_subsystems/init_debug_screen.h"
#include "lib/init_subsystems/init_sampling_analog.h"
#include "lib/init_subsystems/psp_callbacks.h"

/*
 * Prints the demo text using the PSP debug screen console.
 *
 * Requires init_debug_screen() to have already initialized the debug screen.
 */
static void show_hello_screen(void) {
	/* Print a tiny message through the SDK debug text console. */
	pspDebugScreenPrintf("\n\nhello!");
	pspDebugScreenPrintf("\n\nPress CROSS to exit.");
}

/*
 * Blocks until the user presses CROSS or the app state is asked to stop.
 *
 * Reads one controller sample at a time, checks the button bitmask, then sleeps
 * briefly so the loop does not spin at full CPU speed.
 */
static void wait_for_cross(void) {
	SceCtrlData pad;
	int waiting = 1;

	/* Poll input until CROSS is observed. */
	while (waiting) {
		sceCtrlReadBufferPositive(&pad, 1);
		if (pad.Buttons & PSP_CTRL_CROSS) {
			waiting = 0;
		}

		/* Sleep briefly so the demo loop does not consume a full CPU slice. */
		sceKernelDelayThread(10000);
	}
}

/*
 * Runs the current demo screen.
 *
 * Picks the init subsystems needed by this screen, displays a short message,
 * waits for CROSS, then asks the PSP runtime to exit back to the shell.
 */
int hello_world_run(void) {
	/* Initialize only the subsystems needed by this old debug-text demo. */
	psp_setup_callbacks();
	init_debug_screen();
	init_sampling_analog();

	/* Show the message and block until the user exits the demo. */
	show_hello_screen();
	wait_for_cross();

	/* Return to the PSP shell after the blocking demo finishes. */
	sceKernelExitGame();
	return 0;
}
