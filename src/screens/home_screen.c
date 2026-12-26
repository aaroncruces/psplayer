/**
 * @file
 * @brief Draw the fallback launch screen and a summary of the active song.
 *
 * The theme owns the textures and the player owns the filename. This
 * renderer borrows both until the main loop swaps buffers.
 */
#include "home_screen.h"

#include "audio/mp3_player.h"
#include <stdio.h>

#include "lib/graphics/block_font.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"
#include "state/theme.h"

/* Visible panel origin in LCD pixels. */
#define HOME_MENU_X 144
#define HOME_MENU_Y 76

/**
 * @brief Draw the cached background or the block-letter HOME fallback, then
 *        layer the menu and playback controls over it.
 */
void home_screen_render(void) {
	/* Ask theme state for the already loaded home background texture. */
	const TextureRegion *background = getHomeBackgroundTexture();
	const TextureRegion *menu_background = getHomeMenuBackgroundTexture();

	/* The two theme slots have fixed file formats. Expand the 16-bit
	 * background into the display buffer or draw HOME when it is absent. */
	if (background) {
		framebuffer_draw_region(0, 0, background);
	} else {
		framebuffer_clear(framebuffer_rgb(255, 255, 255));
		block_font_draw_home(framebuffer_rgb(0, 0, 0));
	}

	/* A missing panel simply leaves the background visible. Its source
	 * rectangle comes from the theme, its LCD position from this screen. */
	framebuffer_draw_region(HOME_MENU_X, HOME_MENU_Y, menu_background);

	/* The current theme panel stays visible behind the listening controls. */
	framebuffer_fill_rect(157, 89, 294, 162, 0xfff9f8f7);
	framebuffer_text(172, 105, "PSPlayer", 0xff443327);
	framebuffer_fill_rect(158, 128, 292, 29, 0xffd87316);
	framebuffer_text(172, 139, "X  Browse music", 0xffffffff);
	/* Use one state snapshot for both status and hints. Idle hides the
	 * filename even when Stop has preserved a queue selection. */
	PlaybackState status = app_state.playback;
	if (status == PLAYBACK_IDLE) {
		framebuffer_text(172, 178, "No track selected", 0xff69594c);
	} else {
		/* Choose the first matching label. After the idle check, the
		 * remaining unmatched state is a playback error. */
		framebuffer_text(172, 175, status == PLAYBACK_PAUSED ? "Paused" :
			status == PLAYBACK_PLAYING ? "Playing" :
			status == PLAYBACK_FINISHED ? "Finished" :
			status == PLAYBACK_LOADING ? "Opening..." : "Cannot play track", 0xff443327);
		/* Keep 37 filename bytes plus the terminating zero. The saved full
		 * path remains available for replay. */
		char title[38];
		snprintf(title, sizeof(title), "%.37s", mp3_name());
		framebuffer_text(172, 191, title, 0xff69594c);
	}
	/* Only non-idle states offer skipping. The final hint follows the same
	 * snapshot as the status above. */
	if (status != PLAYBACK_IDLE) framebuffer_text(172, 211, "Left / Right  Previous / Next", 0xff69594c);
	framebuffer_text(172, 227, status == PLAYBACK_IDLE ? "START  Exit" : "Square  Pause/resume   Triangle  Stop", 0xff69594c);
}
