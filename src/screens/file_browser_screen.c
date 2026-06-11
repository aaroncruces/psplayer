#include "file_browser_screen.h"

#include <pspctrl.h>

#include "lib/graphics/block_font.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"

/*
 * Handles placeholder file-browser input.
 *
 * CIRCLE goes back to HOME. START exits so there is still a simple way to stop
 * the app while navigation is being developed.
 */
int file_browser_screen_update(void) {
	SceCtrlData pad;

	/* Read one controller sample for this frame. */
	sceCtrlReadBufferPositive(&pad, 1);

	/* CIRCLE returns to HOME using the simple active-screen state. */
	if (pad.Buttons & PSP_CTRL_CIRCLE) {
		setActiveScreen(HOME);
	}

	/* START stops the app loop while this screen is still a placeholder. */
	if (pad.Buttons & PSP_CTRL_START) {
		return 0;
	}

	/* Keep the app loop running. */
	return 1;
}

/*
 * Draws the placeholder FILE screen.
 *
 * This intentionally matches the HOME visual style so screen switching is easy
 * to verify before the real file list exists.
 */
void file_browser_screen_render(void) {
	/* Clear to the same plain style used by the early HOME fallback. */
	framebuffer_clear(framebuffer_rgb(255, 255, 255));

	/* Draw placeholder text until the real file browser UI exists. */
	block_font_draw_centered_word("FILE", framebuffer_rgb(0, 0, 0));
}
