#include "home_screen.h"

#include <pspctrl.h>

#include "lib/graphics/block_font.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"
#include "state/theme.h"

/*
 * Reads home-screen input.
 *
 * CROSS navigates to the placeholder file browser screen. START exits so the
 * app remains easy to stop during early development.
 */
int home_screen_update(void) {
	SceCtrlData pad;

	sceCtrlReadBufferPositive(&pad, 1);
	if (pad.Buttons & PSP_CTRL_CROSS) {
		setActiveScreen(FILE_BROWSER);
	}
	if (pad.Buttons & PSP_CTRL_START) {
		return 0;
	}

	return 1;
}

/*
 * Draws one frame of the home screen.
 *
 * The normal path draws the background loaded from the active theme. If the
 * theme asset is missing, a simple white HOME fallback keeps the app usable.
 */
void home_screen_render(void) {
	const ThemeTexture *background = getHomeBackgroundTexture();

	if (background != NULL && background->pixels != NULL) {
		framebuffer_blit_rgba8888(
			0,
			0,
			PSP_SCREEN_WIDTH,
			PSP_SCREEN_HEIGHT,
			background->stride,
			background->pixels
		);
		return;
	}

	framebuffer_clear(framebuffer_rgb(255, 255, 255));
	block_font_draw_centered_word("HOME", framebuffer_rgb(0, 0, 0));
}
