/**
 * @file
 * @brief Draw software UI frames directly into uncached PSP VRAM.
 *
 * Each 512 by 272 buffer uses 557056 bytes (0x88000). The next buffer
 * starts exactly that many bytes later. Only the first 480 columns show.
 */
#include "framebuffer.h"

#include <pspdisplay.h>
#include <pspdebug.h>

/* These macros cast fixed VRAM addresses to pointers to 32-bit pixels.
 * Adding 0x88000 bytes skips one complete padded frame. */
#define PSP_VRAM_FRAMEBUFFER_0 ((unsigned int *)0x44000000)
#define PSP_VRAM_FRAMEBUFFER_1 ((unsigned int *)0x44088000)

/* These pointers trade roles after vertical blank. Drawing writes through
 * the first while the LCD scans the second. */
static unsigned int *drawFramebuffer = PSP_VRAM_FRAMEBUFFER_0;
static unsigned int *displayFramebuffer = PSP_VRAM_FRAMEBUFFER_1;

/**
 * @brief Get the back buffer through the uncached VRAM mapping.
 * @return Borrowed drawing address. Fetch it again after a swap because the
 *         old draw target becomes visible.
 */
static unsigned int *framebuffer_pixels(void) {
	/* This is a borrowed address. A swap changes which buffer it is safe to
	 * write. */
	return drawFramebuffer;
}

/**
 * @brief Pack RGB bytes into the PSP display layout, with red in the low
 *        byte.
 * @param red Red intensity from 0 to 255.
 * @param green Green intensity from 0 to 255.
 * @param blue Blue intensity from 0 to 255.
 * @return Opaque 8888 pixel.
 */
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue) {
	/* Set the high byte to 255 for opaque alpha. Each shift moves a color
	 * into a different byte so OR can combine them without overlap. */
	return 0xFF000000u | ((unsigned int)blue << 16) | ((unsigned int)green << 8) | (unsigned int)red;
}

/**
 * @brief Clear every stored column, including the 32 hidden pixels on each
 *        row.
 * @param pixels Writable VRAM buffer with 512 by 272 pixel slots.
 * @param color Packed 8888 fill value.
 */
static void framebuffer_clear_full_buffer(unsigned int *pixels, unsigned int color) {
	/* Clear every stride pixel so a freshly displayed buffer has no junk edges. */
	for (int y = 0; y < PSP_SCREEN_HEIGHT; y++) {
		/* Pointer arithmetic counts 32-bit pixels here. Advance by the full
		 * stored stride and include the hidden columns in the inner loop. */
		unsigned int *row = pixels + (y * PSP_FRAMEBUFFER_WIDTH);
		for (int x = 0; x < PSP_FRAMEBUFFER_WIDTH; x++) {
			row[x] = color;
		}
	}
}

/**
 * @brief Set up the bitmap font and clear both 512-pixel-wide buffers before
 *        showing the first 480 columns on the LCD.
 */
void framebuffer_init(void) {
	/* Start from known draw/display buffers in VRAM. */
	drawFramebuffer = PSP_VRAM_FRAMEBUFFER_0;
	displayFramebuffer = PSP_VRAM_FRAMEBUFFER_1;

	/* Use the SDK's small bitmap font without changing display ownership. */
	pspDebugScreenInitEx(drawFramebuffer, PSP_DISPLAY_PIXEL_FORMAT_8888, 0);
	/* With the font background off, unpainted glyph pixels keep the theme
	 * color already in the buffer. */
	pspDebugScreenEnableBackColor(0);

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

/**
 * @brief Queue the draw buffer for display and wait for vertical blank before
 *        writing to the old display buffer.
 */
void framebuffer_swap_buffers(void) {
	/* A temporary pointer preserves the old display address during the
	 * exchange. No image bytes need to move. */
	unsigned int *nextDrawFramebuffer;

	/* Queue the finished frame for the next vertical blank. */
	sceDisplaySetFrameBuf(
		drawFramebuffer,
		PSP_FRAMEBUFFER_WIDTH,
		PSP_DISPLAY_PIXEL_FORMAT_8888,
		PSP_DISPLAY_SETBUF_NEXTFRAME
	);

	/* The LCD still reads the old buffer until the queued change takes effect. */
	sceDisplayWaitVblankStart();

	/* Reuse the old display buffer as the next draw target. */
	nextDrawFramebuffer = displayFramebuffer;
	displayFramebuffer = drawFramebuffer;
	drawFramebuffer = nextDrawFramebuffer;
}

/**
 * @brief Fill 480 visible columns per row, stepping over the 32 hidden
 *        columns.
 * @param color Packed 8888 fill value.
 */
void framebuffer_clear(unsigned int color) {
	/* Borrow the current draw target once for the entire fill. */
	unsigned int *pixels = framebuffer_pixels();

	/* Fill only the visible columns on each 512-wide framebuffer row. */
	for (int y = 0; y < PSP_SCREEN_HEIGHT; y++) {
		/* y counts visible rows. Start each at its padded offset but end
		 * the x loop after the last visible pixel. */
		unsigned int *row = pixels + (y * PSP_FRAMEBUFFER_WIDTH);
		for (int x = 0; x < PSP_SCREEN_WIDTH; x++) {
			row[x] = color;
		}
	}
}

/**
 * @brief Clip a solid rectangle to the visible area before writing rows.
 * @param x Left edge in screen pixels.
 * @param y Top edge in screen pixels.
 * @param width Width in pixels before clipping.
 * @param height Height in pixels before clipping.
 * @param color Packed 8888 fill value.
 */
void framebuffer_fill_rect(int x, int y, int width, int height, unsigned int color) {
	/* All rectangle coordinates are relative to this frame's draw target. */
	unsigned int *pixels = framebuffer_pixels();

	/* Empty rectangles do not change the framebuffer. */
	if (width <= 0 || height <= 0) {
		return;
	}

	/* The first pixel is (x0, y0). The loops stop before x1 and y1. For a
	 * width of 10 at x = 5, only columns 5 through 14 get written. */
	int x0 = x;
	int y0 = y;
	int x1 = x + width;
	int y1 = y + height;

	/* Clamp starts at zero and ends at the screen limits. Each axis can
	 * cross an edge independently, so all four checks must run. */
	if (x0 < 0) {
		x0 = 0;
	}
	if (y0 < 0) {
		y0 = 0;
	}
	/* The right and bottom limits are exclusive, so they can equal the
	 * screen dimensions without writing a pixel past either edge. */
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

	/* Compute one padded row address per draw_y. Only the columns in the
	 * clipped interval change, leaving other pixels in this row intact. */
	for (int draw_y = y0; draw_y < y1; draw_y++) {
		unsigned int *row = pixels + (draw_y * PSP_FRAMEBUFFER_WIDTH);
		for (int draw_x = x0; draw_x < x1; draw_x++) {
			row[draw_x] = color;
		}
	}
}

/**
 * @brief Replicate the high bits of a 5-bit channel into the low positions.
 * @param value Extracted channel in the range 0 to 31.
 * @return An 8-bit intensity, mapping 31 to 255.
 */
static unsigned char expand5To8(unsigned int value) {
	/* Repeating the high three bits maps five-bit white (31) to 255. */
	return (unsigned char)((value << 3) | (value >> 2));
}

/**
 * @brief Replicate the high bits of a 4-bit channel into the low positions.
 * @param value Extracted channel in the range 0 to 15.
 * @return An 8-bit intensity, mapping 15 to 255.
 */
static unsigned char expand4To8(unsigned int value) {
	/* Copy the nibble into both halves of the byte. For example, 0xA
	 * becomes 0xAA. */
	return (unsigned char)((value << 4) | value);
}

/**
 * @brief Replicate the high bits of a 6-bit channel into the low positions.
 * @param value Extracted channel in the range 0 to 63.
 * @return An 8-bit intensity, mapping 63 to 255.
 */
static unsigned char expand6To8(unsigned int value) {
	/* Two high bits fill the gap left by shifting the six-bit green value. */
	return (unsigned char)((value << 2) | (value >> 4));
}

/**
 * @brief Weight one source channel by opacity and the underlying pixel by the
 *        remaining fraction.
 * @param source Overlay intensity from 0 to 255.
 * @param dest Existing intensity from 0 to 255.
 * @param alpha Opacity from 0 for transparent to 255 for opaque.
 * @return Blended intensity rounded down to a whole byte.
 */
static unsigned char blendChannel(unsigned char source, unsigned char dest, unsigned char alpha) {
	/* The weights sum to 255. Divide only after adding both contributions
	 * so intermediate fractions survive until the final rounding down. */
	return (unsigned char)(((int)source * alpha + (int)dest * (255 - alpha)) / 255);
}

/**
 * @brief Expand red from the low five bits, green from the next six and blue
 *        from the high five.
 * @param x Left edge in screen pixels.
 * @param y Top edge in screen pixels.
 * @param width Width in pixels before clipping.
 * @param height Height in pixels before clipping.
 * @param source_stride Stored pixels per source row, including any padding.
 * @param source_pixels Borrowed RGB565 bytes for the duration of this call.
 *                      NULL skips drawing.
 */
void framebuffer_blit_rgb565(
	int x,
	int y,
	int width,
	int height,
	int source_stride,
	const unsigned char *source_pixels
) {
	/* Destination arithmetic counts 32-bit pixels. Source offsets below
	 * count individual bytes of the packed 16-bit image. */
	unsigned int *pixels = framebuffer_pixels();

	/* Reject invalid source data or empty copy regions. */
	if (source_pixels == 0 || width <= 0 || height <= 0 || source_stride <= 0) {
		return;
	}

	/* x0 and y0 are screen coordinates. The source offsets count pixels
	 * skipped at the left and top. */
	int x0 = x;
	int y0 = y;
	int source_x0 = 0;
	int source_y0 = 0;
	/* Track the visible span separately from the padded row length. */
	int copy_width = width;
	int copy_height = height;

	/* A negative start moves the source origin forward by the hidden amount
	 * and reduces the width or height by that same amount. */
	if (x0 < 0) {
		source_x0 = -x0;
		copy_width += x0;
		x0 = 0;
	}
	/* Removing top rows changes the starting row without changing the
	 * distance between subsequent rows. */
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

	/* Each row uses its own source and destination stride. The inner column
	 * loop expands one two-byte source pixel into one 32-bit destination
	 * pixel. */
	for (int row = 0; row < copy_height; row++) {
		unsigned int *dest = pixels + ((y0 + row) * PSP_FRAMEBUFFER_WIDTH + x0);
		const unsigned char *src = source_pixels + (((source_y0 + row) * source_stride + source_x0) * 2);

		for (int column = 0; column < copy_width; column++) {
			/* Decode one little-endian RGB565 source pixel. */
			unsigned int packed = (unsigned int)src[column * 2] | ((unsigned int)src[column * 2 + 1] << 8);
			/* Mask off 5, 6 and 5 bits starting at bit positions 0, 5 and
			 * 11 respectively. Expansion restores full intensity at each
			 * maximum. */
			unsigned char red = expand5To8(packed & 0x1Fu);
			unsigned char green = expand6To8((packed >> 5) & 0x3Fu);
			unsigned char blue = expand5To8((packed >> 11) & 0x1Fu);

			/* Store the expanded color in the app's 8888 framebuffer. */
			dest[column] = framebuffer_rgb(red, green, blue);
		}
	}
}

/**
 * @brief Blend four-bit components over the back buffer. The high nibble
 *        gives opacity and the low nibble gives red.
 * @param x Left edge in screen pixels.
 * @param y Top edge in screen pixels.
 * @param width Width in pixels before clipping.
 * @param height Height in pixels before clipping.
 * @param source_stride Stored pixels per source row, including any padding.
 * @param source_pixels Borrowed RGBA4444 bytes for the duration of this call.
 *                      NULL skips drawing.
 */
void framebuffer_blit_rgba4444_alpha(
	int x,
	int y,
	int width,
	int height,
	int source_stride,
	const unsigned char *source_pixels
) {
	/* The back buffer supplies both the background color and the
	 * destination for the blended pixel. */
	unsigned int *pixels = framebuffer_pixels();

	/* Reject invalid source data or empty copy regions. */
	if (source_pixels == 0 || width <= 0 || height <= 0 || source_stride <= 0) {
		return;
	}

	/* Keep screen origin, source offset and remaining width and height
	 * separate so clipping does not shift the panel's contents. */
	int x0 = x;
	int y0 = y;
	int source_x0 = 0;
	int source_y0 = 0;
	/* Only these dimensions shrink when the panel crosses the far edges. */
	int copy_width = width;
	int copy_height = height;

	/* For negative positions, skip the hidden columns or rows in the
	 * source. The destination then begins at the corresponding screen edge. */
	if (x0 < 0) {
		source_x0 = -x0;
		copy_width += x0;
		x0 = 0;
	}
	/* A panel above the screen starts partway through its source image. */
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

	/* The row loop skips padding in each image. The column loop visits only
	 * the visible span and blends against the matching destination pixel. */
	for (int row = 0; row < copy_height; row++) {
		unsigned int *dest = pixels + ((y0 + row) * PSP_FRAMEBUFFER_WIDTH + x0);
		const unsigned char *src = source_pixels + (((source_y0 + row) * source_stride + source_x0) * 2);

		for (int column = 0; column < copy_width; column++) {
			/* Decode one little-endian RGBA4444 source pixel. */
			unsigned int packed = (unsigned int)src[column * 2] | ((unsigned int)src[column * 2 + 1] << 8);
			/* Successive four-bit fields hold red, green, blue and opacity.
			 * Expand all four to the range used for blending. */
			unsigned char red = expand4To8(packed & 0x0Fu);
			unsigned char green = expand4To8((packed >> 4) & 0x0Fu);
			unsigned char blue = expand4To8((packed >> 8) & 0x0Fu);
			unsigned char alpha = expand4To8((packed >> 12) & 0x0Fu);

			/* A transparent source leaves the existing pixel untouched.
			 * Continue goes straight to the next column. */
			if (alpha == 0) {
				continue;
			}

			/* At full opacity replace the pixel directly. The remaining
			 * path is only for partial opacity. */
			if (alpha == 255) {
				dest[column] = framebuffer_rgb(red, green, blue);
				continue;
			}

			/* Save the existing pixel before overwriting it. Extract its
			 * three color bytes to mix with the overlay using the same
			 * alpha for each. */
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

/**
 * @brief Draw one line of bitmap text into the active draw buffer, stopping
 *        at the right edge.
 * @param x Nonnegative left coordinate in pixels.
 * @param y Top coordinate in pixels with space for the glyph height.
 * @param text Borrowed, zero-terminated byte string.
 * @param color Packed 8888 foreground value.
 */
void framebuffer_text(int x, int y, const char *text, unsigned int color) {
	/* A swap changes which VRAM address is safe to draw into. Retarget
	 * the SDK font before emitting the first glyph of each line. */
	pspDebugScreenSetBase((u32 *)drawFramebuffer);
	/* Both the string terminator and the right edge stop the loop. Each
	 * glyph needs eight columns but the next starts seven pixels later. */
	for (; *text && x + 8 <= PSP_SCREEN_WIDTH; x += 7, ++text) {
		pspDebugScreenPutChar(x, y, color, (unsigned char)*text);
	}
}
