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
	pspDebugScreenPrintf("\n\nhello!");
	pspDebugScreenPrintf("\n\nPress CROSS to exit.");
}

/*
 * Blocks until the user presses CROSS or the app state is asked to stop.
 *
 * Reads one controller sample at a time, checks the button bitmask, then sleeps
 * briefly so the loop does not spin at full CPU speed.
 */
static void wait_for_cross(PsplayerAppState *app_state) {
	SceCtrlData pad;

	while (psplayer_app_state_is_running(app_state)) {
		sceCtrlReadBufferPositive(&pad, 1);
		if (pad.Buttons & PSP_CTRL_CROSS) {
			psplayer_app_state_request_exit(app_state);
		}
		sceKernelDelayThread(10000);
	}
}

/*
 * Runs the current demo screen.
 *
 * Picks the init subsystems needed by this screen, displays a short message,
 * waits for CROSS, then asks the PSP runtime to exit back to the shell.
 */
int hello_world_run(PsplayerAppState *app_state) {
	psp_setup_callbacks();
	init_debug_screen();
	init_sampling_analog();

	show_hello_screen();
	wait_for_cross(app_state);

	sceKernelExitGame();
	return 0;
}
