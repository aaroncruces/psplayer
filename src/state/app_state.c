#include "app_state.h"

/*
 * Initializes app-wide state with a known first screen.
 *
 * A NULL check keeps early callers from crashing if setup code is rearranged
 * while the app structure is still evolving.
 */
void psplayer_app_state_init(PsplayerAppState *state, PsplayerScreenId initial_screen) {
	if (state == 0) {
		return;
	}

	state->is_running = 1;
	state->current_screen = initial_screen;
}

/*
 * Marks the app as no longer running.
 *
 * This does not call sceKernelExitGame(); it only changes shared app state so
 * the caller can decide the right shutdown point.
 */
void psplayer_app_state_request_exit(PsplayerAppState *state) {
	if (state == 0) {
		return;
	}

	state->is_running = 0;
}

/*
 * Checks whether app loops should continue.
 *
 * A NULL state is treated as not running because there is no valid app state to
 * drive the loop.
 */
int psplayer_app_state_is_running(const PsplayerAppState *state) {
	if (state == 0) {
		return 0;
	}

	return state->is_running;
}

/*
 * Updates the current screen id.
 *
 * This stores intent only; a future app loop or screen manager will be
 * responsible for calling enter/exit/update/render functions.
 */
void psplayer_app_state_set_screen(PsplayerAppState *state, PsplayerScreenId screen_id) {
	if (state == 0) {
		return;
	}

	state->current_screen = screen_id;
}

/*
 * Reads the current screen id.
 *
 * A NULL state falls back to HELLO_WORLD so early demo code has a harmless
 * default instead of reading invalid memory.
 */
PsplayerScreenId psplayer_app_state_get_screen(const PsplayerAppState *state) {
	if (state == 0) {
		return PSPLAYER_SCREEN_HELLO_WORLD;
	}

	return state->current_screen;
}
