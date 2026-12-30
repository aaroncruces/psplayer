# Drawing one frame with libGU

[Function index](README.md) · [Alignment tracker](../004-mvp-alignment.md)

Imagine drawing the blue progress bar at the bottom of Now Playing.
[Main](../003-now-playing.md#main) starts a list of instructions for
the PSP Graphics Engine (GE), the chip that draws the pixels. The
screen code tells it the two corners and the bar color. Main waits
until the chip has finished the entire picture before showing it.

If the clock and controls stay the same there may be nothing new to
draw. In that case the LCD keeps showing the old picture and main
waits for the next refresh.

For a textured example, follow [Now Playing](../003-now-playing.md#now_playing_render)
through [framebuffer_draw_region](#framebuffer_draw_region),
[bind_page](#bind_page) and [write_sprite](#write_sprite). The
[page and region definitions](../../src/lib/graphics/texture.h) keep
texture coordinates independent of screen positions. See the
[coordinate table](../theme-design.md#texture-pages-and-coordinates) and
[PSPSDK GU reference](https://pspdev.github.io/pspsdk/group__GU.html).

## Where Circle lives

Look at the Circle key next to Files in the player footer. Its picture
has two addresses worth following. The **source** is a fixed rectangle
in sheet A. The **destination** is part of whichever screen is being
drawn. The GPU can read the source in A even on a frame going into A,
because the visible screen and its margin occupy separate columns.

```mermaid
flowchart TB
    fileA["buttons.rgba4444 • 16 KiB"] --> keys
    fileB["symbols.rgba4444 • 16 KiB"] --> media
    fileC["formats.rgba4444 • 16 KiB"] --> badges["64 × 128 after page B • 0x0d8000"]
    browse["browse_a • 152 KiB"] -->|"Browse"| large["Page A • 256 KiB after both screens"]
    player["now_playing_a • 256 KiB"] -->|"Now Playing"| large
    controls["now_playing_b • 61 KiB"] -->|"Now Playing"| small["Page B • 64 KiB after page A"]
    subgraph a["Buffer A • 272 KiB"]
        sa["Visible A • 480 × 272"]
        keys["Columns 480–511 • keys, notes, MP3"]
    end
    subgraph b["Buffer B • 272 KiB"]
        sb["Visible B • 480 × 272"]
        media["Columns 480–511 • symbols, folders, selected MP3"]
    end
    keys -->|"Circle at u 0, v 20"| draw["GE draws a 32 × 20 cell at x 7, y 251"]
    draw -->|"when A is hidden"| sa
    draw -->|"when B is hidden"| sb
```

Try the arithmetic with [the Classic map](../../src/themes/classic/icons.def)
and the [three sheet layouts](../../src/lib/graphics/framebuffer.c#L234).
Circle occupies the second slot, so it starts at row 20. The first
column of the sheet is column 480 of the framebuffer. Each stored
color takes two bytes.

| Step | Calculation | Result |
| --- | --- | --- |
| Locate Circle in buttons.rgba4444 | 20 rows × 32 colors × 2 | Byte 1,280 |
| Locate its first pixel relative to A | (20 × 512 + 480) × 2 | Byte 21,440 |
| Move to the next row of that icon in A | 21,440 + 512 × 2 | Byte 22,464 |
| Place the image by its center | (23 − 16, 261 − 10) | Top left (7, 251) |
| Find the last pixel drawn | (7 + 32 − 1, 251 + 20 − 1) | Bottom right (38, 270) |

Read [load_theme](#load_theme) for the three icon uploads at startup, then
[framebuffer_icon](#framebuffer_icon) and [write_sprite](#write_sprite)
for the two corners sent to the GE. The LCD sees the resulting pixels.
It never shows the original strip of keys.

### Count each byte once

Each buffer holds 512 × 272 × 2 bytes. For every 1,024-byte row,
960 bytes are visible and 64 bytes are in the margin. Of the 272
rows, 256 form a power-of-two texture. Each margin has another 16 rows
outside that texture. The same calculation applies to both buffers.

| Part of the 2 MiB planning budget | One buffer | Both buffers |
| --- | ---: | ---: |
| Visible colors | 255 KiB | 510 KiB |
| Atlas space including transparent cells | 16 KiB | 32 KiB |
| Last 16 rows of the margin | 1 KiB | 2 KiB |
| Total reserved | 272 KiB | 544 KiB |

The [background pages](../theme-design.md#reuse-background-vram-across-tabs)
begin immediately after the two framebuffers. Page A takes 256 KiB
and page B takes 64 KiB. The independent badge sheet follows page B at
`0x0d8000` and ends before `0x0dc000`. It takes 16 KiB. The 128 KiB
[menu sheet](../theme-design.md#context-menu-backgrounds) follows it and
ends before `0x0fc000`. Including both screen buffers, the renderer
reserves **1,008 KiB**. This leaves **1,040 KiB outside these allocations**
in a 2 MiB planning budget. These numbers describe the layout. They do
not measure free system memory.

The 32 KiB command list, 128 KiB shared font and 128 KiB cover occupy main RAM.
Add 469 KiB for the retained tab files. Those four allocations total
757 KiB before the [Japanese font data](../japanese.md#memory-and-limits),
original SDK patterns, descriptors, color table,
code and decoder workspace. Each temporary 16 KiB icon copy is released
before loading the tab files.

## Switching from Browse to Now Playing

Follow [select_backgrounds](#select_backgrounds) on the first draw after pressing R.

```mermaid
sequenceDiagram
    participant C as Main thread
    participant G as Graphics Engine
    participant D as LCD
    Note over G,D: The last swap finished drawing Browse
    C->>G: R opens Now Playing, copy 256 and 61 rows
    Note over D: Still displaying the finished list
    C->>G: Synchronize copies and flush old texture samples
    C->>G: Draw header from B, body and footer from A
    G-->>C: Frame complete
    C->>D: Present at vertical blank
    C->>G: Pause, draw from the same pages without copies
```

## One frame from Pause to the LCD

Suppose B is visible when you pause. Once the player reports Paused,
[main](../003-now-playing.md#main) draws a new header and changes the
Cross action to Resume. Three opaque backgrounds cover every LCD row.
The GE draws the unchanged cover again from RAM. A separate clear is
needed only when those backgrounds are unavailable.

```mermaid
sequenceDiagram
    participant C as CPU
    participant G as Graphics Engine
    participant D as Display
    Note over G,D: LCD reads B while A is hidden
    C->>G: Begin the command list in RAM
    C->>G: Cover visible A with the header, body and footer
    C->>G: Draw cover, text, keys and meters
    C->>G: End the list
    G-->>C: Drawing into A has finished
    C->>D: Queue A for the next refresh
    D-->>C: Vertical blank begins
    Note over G,D: LCD reads A and B is safe to reuse
```

The two waits protect different things. [finish_list](#finish_list)
lets the CPU reuse command and source memory safely. The wait in
[framebuffer_swap_buffers](#framebuffer_swap_buffers) lets the old
visible buffer become the next drawing target. If nothing visible
changes, main waits for the next refresh without submitting another
frame. If the list fills up mid-frame, [reserve_draw](#reserve_draw)
starts another list on the same drawing target without presenting it.

## Source and destination formats

The source format belongs to the **read**. The framebuffer format
belongs to the **write**. Today the player already mixes formats.

```mermaid
flowchart LR
    cover["Cover or background • RGB565"] --> opaque["Use the sampled color"]
    font["Font • RGBA4444"] --> tint["Tint the dots and skip clear pixels"]
    icon["Icons • RGBA4444"] --> blend["Blend edges with the existing color"]
    solid["Rectangle • two corners"] --> fill["Fill with one color"]
    opaque --> dest["Back buffer • RGB565"]
    tint --> dest
    blend --> dest
    fill --> dest
```

In [bind_page](#bind_page), `sceGuTexMode` describes the source.
In [framebuffer_init](#framebuffer_init), `sceGuDrawBuffer` describes
the destination. A half-transparent blue edge over white gives a light
blue pixel. Once the GE computes that color, it can store the result
even in a destination with no alpha bits. The font uses a simpler test
because its dots are either completely clear or completely opaque.

### Moving Classic to 16 bits

The same startup loop fills A and B. Each uses half its previous space.
The original 21 drawings kept their 32 × 20 cells. Two spare slots
hold [folder states](../theme-design.md#selectable-icons).
The final 20-row space in A holds two notes side by side. Each sheet
uses columns 0 through 19 of rows 240 through 249 for one MP3 badge. These four pictures occupy
2 × 16 × 20 × 2 + 2 × 20 × 10 × 2 = 2,080 bytes of existing space.

| Property | Previous Classic | Current Classic |
| --- | ---: | ---: |
| Visible framebuffer format | RGBA8888 | RGB565 |
| Icon source format | RGBA8888 | RGBA4444 |
| Bytes in a stored screen row | 2,048 | 1,024 |
| Bytes in one hidden row | 128 | 64 |
| Two icon sheets inside the margins | 64 KiB | 32 KiB |
| Two whole framebuffers | 1,088 KiB | 544 KiB |
| Outside both buffers in 2 MiB | 960 KiB | 1,504 KiB |

Both formats use two bytes per pixel. The GPU can step down 512
positions to read the next icon row, just as it steps down 512 to
write the next screen row. Reading the icon as RGB565 would turn
opacity bits into color. Instead [bind_page](#bind_page) selects
RGBA4444 and enables blending only for the icons.

The [theme author](../theme-design.md#choose-icon-edges) chooses how
to use the 16 available opacity levels. Classic now keeps some
partial opacity to smooth the outline while retaining a solid center. The final screen
has 32 possible red values, 64 green and 32 blue. A smooth gradient
can show steps where nearby shades become the same color. Dithering
is off for this test. Check the silver header and round keys in the
[hardware review](../003-playback-tests.md#classic-icon-checks).

## `src/lib/graphics/framebuffer.c`

### [`prepare_font`](../../src/lib/graphics/framebuffer.c#L320)

The font describes each letter with eight rows of eight on/off dots. Expand
a lit dot to white and an unlit dot to transparent. That gives the graphics
chip an image it can draw in any color.

The outer loop chooses one of 256 characters. The middle loop picks a row of
that character. The inner loop picks a dot. We do this once at startup.
Later the word Play needs four rectangles from the finished image, with no
need to build P, l, a and y again.

<details>
<summary>Read the full function</summary>

```c
static void prepare_font(void) {
	/* The grid is 16 letters across and 16 down. Each cell holds 8 × 8
	 * dots. The top left of A is one cell right and four cells down.
	 *
	 *   code 65 = 4 × 16 + 1      Source in the 128 × 128 quadrant
	 *                             u = 0     8      16
	 *                     v = 32     ┌──────┬──────┬──────┐
	 *                                │  @   │  A   │  B   │ ...
	 *                         40     └──────┴──────┴──────┘
	 *
	 * framebuffer_text() uses this same grid when it picks a letter.
	 * Walk the 256 codes in order. For A, division gives row 4,
	 * remainder gives column 1 and multiplication by eight gives
	 * the first dot at (8, 32). */
	for (int code = 0; code < 256; ++code) {
		int left = (code % 16) * GLYPH_SIZE;
		int top = (code / 16) * GLYPH_SIZE;
		/* Read eight rows for this letter, from the top down. Each byte holds
		 * all eight dots of one row. Multiplying the character number by eight
		 * skips the patterns for all the earlier characters. */
		for (int y = 0; y < GLYPH_SIZE; ++y) {
			unsigned char bits = msx[code * GLYPH_SIZE + y];
			/* The first dot uses bit 0x80. Move that bit one place to the right
			 * for each x until all eight have been tested. Use 0xffff for a white
			 * dot and zero for a hole. The row number times FONT_SIDE skips all
			 * earlier rows in the big picture. */
			for (int x = 0; x < GLYPH_SIZE; ++x) {
				font[(top + y) * FONT_SIDE + left + x] = (bits & (0x80 >> x)) ? 0xffff : 0;
			}
		}
	}
	/* The CPU can keep new colors in its fast local memory, called a cache.
	 * Write those colors back to RAM now so the graphics chip sees the
	 * finished letters on its first read. */
	sceKernelDcacheWritebackRange(font, sizeof(font));
}
```

</details>

### [`finish_list`](../../src/lib/graphics/framebuffer.c#L367)

There are two separate events. First the CPU finishes writing all the
instructions. Then the graphics chip finishes reading them and drawing.
Replacing a cover between those events could make part of the new album
appear in the old picture. Only after the second call can we safely reuse
that memory.

<details>
<summary>Read the full function</summary>

```c
static void finish_list(void) {
	/* Finish adds the end marker. Sync waits for the graphics chip to reach
	 * it. Only after that wait may we overwrite the commands array. */
	sceGuFinish();
	sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
}
```

</details>

### [`read_atlas`](../../src/lib/graphics/framebuffer.c#L388)

Imagine a truncated button file with 16,383 bytes. The last pixel
needs two complete bytes. The read falls short, so we close the file,
free the copy and return NULL. A file with an extra byte also fails.
For a valid file, the CPU sends its latest writes to main memory so
the graphics chip can read those same colors.

<details>
<summary>Read the full function</summary>

```c
static unsigned char *read_atlas(const char *path, size_t bytes) {
	/* A cache read and its fallback share one aligned allocation.
	 * Partial cache data is never visible to the graphics chip. */
	unsigned char *packed = memalign(64, bytes);
	/* No storage means this page must use the ordinary fallback. */
	if (!packed) return NULL;
	int complete = theme_cache_load(path, packed, bytes);
	/* A fresh installation or damaged sheet can still draw Classic. */
	if (!complete) {
		FILE *file = fopen(path, "rb");
		/* Leave complete at zero when the original is missing too. */
		if (file) {
			complete = fread(packed, 1, bytes, file) == bytes &&
			           fgetc(file) == EOF && !ferror(file);
			fclose(file);
		}
	}
	/* Never upload an incomplete image. free(NULL) is safe too. */
	if (!complete) {
		free(packed);
		return NULL;
	}
	/* The GE reads main RAM. Push any new bytes still in the CPU cache
	 * out to that memory before handing the caller the source address. */
	sceKernelDcacheWritebackRange(packed, bytes);
	return packed;
}
```

</details>

### [`upload_page`](../../src/lib/graphics/framebuffer.c#L439)

For buttons, row 1 begins 64 bytes after row 0 in the file and 1,024
bytes later in video memory. Passing both row lengths in pixels lets
one GPU copy skip the visible screen each time. Only the two permanent
icon sheets take this path. The function waits for the GE before
freeing the only temporary copy. If reading fails, it leaves just this
page unavailable and returns to the loader.

<details>
<summary>Read the full function</summary>

```c
static void upload_page(const char *path, TexturePage *page, unsigned char *destination, unsigned char *packed) {
	/* Width counts the pixels in each file row. Using stride here would
	 * ask for 512 pixels per icon row and reject a valid 16 KiB file. */
	const size_t bytes = page->width * page->height * PIXEL_BYTES;
	/* Live replacements already came from the worker. Never reopen
	 * their files from the main loop. */
	if (!packed && path) packed = read_atlas(path, bytes);
	/* One bad icon file affects only its own page. load_theme still tries
	 * the remaining files, and the screen can use its normal fallback. */
	if (!packed) return;
	framebuffer_begin_frame();
	/* Both pointers start at the desired pixel, so both origins are
	 * (0, 0). The two distances between rows count pixels, not bytes. */
	sceGuCopyImage(formats[page->format], 0, 0, page->width, page->height,
	               page->width, packed, 0, 0, page->stride, destination);
	/* Synchronize texture access and wait for the chip to finish the
	 * transfer. Only then may we free the source and publish the page. */
	sceGuTexSync();
	finish_list();
	free(packed);
	page->pixels = destination;
}
```

</details>

### [`load_theme`](../../src/lib/graphics/framebuffer.c#L482)

Follow [the eight files](../theme-design.md#one-file-per-vram-page).
Only the icon sheets go to VRAM at startup. The renderer keeps the
palette and the background rows in main RAM. It fills the reserved VRAM
pages when [the first screen draws](#select_backgrounds). If the last
player file is short, the loader releases the first player file too.
A NULL first source means the entire tab needs the built-in fills.
Browse is independent and can still display the theme.

<details>
<summary>Read the full function</summary>

```c
static void load_theme(void) {
	/* A byte pointer makes every offset below count bytes. The first
	 * hidden pixel is 480 × 2 = 960 bytes from either buffer's start. */
	unsigned char *vram = sceGeEdramGetAddr();
	unsigned char *margin = vram + PSP_SCREEN_WIDTH * PIXEL_BYTES;
	upload_page("themes/classic/buttons.rgba4444", &icon_pages[0], margin, NULL);
	upload_page("themes/classic/symbols.rgba4444", &icon_pages[1], margin + FRAME_BYTES, NULL);

	/* Reserve two fixed destinations. They acquire their first pixels
	 * only when select_backgrounds queues the corresponding transfers. */
	unsigned char *base = vram + 2 * FRAME_BYTES;
	background_pages[0].pixels = base;
	background_pages[1].pixels = base + LARGE_ROWS * ROW_BYTES;
	/* Tab changes can overwrite both background pages. Keep the badges
	 * beyond the last reserved row, including the unused rows of B. */
	upload_page("themes/classic/formats.rgba4444", &icon_pages[2],
	            base + (LARGE_ROWS + SMALL_ROWS) * ROW_BYTES, NULL);
	palette = (unsigned int *)read_atlas("themes/classic/colors.rgba8888", sizeof(defaults));

	/* Visit every tab, even if an earlier one had a damaged file. */
	for (size_t i = 0; i < TAB_COUNT; ++i) {
		BackgroundTab *tab = tabs[i];
		/* The menu starts just past the 64 × 128 badge sheet. Upload
		 * once, then skip the retained copies used for tab switches. */
		if (tab == &tab_MENU) {
			unsigned char *after_badges = base + (LARGE_ROWS + SMALL_ROWS) * ROW_BYTES
			                              + BADGE_WIDTH * BADGE_ROWS * PIXEL_BYTES;
			upload_page(tab->path[0], &menu_page, after_badges, NULL);
			continue;
		}
		/* Read A then B, stopping after the last required page. A zero
		 * row count means this tab has no artwork on that page. */
		for (int page = 0; page < PAGE_COUNT && tab->rows[page]; ++page) {
			tab->source[page] = read_atlas(tab->path[page], tab->rows[page] * ROW_BYTES);
			/* A is required for every tab. If either read fails, release
			 * any successful A and leave it NULL to signal fallback.
			 * Skip all remaining reads for this tab only. */
			if (!tab->source[page]) {
				free(tab->source[0]);
				tab->source[0] = NULL;
				break;
			}
		}
	}
}
```

</details>

### [`reserve_draw`](../../src/lib/graphics/framebuffer.c#L579)

The list holds both the instructions and the coordinates they use. Check how
much space is left while the drawing is still in one piece. If it may not
fit, let the graphics chip finish this list, then continue in a fresh list
on the same screen image. The listener never sees a half-drawn frame.

<details>
<summary>Read the full function</summary>

```c
static void reserve_draw(void) {
	/* sceGuCheckList() reports bytes already used. With a 32 KiB list and 4
	 * KiB set aside for one draw, any use above 28 KiB means we should start
	 * a fresh list. Keep drawing the same picture afterwards. */
	if (sceGuCheckList() > LIST_BYTES - DRAW_RESERVE) {
		finish_list();
		framebuffer_begin_frame();
	}
}
```

</details>

### [`framebuffer_rgb`](../../src/lib/graphics/framebuffer.c#L603)

Think of four spaces of eight bits each in one integer. Red sits at the
right, then green, then blue. The last space is filled with 255 for a fully
opaque color. Red at full strength with no green or blue therefore gives
`0xff0000ff` in a drawing command. The visible RGB565 word for that
red is `0x001f`. A screen pixel only needs the final color.

<details>
<summary>Read the full function</summary>

```c
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue) {
	/* Make each color an unsigned number before moving its bits. Eight bits
	 * make one byte, so << 8 moves green by one byte and << 16 moves blue by
	 * two. The vertical bars combine these separate positions. */
	return 0xff000000u | ((unsigned int)blue << 16) | ((unsigned int)green << 8) | red;
}
```

</details>

### [`framebuffer_begin_frame`](../../src/lib/graphics/framebuffer.c#L618)

The CPU and the graphics chip can work at the same time. As the CPU adds
commands, the chip can begin following them. Forget which picture we used in
the previous list so the first image in this one always tells the chip where
to read.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_begin_frame(void) {
	/* One list can start drawing before the CPU finishes writing it.
	 *
	 *   CPU appends commands → 32 KiB list in RAM → GE reads commands
	 *                                                     ↓
	 *   LCD reads the front buffer            GE fills the back buffer
	 *
	 * If reserve_draw() restarts the list, we keep the same back
	 * buffer. Beginning a list alone never clears or presents pixels. */
	/* GU_DIRECT lets the GE start work while we build the rest of the list.
	 * The first textured draw must bind its page even after a list restart. */
	sceGuStart(GU_DIRECT, commands);
	bound_page = NULL;
}
```

</details>

### [`framebuffer_init`](../../src/lib/graphics/framebuffer.c#L645)

Each image occupies 512 slots per row times 272 rows times two bytes. The
first begins at byte zero of video memory. The second begins 278,528 bytes
later. We paint both black before enabling the display so the very first
exchange cannot reveal leftover colors.

The remaining settings tell the chip where drawing is allowed, how to select
colors from an image and how to let a background show through it. Later
frames can reuse these choices.

After the full clears, [load_theme](#load_theme) fills the two margins.
Any later clear across all 512 columns would also erase the button art.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_init(void) {
	/* Prepare the letters once. The two (void *) values here are offsets
	 * into video memory as required by the PSP library. Zero selects the
	 * first area for drawing and FRAME_BYTES selects the second for display. */
	prepare_font();
	sceGuInit();
	framebuffer_begin_frame();
	/* First frame, with positions relative to the start of VRAM
	 *
	 *   GE  → draw at offset 0           A   512 places per row
	 *   LCD ← show at offset FRAME_BYTES B   480 visible out of 512
	 *
	 * GU_PSM_5650 means RGB565 with zero bits for opacity. bind_page()
	 * separately tells the GE how to read each source texture. */
	sceGuDrawBuffer(GU_PSM_5650, (void *)0, PSP_FRAMEBUFFER_WIDTH);
	sceGuDispBuffer(PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, (void *)FRAME_BYTES, PSP_FRAMEBUFFER_WIDTH);

	/* A scissor rectangle limits where the chip is allowed to draw. During
	 * initialization include the 32 extra columns in each row so even the
	 * hidden part starts with known values. */
	sceGuScissor(0, 0, PSP_FRAMEBUFFER_WIDTH, PSP_SCREEN_HEIGHT);
	sceGuEnable(GU_SCISSOR_TEST);
	/* RGB565 devotes all 16 bits to color. Writing black sets every
	 * bit to zero, including the future margins. With no separate
	 * opacity bits there is no stencil value to initialize. */
	/* Start at buffer one, then clear buffer zero. The signed index
	 * reaches minus one after two iterations, leaving buffer zero as the
	 * first draw target. */
	for (int index = 1; index >= 0; --index) {
		sceGuDrawBufferList(GU_PSM_5650, (void *)(index * FRAME_BYTES), PSP_FRAMEBUFFER_WIDTH);
		framebuffer_fill_rect(0, 0, PSP_FRAMEBUFFER_WIDTH, PSP_SCREEN_HEIGHT, 0xff000000);
	}

	/* From now on draw only on the visible 480 columns. Disable distance
	 * comparisons because we decide what appears on top by drawing it last.
	 * NEAREST keeps a letter's edges sharp and CLAMP prevents a read near
	 * the edge from wrapping around to the opposite side. */
	sceGuScissor(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT);
	sceGuDisable(GU_DEPTH_TEST);
	sceGuTexFilter(GU_NEAREST, GU_NEAREST);
	sceGuTexWrap(GU_CLAMP, GU_CLAMP);
	/* With the alpha test on, skip pixels whose opacity is zero. With
	 * blending on, use the image's opacity to decide how much of the image
	 * and how much of the existing background to keep. */
	sceGuAlphaFunc(GU_GREATER, 0, 0xff);
	/* For a translucent icon edge, the source alpha is its opacity.
	 * These settings take effect when bind_page() turns blending on.
	 *
	 *    4/15 blue edge + 11/15 white already drawn →  pale blue
	 *    0/15 blue edge + 15/15 white already drawn →  white
	 *
	 * The font uses a separate yes/no test for its dots. The cover
	 * is opaque. Neither needs the color mixture above. */
	sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
	finish_list();
	/* Both full-width clears have finished. Every later clear and draw
	 * is clipped to the visible 480 columns, protecting the atlas. */
	load_theme();

	/* Queue later swaps for vertical blank to prevent mid-scan tearing. */
	guSwapBuffersBehaviour(PSP_DISPLAY_SETBUF_NEXTFRAME);
	sceGuDisplay(GU_TRUE);
}
```

</details>

### [`framebuffer_swap_buffers`](../../src/lib/graphics/framebuffer.c#L720)

The LCD reads the screen a row at a time. Changing pictures halfway down can
leave the top of one and the bottom of another visible together. Let the
chip finish its drawing, ask the PSP to exchange the pictures and wait for
the gap between refreshes. That gap is called vertical blank.
While typing, [let the PSP draw the keyboard](../playlist-menu.md#playlist_menu_overlay)
after the player finishes drawing and before requesting the swap.

<details>
<summary>Read the full function</summary>

The GE must finish before the frame can be presented. The queued swap
takes effect at vertical blank. The CPU waits until then before reusing
the previous front buffer. This preserves the LCD timing fix from the
[original hardware check](../001-development-tools/navigation-review.md#preventing-partial-frames-on-the-psp-3000).

```c
void framebuffer_swap_buffers(FrameOverlay overlay) {
	/* Take the first swap as an example. The drawing must finish
	 * before A is safe to show. The display must also stop reading B
	 * before B is safe to draw into.
	 *
	 *   finish_list()       request swap       vertical blank
	 *        ↓                    ↓                  ↓
	 *   A complete           A queued           LCD reads A
	 *   LCD reads B          LCD reads B        B can be reused
	 *
	 * Only the roles exchange. No 272 KiB image has to be copied. */
	/* finish_list protects the instructions and textures from early reuse.
	 * Swap chooses the new display image. Waiting for vertical blank lets
	 * the LCD switch before we draw over the old one. */
	finish_list();
	/* Let a system dialog add its own graphics to the completed frame.
	 * A plain swap during HOLD must leave the screen completely black. */
	if (overlay) overlay();
	sceGuSwapBuffers();
	sceDisplayWaitVblankStart();
}
```

</details>

### [`framebuffer_shutdown`](../../src/lib/graphics/framebuffer.c#L750)

Main stops drawing first. Every frame ends with a swap that waits for any
remaining graphics work. The GE can no longer read a tab's source,
so shutdown can release all three background files and the palette.
The empty Browse B slot holds NULL and is safe to free. The screen
buffers, icon margins and shared destinations use fixed VRAM addresses.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_shutdown(void) {
	/* No list remains open between frames, including an exit while idle. */
	sceGuTerm();
	/* Forget borrowed addresses before releasing any owned memory. */
	resident = NULL;
	theme_colors = defaults;
	free(palette);
	palette = NULL;
	/* Visit each tab once. Both slots exist even if only A was used. */
	for (size_t i = 0; i < TAB_COUNT; ++i) {
		/* Release A and B in order. free(NULL) also covers a missing
		 * file or unused B. Clear each address before the next slot. */
		for (int page = 0; page < PAGE_COUNT; ++page) {
			free(tabs[i]->source[page]);
			tabs[i]->source[page] = NULL;
		}
	}
}
```

</details>

### [`framebuffer_clear`](../../src/lib/graphics/framebuffer.c#L779)

If a new screen has much less text than the previous one, uncovered letters
could still be in the drawing buffer. A clear gives every visible pixel a
known starting color in one graphics operation. The regular clear ends
at x = 480. In this SDK the fast 16-bit variant issues strips 64 pixels
wide. Seven strips cover 448 columns and an eighth extends to 512.
We keep the regular clear and the 480-column clip so later frames can
still read the keys in columns 480 through 511.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_clear(unsigned int color) {
	/* Use the regular GE clear with the visible scissor. A fast
	 * 16-bit clear works in 64-pixel strips. Its eighth strip would
	 * extend past our last visible pixel into the icon sheet.
	 *
	 *   x = 0            448       480        512
	 *       [ screen ... ][32 more][keep icons]
	 *
	 * The GU still takes a full color command. The GE stores the
	 * result as RGB565 when it writes the drawing buffer. */
	reserve_draw();
	sceGuClearColor(color);
	sceGuClear(GU_COLOR_BUFFER_BIT);
}
```

</details>

### [`framebuffer_fill_rect`](../../src/lib/graphics/framebuffer.c#L808)

During HOLD, the last rectangle covers the visible 480 × 272 pixels.
Its opacity is 112 out of 255, leaving about 56% of the picture.
The ordinary progress bar uses opacity 255 and keeps its solid color.

For a bar at (10, 20) with width 3 and height 2, the two corners are (10,
20) and (13, 22). The far edge is where drawing stops. The filled columns
are 10, 11 and 12. The PSP can fill this entire area given just those two
corners.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_fill_rect(int x, int y, int width, int height, unsigned int color) {
	/* Skip empty bars, especially progress and volume at zero. */
	if (width <= 0 || height <= 0) {
		return;
	}

	/* sceGuGetMemory sets aside room in this command list for both corners.
	 * A local array inside this function could disappear before the graphics
	 * chip finished reading it. */
	reserve_draw();
	Position *vertices = sceGuGetMemory(2 * sizeof(Position));
	/* For the blue Cross button in Now Playing the two corners are
	 *
	 *   (279,159) ┌─────────────────────────┐
	 *             │     108 × 30 pixels     │
	 *             └─────────────────────────┘ (387,189)
	 *
	 * The GE fills columns 279 through 386 and rows 159 through 188.
	 * The far corner is the stopping point, just outside the fill. */
	vertices[0] = (Position){x, y, 0};
	vertices[1] = (Position){x + width, y + height, 0};

	/* No picture supplies this color. Forget the last picture so the
	 * next one will enable its texture and choose its own blending. */
	bound_page = NULL;
	sceGuDisable(GU_TEXTURE_2D);
	/* Shifting right 24 places isolates the opacity byte. Keep ordinary
	 * bars solid. A translucent black overlay lets the tab show through. */
	if ((color >> 24) == 255) sceGuDisable(GU_BLEND);
	/* The mix selected at startup uses the new color's opacity. */
	else sceGuEnable(GU_BLEND);
	sceGuDisable(GU_ALPHA_TEST);
	sceGuColor(color);
	sceGuDrawArray(GU_SPRITES, GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, vertices);
}
```

</details>

### [`bind_page`](../../src/lib/graphics/framebuffer.c#L860)

Drawing a line of text uses many small areas of the same font picture. The
chip can keep using that picture until we switch to a different one. A
switch to the cover changes two things. The chip must find a different array
of colors, and it must stop applying the previous letter color to them.

The font leaves holes around the letters. The cover is fully opaque. A key
edge can be partly transparent. Set up these three cases here so earlier
drawings cannot change the appearance of later ones.

The Classic pages are the first case where width and stride differ.
Starting from column 480, sampling 32 pixels reaches the row end.
Advancing 512 pixels from that same start reaches column 480 on the
next row. Using 32 for both would read the next row's visible screen.

<details>
<summary>Read the full function</summary>

```c
static void bind_page(const TexturePage *page) {
	/* The chip is already looking at the right page if these addresses
	 * match. Changing the letter or the position only changes the corners,
	 * so there is no need to repeat the setup. */
	if (bound_page == page) {
		return;
	}

	/* Both formats use two bytes. The GE needs to know whether
	 * four bits represent opacity. For icons the GE samples only
	 * 32 columns but advances 512 pixels to find the next row. */
	bound_page = page;
	sceGuEnable(GU_TEXTURE_2D);
	/* For a key, page->pixels points at the first hidden column.
	 *
	 *   Texture coordinates        Physical framebuffer columns
	 *       u = 0 ... 31              x = 480 ... 511
	 *   v = 0 [32 colors]         [visible row 0][32 colors]
	 *   v = 1 [32 colors]         [visible row 1][32 colors]
	 *
	 * Mode selects the source pixel format. Level zero is the
	 * original page. No smaller copies or rearranged rows are used. */
	sceGuTexMode(formats[page->format], 0, 0, GU_FALSE);
	sceGuTexImage(0, page->width, page->height, page->stride, page->pixels);

	/* Reset both opacity modes so a previous page cannot affect this one. */
	sceGuDisable(GU_BLEND);
	sceGuDisable(GU_ALPHA_TEST);
	/* The font needs to keep the requested text color and discard the
	 * clear space around each letter. */
	if (page == &font_page) {
		/* White times the requested text color gives that same color.
		 * Transparent dots fail the alpha test and leave the background alone. */
		sceGuEnable(GU_ALPHA_TEST);
		sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
	} else {
		/* Image pages already contain the desired colors. Restore direct
		 * sampling so the preceding text color cannot tint a cover. */
		sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
		/* RGBA4444 icons can have translucent edges. The RGB565
		 * backgrounds and cover replace the destination directly. */
		if (page->format == TEXTURE_RGBA4444) {
			sceGuEnable(GU_BLEND);
		}
	}
}
```

</details>

### [`write_sprite`](../../src/lib/graphics/framebuffer.c#L921)

A sprite is a rectangle the graphics chip draws from a picture. Suppose a
letter starts at (8, 32) in the font and should appear at (100, 20). The
first corner holds both of those positions. Adding the same width and height
to both gives the opposite corner and keeps the letter at its original size.

<details>
<summary>Read the full function</summary>

```c
static void write_sprite(SpriteVertex *pair, int x, int y, const TextureRegion *region) {
	/* Circle in the footer uses slot 1, the second cell on sheet A.
	 * Both pairs below travel in the same draw command.
	 *
	 *   vertex     (u, v) in sheet A       (x, y) in the back buffer
	 *     0             (0, 20)      ───→        (7, 251)
	 *     1            (32, 40)      ───→       (39, 271)
	 *
	 * The two 32 × 20 rectangles match in size. z stays zero for 2D. */
	/* The far edges are just past the last visible pixel. For an eight-pixel
	 * letter starting at x = 100, use 108 here. That draws columns 100
	 * through 107. */
	pair[0] = (SpriteVertex){region->u, region->v, x, y, 0};
	pair[1] = (SpriteVertex){region->u + region->width, region->v + region->height,
	                         x + region->width, y + region->height, 0};
}
```

</details>

### [`framebuffer_draw_region`](../../src/lib/graphics/framebuffer.c#L954)

A 168-pixel cover becomes five strips 32 pixels wide and a last strip eight
pixels wide. Each strip uses two corners, so this draw needs twelve corners
in all. The chip can read small neighboring parts of the picture
efficiently, and we still send all the strips together.

Follow offset through the loop. We move the reading position and the drawing
position right by the same distance. Moving only one would repeat a strip or
draw over the previous one. Before drawing, only accept the two formats
listed in [texture.h](../../src/lib/graphics/texture.h). An invalid format
would index past the two entries in the graphics chip setup table.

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
	/* Check both dimensions and the far edges before deriving any vertex.
	 * A bad crop could sample padding or extend beyond the page.
	 * The format is also an index into bind_page's two-entry table.
	 * Casting to unsigned catches negative numbers too. Skip the draw
	 * before an invalid index could select an unknown format. */
	if (!region->width || !region->height || page->stride > 512 || page->height > 512 ||
	    page->width > page->stride || (unsigned)page->format > TEXTURE_RGBA4444 ||
	    region->u + region->width > page->width || region->v + region->height > page->height) {
		return;
	}

	/* Use strips up to 32 pixels wide. Add 31 before dividing by 32 to round
	 * up when any part of a strip remains. Multiply by two because the
	 * graphics chip needs two corners per strip. */
	reserve_draw();
	bind_page(page);
	const int strip = 32;
	/* At 168 pixels wide, the cover needs six pairs of corners.
	 *
	 *   u   0     32    64    96    128   160 168
	 *       ├─────┼─────┼─────┼─────┼─────┼──┤
	 *          32    32    32    32    32   8
	 *
	 * An icon fits exactly one pair. count measures vertices, so
	 * this gives twelve for a cover or two for an icon. */
	int count = 2 * ((region->width + strip - 1) / strip);
	SpriteVertex *vertices = sceGuGetMemory(count * sizeof(SpriteVertex));
	/* Each sprite occupies two vertices. Step by two until all pairs are
	 * written. The remaining width below shortens the final pair when
	 * needed. */
	for (int i = 0; i < count; i += 2) {
		/* i counts corners, so i / 2 counts strips already drawn. Move both the
		 * source and the screen by that many strip widths. slice is a copy of
		 * the rectangle, letting us change its width without damaging the
		 * original. */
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

### [`select_backgrounds`](../../src/lib/graphics/framebuffer.c#L1021)

Start with a visible Browse list. R chooses the Now Playing header.
Page A currently contains list rows, so the GE must copy the body and
controls to A and the header and button to B. It finishes both copies
and discards old cached samples before reading a new background.
The visible list remains safe because the LCD reads the finished frame.

Pause now. The owner matches `resident`, so the function skips both
copies. If one player file was short at startup, the first pointer
is NULL. The caller draws all player backgrounds with built-in fills.
Browse still owns the previous texture contents in that case.

<details>
<summary>Read the full function</summary>

```c
static int select_backgrounds(const BackgroundTab *tab) {
	/* A live repair can deliver the two player sheets on different turns. Restore
	 * readable labels before the screen paints its white fallback.
	 * Leave resident alone because no VRAM was overwritten. */
	if (!tab->source[0] || (tab->rows[1] && !tab->source[1])) {
		theme_colors = defaults;
		return 0;
	}
	/* Restore this tab's labels even when coming back from a fallback.
	 * A missing palette keeps Classic's built-in colors. */
	theme_colors = palette ? palette : defaults;
	/* Scrolling and clock changes reuse the exact same source pixels. */
	if (resident == tab) return 1;

	/* Reserve space for both transfers and the cache commands. The next
	 * draw also checks its own space before it writes any vertices. */
	reserve_draw();
	/* Advance from A to B. Stop after the last populated source, so
	 * Browse copies only its 152 rows and never touches page B. */
	for (int i = 0; i < PAGE_COUNT && tab->rows[i]; ++i) {
		const TexturePage *page = &background_pages[i];
		/* Both origins are (0, 0). The transfer height can be 61 even
		 * though the GE must sample B as a 64-row power-of-two page.
		 *
		 *    RAM rows [0,61)  →  B [0,61)    [61,64) untouched
		 *    step 512 pixels     step 512 pixels on both sides
		 */
		sceGuCopyImage(GU_PSM_5650, 0, 0, page->width, tab->rows[i],
		               page->stride, tab->source[i], 0, 0, page->stride, page->pixels);
	}
	/* The GE must wait for the copies and discard any cached samples
	 * from the previous tab at these same addresses. Forget the last
	 * binding too. The next sprite will explicitly select A or B. */
	sceGuTexSync();
	sceGuTexFlush();
	bound_page = NULL;
	resident = tab;
	/* Later commands in this list can now use either new page. */
	return 1;
}
```

</details>

### [`framebuffer_background`](../../src/lib/graphics/framebuffer.c#L1081)

When the highlight moves from slot zero to slot one, the destination
changes from row 51 to row 71. Both draws start at row zero of the same
RGB565 texture. The chip reads fifteen strips of 32 pixels across.
A whole image goes through [framebuffer_strip](../theme-design.md#framebuffer_strip)
with offset zero. A missing page returns zero, so the caller can draw a
plain fallback. For a smaller
region, try the volume track. Its source starts at (0, 251) in page A. Drawing
it at (390, 206) covers LCD columns 390 through 449 and five rows.

<details>
<summary>Read the full function</summary>

```c
int framebuffer_background(ThemeBackground background, int x, int y) {
	/* A corrupt identifier must never index the table, even to get its width. */
	if ((unsigned)background >= BACKGROUND_COUNT) return 0;
	/* Starting at zero and taking the full width gives exactly one copy. */
	return framebuffer_strip(background, x, y, 0, backgrounds[background].region.width);
}
```

</details>

### [`framebuffer_icon`](../../src/lib/graphics/framebuffer.c#L1158)

Look up Circle in the shared map. Its page is zero and its first pixel
is 20 rows down the button page. At center (23, 261) its
32 by 20 cell starts at (7, 251) in the footer. Swapping screens
changes neither the page nor that source rectangle. If loading failed
the same call puts a short label at the center instead. For a folder,
Browse chooses row 200 or 220 on page B. Both use the same anchor and
their own colors. A missing sheet shows `Dir` in either case.

Try highlighting the song in the second visible row. Its center is
(44, 81). The selected note starts at column 16 of the sheet and
column 44 − 8 = 36 of the LCD. A missing note leaves a gap. A missing
badge uses the letters MP3.

With the atlas absent, a folder can still say Dir or Car. The icon
map holds the address of the field in the dictionary. After switching
languages that address stays valid while the letters there change.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_icon(ThemeIcon icon, int x, int y) {
	/* Follow the two independent lookups for the footer's Circle key.
	 *
	 *   ICON_CIRCLE → sheet A, source (0, 20), size (32, 20)
	 *   center (23, 261) minus half of (32, 20) → target (7, 251)
	 *
	 * The page is fixed even when the target alternates between A
	 * and B. The transparent edges let the gray footer show through. */
	/* Converting to unsigned also moves a negative index past the end. */
	if ((unsigned)icon >= ICON_COUNT) return;
	/* The selected rectangle borrows its sheet. A failed load leaves
	 * that sheet's pixel address empty while the others still work. */
	const TextureRegion *cell = &icons[icon].region;
	/* With no atlas, center the short key name in the same space.
	 * The icon map holds an address in ui. After a language change
	 * the same address supplies new letters, even without an atlas.
	 * A decorative icon has an empty label and draws nothing. */
	if (!cell->page->pixels) {
		const char *label = icons[icon].label;
		framebuffer_text(x - (int)strlen(label) * GLYPH_STEP / 2,
		                 y - GLYPH_SIZE / 2, label, 0xff392817);
		/* No texture can be sampled for this key. */
		return;
	}
	/* Use this drawing's dimensions. A note centered at x = 44 starts
	 * at 44 - 8 = 36. Using half the sheet width would put it at 28
	 * on top of a three-digit song number. The GE reads the crop directly. */
	framebuffer_draw_region(x - cell->width / 2, y - cell->height / 2, cell);
}
```

</details>

```mermaid
flowchart LR
    cursor{Highlighted?}
    cursor -->|Yes| selected["Note A at 16,220 and badge B at 0,240"]
    cursor -->|No| normal["Note A at 0,220 and badge A at 0,240"]
    selected --> gpu["GE reads both rectangles"]
    normal --> gpu
    gpu --> row["LCD row with number, note, name and badge"]
```

### [`framebuffer_text`](../../src/lib/graphics/framebuffer.c#L1271)

First find how many complete characters fit before the right edge. Then make
two corners for each one. For the word Play that is eight corners. Each pair
picks a different part of the font picture and a different place on the
screen. The chip can draw all four letters with one command.

The text itself can be a temporary C string. Before returning, we have
already recorded everything the chip needs to draw each letter.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_text(int x, int y, const char *text, unsigned int color) {
	/* Count whole letters only. Each is eight pixels wide but advances
	 * seven pixels. Limiting the scan also bounds vertex storage. */
	int length = 0;
	/* Test for the zero byte that ends the text. Also check whether the next
	 * eight-pixel letter fits. Advance length one byte at a time while both
	 * checks pass. */
	while (text[length] && x + length * GLYPH_STEP + GLYPH_SIZE <= PSP_SCREEN_WIDTH) {
		++length;
	}
	/* An empty or fully clipped string needs neither a texture binding nor
	 * space in the list. */
	if (!length) {
		return;
	}

	reserve_draw();
	/* Adjacent labels can keep using the same font page. */
	bind_page(&font_page);

	/* Each character needs two corners. Reserve all their memory at once so
	 * the graphics chip can read a single continuous sequence. */
	SpriteVertex *vertices = sceGuGetMemory(2 * length * sizeof(SpriteVertex));
	/* With x = 100 the word Play advances seven pixels per letter.
	 *
	 *   letter       P        l        a        y
	 *   screen x    100      107      114      121
	 *   corners     0,1      2,3      4,5      6,7
	 *
	 * Each cell is eight pixels wide. Adjacent cells share one column,
	 * where transparent dots leave the underlying pixels untouched. */
	/* Read exactly the characters that fit. Convert each byte to an unsigned
	 * number from 0 to 255. Division and remainder find the row and column
	 * of its letter in the grid we built in prepare_font(). */
	for (int i = 0; i < length; ++i) {
		unsigned char code = text[i];
		int u = (code % 16) * GLYPH_SIZE;
		int v = (code / 16) * GLYPH_SIZE;
		/* The first character uses corners 0 and 1. The next uses 2 and 3. That
		 * is why the address starts at 2 times i. Move x seven screen pixels
		 * right for the next character. */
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

### [`framebuffer_tab_header`](../../src/lib/graphics/framebuffer.c#L1473)

Follow the underline from Now Playing to Playlist. The player header in
page B stores the gray style on the left and the selected style on the
right. The GPU draws the left half at x = 0 and x = 240. It then copies
100 columns starting at texture column 240 to LCD column 140. This covers
the old underline completely. Browse uses its own page with the two
styles reversed. A missing page returns zero so the [bar](../003-now-playing.md#tab_bar_render)
can draw solid colors instead.

<details>
<summary>Read the full function</summary>

```c
int framebuffer_tab_header(ThemeBackground header, int left, int width) {
	/* Other regions can be narrower than the 480 pixels used below.
	 * Reject them before looking up their page or changing the palette. */
	if (header != BACKGROUND_BROWSE_TABS && header != BACKGROUND_NOW_PLAYING_HEADER) return 0;
	/* Check width first so subtracting it cannot overflow. Reject a
	 * crop outside either the source half or the visible display. */
	if (width < 1 || width > 240 || left < 0 || left > 480 - width) return 0;
	/* A missing page must never show the previous tab's image. */
	if (!select_backgrounds(backgrounds[header].owner)) return 0;

	/* Copy only the region description on the stack. Keep its vertical
	 * offset and height so Browse still starts at texture row 40 and
	 * the player keeps its four padding rows below the underline. */
	TextureRegion strip = backgrounds[header].region;
	strip.u = header == BACKGROUND_BROWSE_TABS ? 240 : 0;
	strip.width = 240;
	framebuffer_draw_region(0, 0, &strip);
	framebuffer_draw_region(240, 0, &strip);
	/* Switch to the opposite half. The draw calls have already copied
	 * the previous coordinates into the GPU command list. */
	strip.u = 240 - strip.u;
	strip.width = width;
	framebuffer_draw_region(left, 0, &strip);
	/* The caller can draw labels and the rest of this page now. */
	return 1;
}
```

</details>

### [`framebuffer_button`](../../src/lib/graphics/framebuffer.c#L1235)

Swap the player buttons and Circle moves into the blue control. The slot stays put. If a wide shoulder key moves between two arrows, its short dictionary label fits the same space.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_button(ControlRole role, int x, int y) {
	ControlButton button = controls_button(role);
	/* The tabs and menu prompts have at least 32 pixels to spare.
	 * Adjacent direction prompts have centers just 19 pixels apart. */
	int wide = role == NAV_TAB_LEFT || role == NAV_TAB_RIGHT || role == NAV_CONTEXT ||
	           role == PLAYER_TAB_LEFT || role == PLAYER_TAB_RIGHT || role == PLAYER_CONTEXT;
	/* Use local short names where a full button would cover a neighbor. */
	if (button == BUTTON_START || (!wide && (button == BUTTON_SELECT ||
	                                      button == BUTTON_L || button == BUTTON_R))) {
		const char *label = button == BUTTON_START ? ui.icon_start : icons[pictures[button]].label;
		/* The center action sits on blue. Use its theme text color there. */
		unsigned int color = theme_colors[role == PLAYER_PLAY_PAUSE ? COLOR_PLAYER_BUTTON : COLOR_BROWSE_INK];
		framebuffer_text(x - (int)strlen(label) * GLYPH_STEP / 2, y - GLYPH_SIZE / 2, label, color);
		return;
	}
	/* The original call also handles a missing theme with a short label. */
	framebuffer_icon(pictures[button], x, y);
}
```

</details>

### [`framebuffer_binding`](../../src/lib/graphics/framebuffer.c#L1211)

Use the same theme artwork as the prompts. The wider Settings column can fit SELECT. START uses the dictionary and the selected row ink so it remains legible over blue.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_binding(ControlRole role, int x, int y, unsigned int color) {
    ControlButton button = controls_button(role);
    /* Only draw an atlas cell if the theme supplies one for this button. */
    if (button == BUTTON_START || !icons[pictures[button]].region.page->pixels) {
        const char *name = button == BUTTON_START ? ui.bind_start : icons[pictures[button]].label;
        framebuffer_text(x - (int)strlen(name) * GLYPH_STEP / 2, y - GLYPH_SIZE / 2, name, color);
    } else {
        /* Reuse the same positions and textures as the footer icons. */
        framebuffer_icon(pictures[button], x, y);
    }
}
```

</details>
