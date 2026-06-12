#include "framebuffer.h"

#include <pspdisplay.h>

#define PSP_VRAM_FRAMEBUFFER_0 ((unsigned int *)0x44000000)
#define PSP_VRAM_FRAMEBUFFER_1 ((unsigned int *)0x44088000)

static unsigned int *drawFramebuffer = PSP_VRAM_FRAMEBUFFER_0;
static unsigned int *displayFramebuffer = PSP_VRAM_FRAMEBUFFER_1;

/*
 * Returns the app framebuffer currently used for drawing.
 *
 * The 0x44000000 address is the uncached VRAM mapping commonly used for direct
 * framebuffer drawing on PSP. Double buffering lets drawing happen away from
 * the framebuffer currently scanned by the LCD.
 */
static unsigned int *framebuffer_pixels(void) {
	return drawFramebuffer;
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
 * Fills one full framebuffer, including hidden stride columns.
 */
static void framebuffer_clear_full_buffer(unsigned int *pixels, unsigned int color) {
	/* Clear every stride pixel so a freshly displayed buffer has no junk edges. */
	for (int y = 0; y < PSP_SCREEN_HEIGHT; y++) {
		unsigned int *row = pixels + (y * PSP_FRAMEBUFFER_WIDTH);
		for (int x = 0; x < PSP_FRAMEBUFFER_WIDTH; x++) {
			row[x] = color;
		}
	}
}

/*
 * Connects the app-owned framebuffer to the PSP LCD display.
 *
 * The buffer width is 512 because the PSP display API requires a power-of-two
 * stride even though only 480 pixels are visible.
 */
void framebuffer_init(void) {
	/* Start from known draw/display buffers in VRAM. */
	drawFramebuffer = PSP_VRAM_FRAMEBUFFER_0;
	displayFramebuffer = PSP_VRAM_FRAMEBUFFER_1;

	/* Clear both buffers before either one is shown or drawn into. */
	framebuffer_clear_full_buffer(drawFramebuffer, framebuffer_rgb(0, 0, 0));
	framebuffer_clear_full_buffer(displayFramebuffer, framebuffer_rgb(0, 0, 0));

	/* Configure the LCD for the visible PSP resolution. */
	sceDisplaySetMode(PSP_DISPLAY_MODE_LCD, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT);

	/* Point the display at the front buffer while rendering uses the back buffer. */
	sceDisplaySetFrameBuf(
		displayFramebuffer,
		PSP_FRAMEBUFFER_WIDTH,
		PSP_DISPLAY_PIXEL_FORMAT_8888,
		PSP_DISPLAY_SETBUF_IMMEDIATE
	);
}

/*
 * Swaps the drawn back buffer onto the PSP display.
 */
void framebuffer_swap_buffers(void) {
	unsigned int *nextDrawFramebuffer;

	/* Wait until vblank before changing which framebuffer the LCD scans. */
	sceDisplayWaitVblankStart();

	/* Show the completed draw buffer. */
	sceDisplaySetFrameBuf(
		drawFramebuffer,
		PSP_FRAMEBUFFER_WIDTH,
		PSP_DISPLAY_PIXEL_FORMAT_8888,
		PSP_DISPLAY_SETBUF_NEXTFRAME
	);

	/* Reuse the old display buffer as the next draw target. */
	nextDrawFramebuffer = displayFramebuffer;
	displayFramebuffer = drawFramebuffer;
	drawFramebuffer = nextDrawFramebuffer;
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
 * Expands a 4-bit color or alpha channel to the 8-bit range.
 */
static unsigned char expand4To8(unsigned int value) {
	return (unsigned char)((value << 4) | value);
}

/*
 * Expands a 6-bit color channel to the 8-bit range.
 */
static unsigned char expand6To8(unsigned int value) {
	return (unsigned char)((value << 2) | (value >> 4));
}

/*
 * Blends one color channel using an 8-bit source alpha.
 */
static unsigned char blendChannel(unsigned char source, unsigned char dest, unsigned char alpha) {
	return (unsigned char)(((int)source * alpha + (int)dest * (255 - alpha)) / 255);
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

/*
 * Alpha-blends RGBA4444 image data into the 32-bit framebuffer.
 *
 * The raw generator stores red in the low 4 bits, then green, blue, and alpha.
 * Alpha is expanded to 8 bits and blended against the current framebuffer pixel.
 */
void framebuffer_blit_rgba4444_alpha(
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

	/* Blend each RGBA4444 row into the framebuffer. */
	for (int row = 0; row < copy_height; row++) {
		unsigned int *dest = pixels + ((y0 + row) * PSP_FRAMEBUFFER_WIDTH + x0);
		const unsigned char *src = source_pixels + (((source_y0 + row) * source_stride + source_x0) * 2);

		for (int column = 0; column < copy_width; column++) {
			/* Decode one little-endian RGBA4444 source pixel. */
			unsigned int packed = (unsigned int)src[column * 2] | ((unsigned int)src[column * 2 + 1] << 8);
			unsigned char red = expand4To8(packed & 0x0Fu);
			unsigned char green = expand4To8((packed >> 4) & 0x0Fu);
			unsigned char blue = expand4To8((packed >> 8) & 0x0Fu);
			unsigned char alpha = expand4To8((packed >> 12) & 0x0Fu);

			if (alpha == 0) {
				continue;
			}

			if (alpha == 255) {
				dest[column] = framebuffer_rgb(red, green, blue);
				continue;
			}

			/* Blend against the framebuffer pixel already behind this UI element. */
			unsigned int destPixel = dest[column];
			unsigned char destRed = (unsigned char)(destPixel & 0xFFu);
			unsigned char destGreen = (unsigned char)((destPixel >> 8) & 0xFFu);
			unsigned char destBlue = (unsigned char)((destPixel >> 16) & 0xFFu);

			dest[column] = framebuffer_rgb(
				blendChannel(red, destRed, alpha),
				blendChannel(green, destGreen, alpha),
				blendChannel(blue, destBlue, alpha)
			);
		}
	}
}
