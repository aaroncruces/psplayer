# Drawing pixels in PSP video memory

[Function index](README.md)

The display and drawing buffers exchange roles at vertical blank. See
[initialization](../playback-review.md#framebuffer_init),
[presentation](../playback-review.md#framebuffer_swap_buffers) and
[text](../playback-review.md#framebuffer_text) for the rest of this module. These
drawing routines run on the CPU and write directly to VRAM.

## `src/lib/graphics/framebuffer.c`

### [`framebuffer_pixels`](../../src/lib/graphics/framebuffer.c#L28)

A buffer address changes roles at each swap. Get the current drawing address when
starting an operation so the LCD never sees a partially drawn frame.

<details>
<summary>Read the full function</summary>

```c
static unsigned int *framebuffer_pixels(void) {
	/* This is a borrowed address. A swap changes which buffer it is safe to
	 * write. */
	return drawFramebuffer;
}
```

</details>

### [`framebuffer_rgb`](../../src/lib/graphics/framebuffer.c#L42)

Red occupies the low byte. Shifting green by 8 and blue by 16 places them in
separate bytes before the bitwise OR combines them with opaque alpha.

<details>
<summary>Read the full function</summary>

```c
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue) {
	/* Set the high byte to 255 for opaque alpha. Each shift moves a color
	 * into a different byte so OR can combine them without overlap. */
	return 0xFF000000u | ((unsigned int)blue << 16) | ((unsigned int)green << 8) | (unsigned int)red;
}
```

</details>

### [`framebuffer_clear_full_buffer`](../../src/lib/graphics/framebuffer.c#L54)

At startup both buffers need known contents. This helper includes all 512 stored
columns, even the 32 hidden by the 480-pixel display.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`framebuffer_clear`](../../src/lib/graphics/framebuffer.c#L128)

After initialization only visible pixels need a new color. Stepping by 512 between
rows keeps the next row aligned despite the 32 skipped columns.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`framebuffer_fill_rect`](../../src/lib/graphics/framebuffer.c#L151)

Clipping converts a partly visible rectangle into a smaller write. For example, a
20-pixel bar starting at x = -5 has 15 visible columns.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`expand5To8`](../../src/lib/graphics/framebuffer.c#L204)

For red or blue in RGB565, shifting 31 left by three gives 248. Repeating the
three highest source bits fills the remaining gap up to 255.

<details>
<summary>Read the full function</summary>

```c
static unsigned char expand5To8(unsigned int value) {
	/* Repeating the high three bits maps five-bit white (31) to 255. */
	return (unsigned char)((value << 3) | (value >> 2));
}
```

</details>

### [`expand4To8`](../../src/lib/graphics/framebuffer.c#L214)

A four-bit value of 10 is hexadecimal A. Repeating it in both halves of a byte
gives AA, or 170, so the same operation works for both color and opacity.

<details>
<summary>Read the full function</summary>

```c
static unsigned char expand4To8(unsigned int value) {
	/* Copy the nibble into both halves of the byte. For example, 0xA
	 * becomes 0xAA. */
	return (unsigned char)((value << 4) | value);
}
```

</details>

### [`expand6To8`](../../src/lib/graphics/framebuffer.c#L225)

Green has an extra bit in RGB565. The shift creates two empty low bits and the two
highest input bits fill them, mapping 63 to 255.

<details>
<summary>Read the full function</summary>

```c
static unsigned char expand6To8(unsigned int value) {
	/* Two high bits fill the gap left by shifting the six-bit green value. */
	return (unsigned char)((value << 2) | (value >> 4));
}
```

</details>

### [`blendChannel`](../../src/lib/graphics/framebuffer.c#L238)

At opacity zero only the destination contributes. At 255 only the source
contributes. The integer division rounds intermediate values down.

<details>
<summary>Read the full function</summary>

```c
static unsigned char blendChannel(unsigned char source, unsigned char dest, unsigned char alpha) {
	/* The weights sum to 255. Divide only after adding both contributions
	 * so intermediate fractions survive until the final rounding down. */
	return (unsigned char)(((int)source * alpha + (int)dest * (255 - alpha)) / 255);
}
```

</details>

### [`framebuffer_blit_rgb565`](../../src/lib/graphics/framebuffer.c#L255)

Read the low byte first and combine it with the shifted high byte. The masks then
separate three channels, which the helpers expand for the 32-bit display buffer.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`framebuffer_blit_rgba4444_alpha`](../../src/lib/graphics/framebuffer.c#L344)

Transparent pixels leave the destination alone. Opaque pixels replace it directly.
Only intermediate opacities require reading the old pixel and mixing three
channels.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>
