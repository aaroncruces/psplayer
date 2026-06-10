#include <pspkernel.h>

#include "lib/graphics/framebuffer.h"
#include "lib/init_subsystems/init_framebuffer.h"
#include "lib/init_subsystems/init_sampling_analog.h"
#include "lib/init_subsystems/psp_callbacks.h"
#include "screens/file_browser_screen.h"
#include "screens/home_screen.h"
#include "state/app_state.h"

PSP_MODULE_INFO("psplayer", 0, 1, 0);

/*
 * Updates whichever screen is currently active.
 *
 * Keeping this dispatch in main makes screen ownership explicit while the app
 * structure is still small.
 */
static int update_current_screen(PsplayerAppState *app_state) {
	switch (psplayer_app_state_get_screen(app_state)) {
		case PSPLAYER_SCREEN_HOME:
			return home_screen_update(app_state);
		case PSPLAYER_SCREEN_FILE_BROWSER:
			return file_browser_screen_update(app_state);
		default:
			psplayer_app_state_set_screen(app_state, PSPLAYER_SCREEN_HOME);
			return 1;
	}
}

/*
 * Renders whichever screen is currently active.
 *
 * The render dispatch mirrors update_current_screen() so main owns the current
 * screen decision in one place.
 */
static void render_current_screen(const PsplayerAppState *app_state) {
	switch (psplayer_app_state_get_screen(app_state)) {
		case PSPLAYER_SCREEN_HOME:
			home_screen_render();
			break;
		case PSPLAYER_SCREEN_FILE_BROWSER:
			file_browser_screen_render();
			break;
		default:
			home_screen_render();
			break;
	}
}

/*
 * Starts the app and owns the main loop.
 *
 * Global PSP subsystems are initialized once, then main updates/renders the
 * active screen until shared app state says to stop.
 */
int main() { //In C++ `auto main() -> int` is also valid.
	PsplayerAppState app_state;
	int is_running = 1;

	psp_setup_callbacks();
	init_sampling_analog();
	init_framebuffer();

	psplayer_app_state_init(&app_state, PSPLAYER_SCREEN_HOME);
	while (is_running) {
		is_running = update_current_screen(&app_state);
		render_current_screen(&app_state);
		framebuffer_wait_vblank();
	}

	sceKernelExitGame();
	return 0;
}
