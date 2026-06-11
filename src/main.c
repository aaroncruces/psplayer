#include <pspkernel.h>
#include <pspdisplay.h>

#include "lib/graphics/framebuffer.h"
#include "lib/init_subsystems/init_sampling_analog.h"
#include "lib/init_subsystems/init_store.h"
#include "lib/init_subsystems/psp_callbacks.h"
#include "screens/file_browser_screen.h"
#include "screens/home_screen.h"
#include "state/app_state.h"
#include "state/settings.h"
#include "state/theme.h"

PSP_MODULE_INFO("psplayer", 0, 1, 0);

/*
 * Updates whichever screen is currently active.
 *
 * Keeping this dispatch in main makes screen ownership explicit while the app
 * structure is still small.
 */
static int update_current_screen(void) {
	/* Dispatch update work to whichever screen state currently selects. */
	switch (getActiveScreen()) {
		case HOME:
			return home_screen_update();
		case FILE_BROWSER:
			return file_browser_screen_update();
		default:
			/* Recover from unknown screen values by returning to HOME. */
			setActiveScreen(HOME);
			return 1;
	}
}

/*
 * Renders whichever screen is currently active.
 *
 * The render dispatch mirrors update_current_screen() so main owns the current
 * screen decision in one place.
 */
static void render_current_screen(void) {
	/* Dispatch render work to match the same active-screen state. */
	switch (getActiveScreen()) {
		case HOME:
			home_screen_render();
			break;
		case FILE_BROWSER:
			file_browser_screen_render();
			break;
		default:
			/* Draw HOME as a visual fallback if state somehow becomes invalid. */
			home_screen_render();
			break;
	}
}

/*
 * Starts the app and owns the main loop.
 *
 * Global PSP subsystems are initialized once, then main updates/renders the
 * active screen until a screen update asks the loop to stop.
 */
int main() { //In C++ `auto main() -> int` is also valid.
	int is_running = 1;

	/* Initialize PSP/platform services before app state starts using them. */
	psp_setup_callbacks();
	init_sampling_analog();
	framebuffer_init();
	init_store();
	initSettingsState();
	initThemeState();

	/* Start on the home screen, then run the update/render loop. */
	initActiveScreen(HOME);
	while (is_running) {
		is_running = update_current_screen();
		render_current_screen();
		sceDisplayWaitVblankStart();
	}

	/* Release app-owned state before returning to the PSP shell. */
	freeThemeState();
	freeSettingsState();
	sceKernelExitGame();
	return 0;
}
