#include "app_state.h"

/*
 * Initializes state with a known first screen.
 *
 * A NULL check keeps early callers from crashing if setup code is rearranged
 * while the app structure is still evolving.
 */
void psplayer_app_state_init(PsplayerAppState *state, PsplayerScreenId initial_screen) {
	if (state == 0) {
		return;
	}

	state->current_screen = initial_screen;
}

/*
 * Updates the current screen id.
 *
 * This stores intent only; the app loop decides how to react to the new screen.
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
