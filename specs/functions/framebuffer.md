# Drawing one frame with libGU

[Function index](README.md) · [Alignment tracker](../004-mvp-alignment.md)

Start with [main](../003-now-playing.md#main). A redraw begins a command
list, calls the current screen and waits for presentation. On an idle
iteration the UI waits for vertical blank without opening a list.

For a textured example, follow [Home](../playback-review.md#home_screen_render)
through [framebuffer_draw_region](#framebuffer_draw_region),
[bind_page](#bind_page) and [write_sprite](#write_sprite). The
[page and region definitions](../../src/lib/graphics/texture.h) keep
texture coordinates independent of screen positions. See the
[coordinate table](../theme-design.md#texture-pages-and-coordinates) and
[PSPSDK GU reference](https://pspdev.github.io/pspsdk/group__GU.html).

## `src/lib/graphics/framebuffer.c`

### [`prepare_font`](../../src/lib/graphics/framebuffer.c#L53)

The SDK debug font is a table of bits. Byte 65 represents A. Its cell is at
column 1, row 4, so its top-left texel is (8, 32). The loop visits all
cells once at startup. The GE samples this texture on every later label.
The SDK archive supplies the `msx` symbol. Check its layout on SDK upgrades.

<details>
<summary>Read the full function</summary>

```c
static void prepare_font(void) {
	/* Each byte value selects a cell. Division moves down a row of cells
	 * and the remainder selects the column within that row. */
	for (int code = 0; code < 256; ++code) {
		int left = (code % 16) * GLYPH_SIZE;
		int top = (code / 16) * GLYPH_SIZE;
		/* One source bit decides whether a texel is opaque white or clear.
		 * White allows the GE to tint the glyph with the label color. */
		for (int y = 0; y < GLYPH_SIZE; ++y) {
			unsigned char bits = msx[code * GLYPH_SIZE + y];
			for (int x = 0; x < GLYPH_SIZE; ++x) {
				font[(top + y) * FONT_SIDE + left + x] = (bits & (0x80 >> x)) ? 0xffff : 0;
			}
		}
	}
	/* Publish cached CPU writes before the first GPU texture fetch. */
	sceKernelDcacheWritebackRange(font, sizeof(font));
}
```

</details>

### [`finish_list`](../../src/lib/graphics/framebuffer.c#L75)

Finishing a list appends commands. Waiting for the GE to consume them
makes it safe to overwrite the list and the pixels referenced by it. This
wait and the wait for LCD scanout protect different resources.

<details>
<summary>Read the full function</summary>

```c
static void finish_list(void) {
	/* Finish queues the ending commands. Sync makes reuse safe for the CPU. */
	sceGuFinish();
	sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
}
```

</details>

### [`reserve_draw`](../../src/lib/graphics/framebuffer.c#L84)

libGU writes into caller-owned memory. It cannot grow that memory.
This guard checks bytes before reserving vertices. The largest batch is
68 pairs of 10-byte vertices, or 1,360 bytes. The 4 KiB reserve also
covers state commands and termination. A restart keeps the draw target.

<details>
<summary>Read the full function</summary>

```c
static void reserve_draw(void) {
	/* sceGuCheckList reports bytes already used, including vertices.
	 * An unusually busy frame can continue on the same back buffer after
	 * the GE finishes this chunk. No display swap occurs here. */
	if (sceGuCheckList() > LIST_BYTES - DRAW_RESERVE) {
		finish_list();
		framebuffer_begin_frame();
	}
}
```

</details>

### [`framebuffer_rgb`](../../src/lib/graphics/framebuffer.c#L101)

The PSP expects red in the low eight bits. Casting to an unsigned type
before shifting keeps the component bits in a 32-bit value. This packs a
single command color, independent of the number of pixels drawn.

<details>
<summary>Read the full function</summary>

```c
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue) {
	/* Promote the bytes before shifting them into non-overlapping fields. */
	return 0xff000000u | ((unsigned int)blue << 16) | ((unsigned int)green << 8) | red;
}
```

</details>

### [`framebuffer_begin_frame`](../../src/lib/graphics/framebuffer.c#L109)

The main loop starts a direct list only when it has work. Clearing the
binding cache forces the first textured command to describe its page.
The GE can begin executing commands as the CPU submits more.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_begin_frame(void) {
	/* GU_DIRECT lets the GE start work while we build the rest of the list.
	 * The first textured draw must bind its page even after a list restart. */
	sceGuStart(GU_DIRECT, commands);
	bound_page = NULL;
}
```

</details>

### [`framebuffer_init`](../../src/lib/graphics/framebuffer.c#L119)

Each buffer contains 512 × 272 four-byte pixels. VRAM offset zero is
a valid drawing target. The second starts 557,056 bytes later. A solid
sprite initializes even the invisible columns. Stencil replacement makes
the stored alpha byte opaque. The smaller scissor then protects padding.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_init(void) {
	/* The CPU prepares the font only at startup. libGU uses byte offsets
	 * relative to VRAM for drawing and display addresses. */
	prepare_font();
	sceGuInit();
	framebuffer_begin_frame();
	sceGuDrawBuffer(GU_PSM_8888, (void *)0, PSP_FRAMEBUFFER_WIDTH);
	sceGuDispBuffer(PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, (void *)FRAME_BYTES, PSP_FRAMEBUFFER_WIDTH);

	/* Start with opaque black in both buffers. In 8888 mode the stencil
	 * occupies the high byte. Ordinary 2D draws leave that byte alone. */
	sceGuScissor(0, 0, PSP_FRAMEBUFFER_WIDTH, PSP_SCREEN_HEIGHT);
	sceGuEnable(GU_SCISSOR_TEST);
	/* A normal clear covers only 480 columns. A full-stride sprite also
	 * initializes the 32 hidden columns used by raw buffer comparisons. */
	sceGuEnable(GU_STENCIL_TEST);
	sceGuStencilFunc(GU_ALWAYS, 255, 0xff);
	sceGuStencilOp(GU_KEEP, GU_KEEP, GU_REPLACE);
	/* Initialize the display target first, leaving offset zero ready to draw. */
	for (int index = 1; index >= 0; --index) {
		sceGuDrawBufferList(GU_PSM_8888, (void *)(index * FRAME_BYTES), PSP_FRAMEBUFFER_WIDTH);
		framebuffer_fill_rect(0, 0, PSP_FRAMEBUFFER_WIDTH, PSP_SCREEN_HEIGHT, 0xff000000);
	}
	sceGuDisable(GU_STENCIL_TEST);

	/* Restrict subsequent drawing to the LCD. Nearest sampling keeps each
	 * glyph and cover texel sharp. No sprite needs a depth comparison. */
	sceGuScissor(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT);
	sceGuDisable(GU_DEPTH_TEST);
	sceGuTexFilter(GU_NEAREST, GU_NEAREST);
	sceGuTexWrap(GU_CLAMP, GU_CLAMP);
	sceGuAlphaFunc(GU_GREATER, 0, 0xff);
	sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
	finish_list();

	/* Queue later swaps for vertical blank to prevent mid-scan tearing. */
	guSwapBuffersBehaviour(PSP_DISPLAY_SETBUF_NEXTFRAME);
	sceGuDisplay(GU_TRUE);
}
```

</details>

### [`framebuffer_swap_buffers`](../../src/lib/graphics/framebuffer.c#L162)

The GE must finish before the frame can be presented. The queued swap
takes effect at vertical blank. The CPU waits until then before reusing
the previous front buffer. This preserves the LCD timing fix from the
[original hardware check](../001-development-tools/navigation-review.md#preventing-partial-frames-on-the-psp-3000).

<details>
<summary>Read the full function</summary>

```c
void framebuffer_swap_buffers(void) {
	/* GE completion protects texture and list memory. Vertical blank protects
	 * the LCD scanout. Both must finish before we draw the next frame. */
	finish_list();
	sceGuSwapBuffers();
	sceDisplayWaitVblankStart();
}
```

</details>

### [`framebuffer_shutdown`](../../src/lib/graphics/framebuffer.c#L173)

The main loop always closes its last list during presentation. Release
the GU service before the theme loader frees its owned texture pixels.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_shutdown(void) {
	/* No list remains open between frames, including an exit while idle. */
	sceGuTerm();
}
```

</details>

### [`framebuffer_clear`](../../src/lib/graphics/framebuffer.c#L182)

The GE clears the color channels inside the scissor. A fast clear
uses hardware-friendly strips. The stencil byte retains its initial value.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_clear(unsigned int color) {
	/* Restrict writes to color channels. Stencil remains opaque. */
	reserve_draw();
	sceGuClearColor(color);
	sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);
}
```

</details>

### [`framebuffer_fill_rect`](../../src/lib/graphics/framebuffer.c#L197)

Two corners specify every pixel of a bar or panel. The vertices live
inside the command list, so they remain valid after this C call ends.
Disabling texture and alpha operations prevents a previous glyph or
translucent panel from changing the solid fill.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_fill_rect(int x, int y, int width, int height, unsigned int color) {
	/* Skip empty bars, especially progress and volume at zero. */
	if (width <= 0 || height <= 0) {
		return;
	}

	/* Store two corners inside the list. The GE reads them after this
	 * function returns, so stack storage would have the wrong lifetime. */
	reserve_draw();
	Position *vertices = sceGuGetMemory(2 * sizeof(Position));
	vertices[0] = (Position){x, y, 0};
	vertices[1] = (Position){x + width, y + height, 0};

	/* Solid colors use neither a texture nor texture opacity. */
	bound_page = NULL;
	sceGuDisable(GU_TEXTURE_2D);
	sceGuDisable(GU_BLEND);
	sceGuDisable(GU_ALPHA_TEST);
	sceGuColor(color);
	sceGuDrawArray(GU_SPRITES, GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, vertices);
}
```

</details>

### [`bind_page`](../../src/lib/graphics/framebuffer.c#L223)

The page address identifies the current pixel storage and format.
A different crop on the same page can reuse that binding. Font strokes
use tint and an alpha test. A translucent image needs source-alpha
blending against the existing background. RGB565 is opaque.

<details>
<summary>Read the full function</summary>

```c
static void bind_page(const TexturePage *page) {
	/* A new source rectangle on the same page needs only new vertices. */
	if (bound_page == page) {
		return;
	}

	/* Nearest sampling and clamping were set at startup. Each page supplies
	 * its own hardware format and full dimensions, including padding. */
	bound_page = page;
	int format = page->format == TEXTURE_RGB565 ? GU_PSM_5650 : GU_PSM_4444;
	sceGuEnable(GU_TEXTURE_2D);
	sceGuTexMode(format, 0, 0, GU_FALSE);
	sceGuTexImage(0, page->stride, page->height, page->stride, page->pixels);

	/* Reset both opacity modes so a previous page cannot affect this one. */
	sceGuDisable(GU_BLEND);
	sceGuDisable(GU_ALPHA_TEST);
	if (page == &font_page) {
		/* Discard blank texels and tint white strokes with the line color. */
		sceGuEnable(GU_ALPHA_TEST);
		sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
	} else {
		/* Use the image colors directly. Only RGBA elements need blending. */
		sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
		if (page->format == TEXTURE_RGBA4444) {
			sceGuEnable(GU_BLEND);
		}
	}
}
```

</details>

### [`write_sprite`](../../src/lib/graphics/framebuffer.c#L260)

The first pair of coordinates selects a texel on the page. The next
pair chooses a pixel on the LCD. Adding the same width and height to
each origin preserves the element's size. The far corner is exclusive.

<details>
<summary>Read the full function</summary>

```c
static void write_sprite(SpriteVertex *pair, int x, int y, const TextureRegion *region) {
	/* The exclusive bottom-right edge advances by the same distance in
	 * texture and screen space, so the GPU never scales the selected area. */
	pair[0] = (SpriteVertex){region->u, region->v, x, y, 0};
	pair[1] = (SpriteVertex){region->u + region->width, region->v + region->height,
	                         x + region->width, y + region->height, 0};
}
```

</details>

### [`framebuffer_draw_region`](../../src/lib/graphics/framebuffer.c#L274)

The region owns no bytes. Its page supplies the texture layout and
its crop chooses just one element. A 168-pixel cover uses five 32-pixel
strips plus an 8-pixel tail. A small icon fits in one strip. All pairs
for one region go to the GE together, preserving the layer order.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_draw_region(int x, int y, const TextureRegion *region) {
	/* Missing layers submit no commands. Check each pointer before use. */
	if (!region || !region->page || !region->page->pixels) {
		return;
	}
	/* Unsigned 16-bit coordinates promote to int for these sums. Reject an
	 * invalid crop before it can sample a neighboring row or overflow the
	 * list reservation, which assumes a page at most 512 texels wide. */
	const TexturePage *page = region->page;
	if (!region->width || !region->height || page->stride > 512 || page->height > 512 ||
	    region->u + region->width > page->stride || region->v + region->height > page->height) {
		return;
	}

	/* Use short strips for texture locality. A small icon needs one pair.
	 * Round up to include a partial strip on the right of a wide region. */
	reserve_draw();
	bind_page(page);
	const int strip = 32;
	int count = 2 * ((region->width + strip - 1) / strip);
	SpriteVertex *vertices = sceGuGetMemory(count * sizeof(SpriteVertex));
	for (int i = 0; i < count; i += 2) {
		/* Advance the source and destination together. Work on a copy so
		 * a shared region can be drawn again at another screen position. */
		int offset = (i / 2) * strip;
		int remaining = region->width - offset;
		TextureRegion slice = *region;
		slice.u += offset;
		slice.width = remaining < strip ? remaining : strip;
		write_sprite(&vertices[i], x + offset, y, &slice);
	}
	/* All strips share their page and can be submitted in a single call. */
	sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, count, NULL, vertices);
}
```

</details>

### [`framebuffer_text`](../../src/lib/graphics/framebuffer.c#L316)

The renderer finds each character by dividing its unsigned byte code
by 16 and taking the remainder. Each 8 × 8 crop advances seven pixels
on the LCD, keeping the original spacing. One call draws the entire line.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_text(int x, int y, const char *text, unsigned int color) {
	/* Count complete glyphs only. Each is eight pixels wide but advances
	 * seven pixels. Limiting the scan also bounds vertex storage. */
	int length = 0;
	while (text[length] && x + length * GLYPH_STEP + GLYPH_SIZE <= PSP_SCREEN_WIDTH) {
		++length;
	}
	/* Empty or fully clipped lines need no list memory. */
	if (!length) {
		return;
	}

	reserve_draw();
	/* Adjacent labels can keep using the same font page. */
	bind_page(&font_page);

	/* Convert bytes to unsigned indices so high codes stay in the atlas.
	 * Advance screen x for each character while keeping y on one line. */
	SpriteVertex *vertices = sceGuGetMemory(2 * length * sizeof(SpriteVertex));
	for (int i = 0; i < length; ++i) {
		unsigned char code = text[i];
		int u = (code % 16) * GLYPH_SIZE;
		int v = (code / 16) * GLYPH_SIZE;
		/* Each character is a region on the same page. Keep all pairs
		 * together so drawing a line takes a single GE draw command. */
		TextureRegion glyph = {&font_page, u, v, GLYPH_SIZE, GLYPH_SIZE};
		write_sprite(&vertices[2 * i], x, y, &glyph);
		x += GLYPH_STEP;
	}
	/* GU_TRANSFORM_2D takes screen pixels directly, without a 3D matrix. */
	sceGuColor(color);
	sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2 * length, NULL, vertices);
}
```

</details>
