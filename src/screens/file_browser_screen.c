#include "file_browser_screen.h"

#include <pspctrl.h>

#include "lib/graphics/block_font.h"
#include "lib/graphics/framebuffer.h"

/*
 * Handles placeholder file-browser input.
 *
 * CIRCLE goes back to HOME. START exits so there is still a simple way to stop
 * the app while navigation is being developed.
 */
int file_browser_screen_update(PsplayerAppState *app_state) {
	SceCtrlData pad;

	sceCtrlReadBufferPositive(&pad, 1);
	if (pad.Buttons & PSP_CTRL_CIRCLE) {
		psplayer_app_state_set_screen(app_state, PSPLAYER_SCREEN_HOME);
	}
	if (pad.Buttons & PSP_CTRL_START) {
		return 0;
	}

	return 1;
}

/*
 * Draws the placeholder FILE screen.
 *
 * This intentionally matches the HOME visual style so screen switching is easy
 * to verify before the real file list exists.
 */
void file_browser_screen_render(void) {
	framebuffer_clear(framebuffer_rgb(255, 255, 255));
	block_font_draw_centered_word("FILE", framebuffer_rgb(0, 0, 0));
}
