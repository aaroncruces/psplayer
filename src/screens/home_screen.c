#include "home_screen.h"

#include <pspctrl.h>

#include "lib/graphics/block_font.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"
#include "state/theme.h"

#define HOME_MENU_WIDTH 320
#define HOME_MENU_HEIGHT 190
#define HOME_MENU_MARGIN_LEFT 144
#define HOME_MENU_MARGIN_TOP 76
#define HOME_MENU_X HOME_MENU_MARGIN_LEFT
#define HOME_MENU_Y HOME_MENU_MARGIN_TOP

/*
 * Reads home-screen input.
 *
 * CROSS navigates to the placeholder file browser screen. START exits so the
 * app remains easy to stop during early development.
 */
int home_screen_update(void) {
	SceCtrlData pad;

	/* Read one controller sample for this frame. */
	sceCtrlReadBufferPositive(&pad, 1);

	/* CROSS moves forward to the next placeholder screen. */
	if (pad.Buttons & PSP_CTRL_CROSS) {
		setActiveScreen(FILE_BROWSER);
	}

	/* START stops the app loop while early development is still simple. */
	if (pad.Buttons & PSP_CTRL_START) {
		return 0;
	}

	/* Keep the app loop running. */
	return 1;
}

/*
 * Draws one frame of the home screen.
 *
 * The normal path draws the background loaded from the active theme. If the
 * theme asset is missing, a simple white HOME fallback keeps the app usable.
 */
void home_screen_render(void) {
	/* Ask theme state for the already loaded home background texture. */
	const ThemeTexture *background = getHomeBackgroundTexture();
	const ThemeTexture *menuBackground = getHomeMenuBackgroundTexture();
	int drewBackground = 0;

	/* Draw the theme background when loading succeeded during startup. */
	if (background != NULL && background->pixels != NULL) {
		/* RGB565 saves memory, but must be expanded into the 8888 framebuffer. */
		if (background->format == THEME_TEXTURE_RGB565) {
			framebuffer_blit_rgb565(
				0,
				0,
				PSP_SCREEN_WIDTH,
				PSP_SCREEN_HEIGHT,
				background->stride,
				background->pixels
			);
		} else {
			/* RGBA8888 can be copied directly into the 8888 framebuffer. */
			framebuffer_blit_rgba8888(
				0,
				0,
				PSP_SCREEN_WIDTH,
				PSP_SCREEN_HEIGHT,
				background->stride,
				background->pixels
			);
		}
		drewBackground = 1;
	}

	/* If no theme background loaded, draw a plain fallback screen. */
	if (!drewBackground) {
		framebuffer_clear(framebuffer_rgb(255, 255, 255));
		block_font_draw_centered_word("HOME", framebuffer_rgb(0, 0, 0));
	}

	/* Draw the optional themed menu panel over whichever background is visible. */
	if (menuBackground != NULL && menuBackground->pixels != NULL) {
		if (menuBackground->format == THEME_TEXTURE_RGBA4444) {
			framebuffer_blit_rgba4444_alpha(
				HOME_MENU_X,
				HOME_MENU_Y,
				HOME_MENU_WIDTH,
				HOME_MENU_HEIGHT,
				menuBackground->stride,
				menuBackground->pixels
			);
		}
	}
}
