/**
 * @file home_screen.c
 * @brief Draw the first screen when there is no demo song.
 *
 * The listener can enter Files from here and can come back while music
 * continues. Main handles the buttons. This file reads the playback state
 * and draws the hints that make sense for it.
 *
 * The theme owns the background and the optional picture behind the menu.
 * We borrow them for this frame. If neither loaded, the same menu and
 * buttons work on a plain white screen. All the text uses the same sheet
 * of letters as Files and Now Playing.
 */
#include "home_screen.h"

#include "audio/mp3_player.h"
#include <stdio.h>

#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"
#include "state/theme.h"

/* Visible panel origin in LCD pixels. */
#define HOME_MENU_X 144
#define HOME_MENU_Y 76

/**
 * @brief Draw the two parts of a theme picture as one uninterrupted image.
 *
 * The panel starts at LCD row 76. Its top page fills rows 76 through 203.
 * The second starts at 204 and contributes only 62 rows, ending at 265.
 * Each part reads from row zero of its own page. The graphics chip reads
 * the original colors directly, so there is no temporary picture to join.
 *
 * @param x First LCD column of both parts.
 * @param y First LCD row of the top part.
 * @param image Borrowed theme picture, valid until this frame is complete.
 */
static void draw_home_image(int x, int y, const ThemeImage *image) {
	/* The two small rectangles live only while we submit the drawing
	 * commands. Their pages belong to the theme and outlive the frame. */
	int split = image->top.height;
	TextureRegion top = {&image->top, 0, 0, image->width, split};
	TextureRegion bottom = {&image->bottom, 0, 0, image->width, image->height - split};

	/* The last row of the top part is y + split - 1. Starting the next
	 * part one row later prevents a gap or double blending at the seam. */
	framebuffer_draw_region(x, y, &top);
	framebuffer_draw_region(x, y + split, &bottom);
}

/**
 * @brief Put the Home pictures and text on screen in the order they should
 *        overlap.
 *
 * Imagine laying a sheet of paper over another. A background drawn last
 * would hide the menu, so we start with the background, add the panel, then
 * draw controls and labels. We check playback once so the hints and filename
 * describe the same moment.
 */
void home_screen_render(void) {
	/* These pointers remain valid until the theme is freed. A panel can
	 * only come from the same folder as a successfully loaded background. */
	const ThemeImage *background = getHomeBackgroundTexture();

	/* A complete background replaces every pixel from the old screen. */
	if (background) {
		draw_home_image(0, 0, background);
		const ThemeImage *panel = getHomeMenuBackgroundTexture();
		/* Some themes supply only a background. The menu below works
		 * with or without the translucent decoration behind it. */
		if (panel) draw_home_image(HOME_MENU_X, HOME_MENU_Y, panel);
	} else {
		/* Coming back from Files without a theme, the old rows would still
		 * show around the menu. White replaces every pixel in one clear. */
		framebuffer_clear(0xffffffff);
	}

	/* The opaque menu starts at (157, 89) and covers 294 by 162 pixels.
	 * The theme can show around its edges. The blue row marks Cross as
	 * the way to browse, even when we have no pictures. */
	framebuffer_fill_rect(157, 89, 294, 162, 0xfff9f8f7);
	framebuffer_text(172, 105, "PSPlayer", 0xff443327);
	framebuffer_fill_rect(158, 128, 292, 29, 0xffd87316);
	framebuffer_text(172, 139, "X  Browse music", 0xffffffff);
	/* Use the same playback reading for the label and the hints. Idle hides the
	 * filename even when Stop has preserved a queue selection. */
	PlaybackState status = app_state.playback;
	/* After Stop the queue remembers the song for replay, but Home hides its
	 * name. Show the same idle message we use at startup. */
	if (status == PLAYBACK_IDLE) {
		framebuffer_text(172, 178, "No track selected", 0xff69594c);
	} else {
		/* Read the nested question marks from top to bottom. The first matching
		 * state chooses the text. If none matches, we have already ruled out
		 * Idle and the remaining possibility is a playback error. */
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
