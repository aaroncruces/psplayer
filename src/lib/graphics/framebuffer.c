#include "framebuffer.h"

#include <pspdisplay.h>

#define PSP_VRAM_FRAMEBUFFER ((unsigned int *)0x44000000)

/*
 * Returns the app framebuffer stored in PSP VRAM.
 *
 * The 0x44000000 address is the uncached VRAM mapping commonly used for direct
 * framebuffer drawing on PSP. Drawing here makes the pixels visible to the LCD
 * after sceDisplaySetFrameBuf() points the display at the same address.
 */
static unsigned int *framebuffer_pixels(void) {
	return PSP_VRAM_FRAMEBUFFER;
}

/*
 * Packs RGB channels into the 32-bit color format used by this framebuffer.
 *
 * The PSP display receives these values as PSP_DISPLAY_PIXEL_FORMAT_8888.
 */
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue) {
	return 0xFF000000u | ((unsigned int)blue << 16) | ((unsigned int)green << 8) | (unsigned int)red;
}

/*
 * Connects the app-owned framebuffer to the PSP LCD display.
 *
 * The buffer width is 512 because the PSP display API requires a power-of-two
 * stride even though only 480 pixels are visible.
 */
void framebuffer_init(void) {
	/* Configure the LCD for the visible PSP resolution. */
	sceDisplaySetMode(PSP_DISPLAY_MODE_LCD, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT);

	/* Point the display at our 512-wide 8888 framebuffer in VRAM. */
	sceDisplaySetFrameBuf(
		framebuffer_pixels(),
		PSP_FRAMEBUFFER_WIDTH,
		PSP_DISPLAY_PIXEL_FORMAT_8888,
		PSP_DISPLAY_SETBUF_IMMEDIATE
	);
}

/*
 * Fills the visible display area with one color.
 *
 * Each row advances by PSP_FRAMEBUFFER_WIDTH so the hidden stride area is left
 * untouched.
 */
void framebuffer_clear(unsigned int color) {
	unsigned int *pixels = framebuffer_pixels();

	/* Fill only the visible columns on each 512-wide framebuffer row. */
	for (int y = 0; y < PSP_SCREEN_HEIGHT; y++) {
		unsigned int *row = pixels + (y * PSP_FRAMEBUFFER_WIDTH);
		for (int x = 0; x < PSP_SCREEN_WIDTH; x++) {
			row[x] = color;
		}
	}
}

/*
 * Draws a clipped solid rectangle into the visible display area.
 *
 * The clipping makes this helper safe for later UI widgets that may animate or
 * partially leave the screen.
 */
void framebuffer_fill_rect(int x, int y, int width, int height, unsigned int color) {
	unsigned int *pixels = framebuffer_pixels();

	/* Empty rectangles do not change the framebuffer. */
	if (width <= 0 || height <= 0) {
		return;
	}

	/* Convert position plus size into inclusive/exclusive clip bounds. */
	int x0 = x;
	int y0 = y;
	int x1 = x + width;
	int y1 = y + height;

	/* Clip the rectangle to the visible PSP screen. */
	if (x0 < 0) {
		x0 = 0;
	}
	if (y0 < 0) {
		y0 = 0;
	}
	if (x1 > PSP_SCREEN_WIDTH) {
		x1 = PSP_SCREEN_WIDTH;
	}
	if (y1 > PSP_SCREEN_HEIGHT) {
		y1 = PSP_SCREEN_HEIGHT;
	}

	/* If clipping removed the rectangle, there is nothing to draw. */
	if (x0 >= x1 || y0 >= y1) {
		return;
	}

	/* Fill each visible row of the clipped rectangle. */
	for (int draw_y = y0; draw_y < y1; draw_y++) {
		unsigned int *row = pixels + (draw_y * PSP_FRAMEBUFFER_WIDTH);
		for (int draw_x = x0; draw_x < x1; draw_x++) {
			row[draw_x] = color;
		}
	}
}

/*
 * Copies RGBA8888 image data into the framebuffer.
 *
 * The copy is byte-based so raw RGBA theme textures can be copied without
 * repacking. Rows are clipped to the PSP visible area and can be sourced from a
 * wider power-of-two texture.
 */
void framebuffer_blit_rgba8888(
	int x,
	int y,
	int width,
	int height,
	int source_stride,
	const unsigned char *source_pixels
) {
	unsigned char *pixels = (unsigned char *)framebuffer_pixels();

	/* Reject invalid source data or empty copy regions. */
	if (source_pixels == 0 || width <= 0 || height <= 0 || source_stride <= 0) {
		return;
	}

	/* Track both destination clipping and source offset caused by clipping. */
	int x0 = x;
	int y0 = y;
	int source_x0 = 0;
	int source_y0 = 0;
	int copy_width = width;
	int copy_height = height;

	/* Clip negative destination positions by skipping source pixels. */
	if (x0 < 0) {
		source_x0 = -x0;
		copy_width += x0;
		x0 = 0;
	}
	if (y0 < 0) {
		source_y0 = -y0;
		copy_height += y0;
		y0 = 0;
	}

	/* Clip copies that extend beyond the visible screen. */
	if (x0 + copy_width > PSP_SCREEN_WIDTH) {
		copy_width = PSP_SCREEN_WIDTH - x0;
	}
	if (y0 + copy_height > PSP_SCREEN_HEIGHT) {
		copy_height = PSP_SCREEN_HEIGHT - y0;
	}

	/* Stop when clipping leaves no pixels to copy. */
	if (copy_width <= 0 || copy_height <= 0) {
		return;
	}

	/* Copy one clipped row at a time using byte offsets for RGBA8888 data. */
	for (int row = 0; row < copy_height; row++) {
		unsigned char *dest = pixels + (((y0 + row) * PSP_FRAMEBUFFER_WIDTH + x0) * 4);
		const unsigned char *src = source_pixels + (((source_y0 + row) * source_stride + source_x0) * 4);
		for (int byte = 0; byte < copy_width * 4; byte++) {
			dest[byte] = src[byte];
		}
	}
}

/*
 * Expands a 5-bit color channel to the 8-bit range.
 */
static unsigned char expand5To8(unsigned int value) {
	return (unsigned char)((value << 3) | (value >> 2));
}

/*
 * Expands a 6-bit color channel to the 8-bit range.
 */
static unsigned char expand6To8(unsigned int value) {
	return (unsigned char)((value << 2) | (value >> 4));
}

/*
 * Copies RGB565 image data into the 32-bit framebuffer.
 *
 * The raw generator stores red in the low 5 bits, green in the middle 6 bits,
 * and blue in the high 5 bits. Each pixel is converted to framebuffer 8888
 * while copying.
 */
void framebuffer_blit_rgb565(
	int x,
	int y,
	int width,
	int height,
	int source_stride,
	const unsigned char *source_pixels
) {
	unsigned int *pixels = framebuffer_pixels();

	/* Reject invalid source data or empty copy regions. */
	if (source_pixels == 0 || width <= 0 || height <= 0 || source_stride <= 0) {
		return;
	}

	/* Track both destination clipping and source offset caused by clipping. */
	int x0 = x;
	int y0 = y;
	int source_x0 = 0;
	int source_y0 = 0;
	int copy_width = width;
	int copy_height = height;

	/* Clip negative destination positions by skipping source pixels. */
	if (x0 < 0) {
		source_x0 = -x0;
		copy_width += x0;
		x0 = 0;
	}
	if (y0 < 0) {
		source_y0 = -y0;
		copy_height += y0;
		y0 = 0;
	}

	/* Clip copies that extend beyond the visible screen. */
	if (x0 + copy_width > PSP_SCREEN_WIDTH) {
		copy_width = PSP_SCREEN_WIDTH - x0;
	}
	if (y0 + copy_height > PSP_SCREEN_HEIGHT) {
		copy_height = PSP_SCREEN_HEIGHT - y0;
	}

	/* Stop when clipping leaves no pixels to copy. */
	if (copy_width <= 0 || copy_height <= 0) {
		return;
	}

	/* Convert each RGB565 row into framebuffer 8888 pixels while copying. */
	for (int row = 0; row < copy_height; row++) {
		unsigned int *dest = pixels + ((y0 + row) * PSP_FRAMEBUFFER_WIDTH + x0);
		const unsigned char *src = source_pixels + (((source_y0 + row) * source_stride + source_x0) * 2);

		for (int column = 0; column < copy_width; column++) {
			/* Decode one little-endian RGB565 source pixel. */
			unsigned int packed = (unsigned int)src[column * 2] | ((unsigned int)src[column * 2 + 1] << 8);
			unsigned char red = expand5To8(packed & 0x1Fu);
			unsigned char green = expand6To8((packed >> 5) & 0x3Fu);
			unsigned char blue = expand5To8((packed >> 11) & 0x1Fu);

			/* Store the expanded color in the app's 8888 framebuffer. */
			dest[column] = framebuffer_rgb(red, green, blue);
		}
	}
}
