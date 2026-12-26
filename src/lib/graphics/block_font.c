/**
 * @file
 * @brief Draw the fallback HOME label from rectangles in the current back
 *        buffer. No font file or heap storage is needed.
 */
#include "block_font.h"

#include "framebuffer.h"

/* One fixed-size letter cell, measured in screen pixels. */
#define BLOCK_FONT_LETTER_WIDTH 54
#define BLOCK_FONT_LETTER_HEIGHT 76
/* Stroke thickness determines the rectangle width or height. The gap is
 * extra space between neighboring cells only. */
#define BLOCK_FONT_STROKE 10
#define BLOCK_FONT_GAP 12

/**
 * @brief Draw E with a left stem and three crossbars.
 * @param x Left edge in screen pixels.
 * @param y Top edge in screen pixels.
 * @param color Packed 8888 stroke color.
 */
static void draw_block_e(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x, y, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + (BLOCK_FONT_LETTER_HEIGHT / 2) - (BLOCK_FONT_STROKE / 2), BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + BLOCK_FONT_LETTER_HEIGHT - BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
}

/**
 * @brief Draw H with two uprights and a centered crossbar.
 * @param x Left edge in screen pixels.
 * @param y Top edge in screen pixels.
 * @param color Packed 8888 stroke color.
 */
static void draw_block_h(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x, y + (BLOCK_FONT_LETTER_HEIGHT / 2) - (BLOCK_FONT_STROKE / 2), BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
}

/**
 * @brief Draw M with two uprights and three stepped inner strokes.
 * @param x Left edge in screen pixels.
 * @param y Top edge in screen pixels.
 * @param color Packed 8888 stroke color.
 */
static void draw_block_m(int x, int y, unsigned int color) {
	/* Divide the middle strokes into chunky steps instead of drawing diagonals. */
	int step_height = BLOCK_FONT_LETTER_HEIGHT / 4;

	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, step_height, color);
	framebuffer_fill_rect(x + (BLOCK_FONT_LETTER_WIDTH / 2) - (BLOCK_FONT_STROKE / 2), y + step_height, BLOCK_FONT_STROKE, step_height, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - (BLOCK_FONT_STROKE * 2), y, BLOCK_FONT_STROKE, step_height, color);
}

/**
 * @brief Draw O with four strokes around an untouched center.
 * @param x Left edge in screen pixels.
 * @param y Top edge in screen pixels.
 * @param color Packed 8888 stroke color.
 */
static void draw_block_o(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + BLOCK_FONT_LETTER_HEIGHT - BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
}

/**
 * @brief Center the four fallback letters when Home has no background.
 * @param color Packed 8888 stroke color.
 */
void block_font_draw_home(unsigned int color) {
	/* Four letters have three gaps. A step spans one cell and the
	 * following gap. The final E ends at the edge of the fourth cell. */
	int step = BLOCK_FONT_LETTER_WIDTH + BLOCK_FONT_GAP;
	int width = 3 * step + BLOCK_FONT_LETTER_WIDTH;
	int x = (PSP_SCREEN_WIDTH - width) / 2;
	int y = (PSP_SCREEN_HEIGHT - BLOCK_FONT_LETTER_HEIGHT) / 2;

	/* Only HOME uses this fallback. No string scan or glyph lookup is needed. */
	draw_block_h(x, y, color);
	draw_block_o(x + step, y, color);
	draw_block_m(x + 2 * step, y, color);
	draw_block_e(x + 3 * step, y, color);
}
