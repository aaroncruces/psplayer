#pragma once

#define PSP_SCREEN_WIDTH 480
#define PSP_SCREEN_HEIGHT 272
#define PSP_FRAMEBUFFER_WIDTH 512

/*
 * Packs 8-bit red, green, and blue channels into a 32-bit PSP framebuffer color.
 *
 * The simple framebuffer renderer uses PSP_DISPLAY_PIXEL_FORMAT_8888. Alpha is
 * stored as fully opaque so the same color values are easy to read in code.
 */
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue);

/*
 * Initializes the PSP display to use the app-owned 32-bit framebuffer.
 *
 * Call this before any framebuffer drawing functions. It sets LCD mode and
 * points the display hardware at the internal framebuffer memory.
 */
void framebuffer_init(void);

/*
 * Fills the whole visible screen with one color.
 *
 * This only affects the 480x272 visible area, not the extra stride pixels in
 * the 512-wide framebuffer.
 */
void framebuffer_clear(unsigned int color);

/*
 * Draws a filled rectangle clipped to the visible PSP screen.
 *
 * Negative positions and rectangles that extend past the screen are clipped so
 * screens can draw safely without doing their own bounds checks first.
 */
void framebuffer_fill_rect(int x, int y, int width, int height, unsigned int color);

/*
 * Copies RGBA8888 source pixels into the visible framebuffer.
 *
 * source_stride is the source row width in pixels, which can be larger than the
 * copied width for power-of-two textures such as 512x512 PSP/GU assets.
 */
void framebuffer_blit_rgba8888(
	int x,
	int y,
	int width,
	int height,
	int source_stride,
	const unsigned char *source_pixels
);
