#include "home_screen.h"

#include <pspctrl.h>

#include "lib/graphics/block_font.h"
#include "lib/graphics/framebuffer.h"

/*
 * Reads home-screen input.
 *
 * CROSS navigates to the placeholder file browser screen. START exits so the
 * app remains easy to stop during early development.
 */
int home_screen_update(PsplayerAppState *app_state) {
	SceCtrlData pad;

	sceCtrlReadBufferPositive(&pad, 1);
	if (pad.Buttons & PSP_CTRL_CROSS) {
		psplayer_app_state_set_screen(app_state, PSPLAYER_SCREEN_FILE_BROWSER);
	}
	if (pad.Buttons & PSP_CTRL_START) {
		return 0;
	}

	return 1;
}

/*
 * Draws one frame of the home screen.
 */
void home_screen_render(void) {
	framebuffer_clear(framebuffer_rgb(255, 255, 255));
	block_font_draw_centered_word("HOME", framebuffer_rgb(0, 0, 0));
}
