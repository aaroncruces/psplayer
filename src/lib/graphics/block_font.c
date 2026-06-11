#include "block_font.h"

#include "framebuffer.h"

#define BLOCK_FONT_LETTER_WIDTH 54
#define BLOCK_FONT_LETTER_HEIGHT 76
#define BLOCK_FONT_STROKE 10
#define BLOCK_FONT_GAP 12

/*
 * Draws a large block-letter E.
 *
 * The three horizontal bars and one vertical bar make a simple readable E.
 */
static void draw_block_e(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x, y, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + (BLOCK_FONT_LETTER_HEIGHT / 2) - (BLOCK_FONT_STROKE / 2), BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + BLOCK_FONT_LETTER_HEIGHT - BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
}

/*
 * Draws a large block-letter F.
 *
 * This is the E shape without the bottom horizontal bar.
 */
static void draw_block_f(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x, y, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + (BLOCK_FONT_LETTER_HEIGHT / 2) - (BLOCK_FONT_STROKE / 2), BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
}

/*
 * Draws a large block-letter H.
 *
 * The letter is built from two vertical bars and one center crossbar.
 */
static void draw_block_h(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x, y + (BLOCK_FONT_LETTER_HEIGHT / 2) - (BLOCK_FONT_STROKE / 2), BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
}

/*
 * Draws a large block-letter I.
 *
 * The top and bottom bars make the narrow center stroke read as a letter.
 */
static void draw_block_i(int x, int y, unsigned int color) {
	/* Center the vertical stroke between the full-width top and bottom bars. */
	int center_x = x + (BLOCK_FONT_LETTER_WIDTH / 2) - (BLOCK_FONT_STROKE / 2);

	framebuffer_fill_rect(x, y, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(center_x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x, y + BLOCK_FONT_LETTER_HEIGHT - BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
}

/*
 * Draws a large block-letter L.
 *
 * The shape uses one vertical bar and one bottom horizontal bar.
 */
static void draw_block_l(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x, y + BLOCK_FONT_LETTER_HEIGHT - BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
}

/*
 * Draws a large block-letter M.
 *
 * The diagonal middle strokes are approximated with stepped rectangles, which
 * keeps the renderer simple while still reading clearly as an M.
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

/*
 * Draws a large block-letter O.
 *
 * The center stays empty because only the four outer strokes are filled.
 */
static void draw_block_o(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + BLOCK_FONT_LETTER_HEIGHT - BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
}

/*
 * Draws one supported block-font character.
 *
 * Unsupported characters are skipped, which lets callers pass simple words
 * without crashing while this temporary font is still tiny.
 */
static void draw_block_char(char letter, int x, int y, unsigned int color) {
	/* Dispatch only the letters currently needed by placeholder screens. */
	switch (letter) {
		case 'E':
			draw_block_e(x, y, color);
			break;
		case 'F':
			draw_block_f(x, y, color);
			break;
		case 'H':
			draw_block_h(x, y, color);
			break;
		case 'I':
			draw_block_i(x, y, color);
			break;
		case 'L':
			draw_block_l(x, y, color);
			break;
		case 'M':
			draw_block_m(x, y, color);
			break;
		case 'O':
			draw_block_o(x, y, color);
			break;
		default:
			break;
	}
}

/*
 * Counts characters until the null terminator.
 *
 * This avoids pulling in string helpers for one tiny measurement.
 */
static int block_word_length(const char *word) {
	int length = 0;

	/* A missing word has no drawable characters. */
	if (word == 0) {
		return 0;
	}

	/* Count bytes until the C string terminator. */
	while (word[length] != '\0') {
		length++;
	}

	return length;
}

/*
 * Draws a supported word centered on the PSP screen.
 *
 * The helper currently expects uppercase letters supported by draw_block_char().
 */
void block_font_draw_centered_word(const char *word, unsigned int color) {
	/* Measure first so the word can be centered as one unit. */
	int length = block_word_length(word);
	if (length <= 0) {
		return;
	}

	/* Convert character count into a pixel width including gaps between letters. */
	int total_width = (BLOCK_FONT_LETTER_WIDTH * length) + (BLOCK_FONT_GAP * (length - 1));
	int x = (PSP_SCREEN_WIDTH - total_width) / 2;
	int y = (PSP_SCREEN_HEIGHT - BLOCK_FONT_LETTER_HEIGHT) / 2;

	/* Draw each character at its fixed-width slot. */
	for (int index = 0; index < length; index++) {
		draw_block_char(word[index], x + (index * (BLOCK_FONT_LETTER_WIDTH + BLOCK_FONT_GAP)), y, color);
	}
}
