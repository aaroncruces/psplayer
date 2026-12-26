/**
 * @file framebuffer.c
 * @brief Draw the player's screens with the PSP graphics chip.
 *
 * When the listener presses Pause, the LCD must keep showing a complete
 * picture while we prepare the new one. We use two areas of video memory,
 * each large enough for one screen. Such an area is a framebuffer. One is on
 * display and the other is where we draw. After the picture is complete we
 * exchange their roles.
 *
 * Each screen row ends with 32 columns the LCD never sees. Once the
 * initial black fill finishes, load_icons() puts buttons in the first
 * buffer's margin and playback symbols in the second. Swapping the
 * displayed picture never moves those two strips. Normal draws stop
 * at column 479, leaving both strips available through shutdown.
 *
 * Who draws the pixels? The CPU describes what to draw. It might ask for a
 * blue rectangle between two corners or a letter from a stored image. The
 * PSP Graphics Engine (GE) follows those instructions and writes the colors
 * into video memory. Calls beginning with sceGu use the PSP graphics library
 * to build those instructions.
 *
 * Follow one frame from framebuffer_begin_frame() through the screen's
 * drawing calls to framebuffer_swap_buffers(). Drawing calls can return
 * while the GE is still working. finish_list() is where we wait before using
 * the same memory for something else.
 */
#include "framebuffer.h"

#include <pspdisplay.h>
#include <pspge.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>

/* In video memory, called VRAM, these addresses count bytes from the
 * beginning. One screen image needs all 512 slots in each row, including
 * the 32 off screen. Each slot is four bytes. */
#define FRAME_BYTES (PSP_FRAMEBUFFER_WIDTH * PSP_SCREEN_HEIGHT * 4)

/* Reserve 32 KiB for instructions and corner positions. Allow 4 KiB of
 * free space before starting a draw, enough even for the longest line of
 * 68 characters. commands holds integers, so divide the byte count by the
 * size of one integer to count the array elements. */
#define LIST_BYTES (32 * 1024)
#define DRAW_RESERVE 4096
static unsigned int commands[LIST_BYTES / sizeof(unsigned int)] __attribute__((aligned(64)));

/* msx is the set of dot patterns supplied by the PSP development kit. The
 * finished grid has 16 letters across and 16 down, each eight dots
 * square. It is 128 pixels on a side. Moving seven pixels per letter
 * keeps the labels close together. */
extern unsigned char msx[256 * 8];
#define FONT_SIDE 128
#define GLYPH_SIZE 8
#define GLYPH_STEP 7
static unsigned short font[FONT_SIDE * FONT_SIDE] __attribute__((aligned(64)));

/* A vertex describes one corner. The chip expects the location in the
 * stored image (u, v) first and its position on screen (x, y, z)
 * afterwards. We draw flat shapes, so z is always zero. */
typedef struct sprite_vertex {
	unsigned short u, v; /**< Source column and row in texels. */
	short x, y, z;       /**< LCD coordinates in pixels. Depth stays zero. */
} SpriteVertex;

/* A solid rectangle needs only the position fields. */
typedef struct position {
	short x, y, z; /**< Screen corner in pixels and an unused depth. */
} Position;

/* Reuse the same page binding for consecutive elements, including labels.
 * Page owners keep their addresses stable through the end of each frame. */
static const TexturePage font_page = {font, FONT_SIDE, FONT_SIDE, FONT_SIDE, TEXTURE_RGBA4444};
static const TexturePage *bound_page;

/* The GE accepts a power of two for a texture height. Store 256 of
 * the 272 rows. The last 16 stay black, outside both texture pages. */
enum { ICON_WIDTH = 32, ICON_HEIGHT = 20, PAGE_ROWS = 256, ICON_PAGES = 2 };
_Static_assert(PSP_FRAMEBUFFER_WIDTH - PSP_SCREEN_WIDTH == ICON_WIDTH &&
               PAGE_ROWS <= PSP_SCREEN_HEIGHT, "Icons must fit the hidden columns");

/* The descriptors stay in RAM. Their pixels live inside VRAM. A NULL
 * address selects the text fallback if the startup read failed. */
static TexturePage icon_pages[ICON_PAGES];
/* Include the same rows as the enum in framebuffer.h. The name chooses
 * a table entry, and row 3, for example, begins at source y = 60. */
static const struct {
	unsigned char page, row;
	const char *label;
} icons[ICON_COUNT] = {
#define ICON(name, page, row, label) [ICON_##name] = {page, row, label},
#include "themes/classic/icons.def"
#undef ICON
};

/**
 * @brief Turn the PSP's tiny letter patterns into one picture of all the
 *        characters.
 *
 * The font describes each letter with eight rows of eight on/off dots.
 * Expand a lit dot to white and an unlit dot to transparent. That gives the
 * graphics chip an image it can draw in any color.
 *
 * The outer loop chooses one of 256 characters. The middle loop picks a row
 * of that character. The inner loop picks a dot. We do this once at startup.
 * Later the word Play needs four rectangles from the finished image, with no
 * need to build P, l, a and y again.
 */
static void prepare_font(void) {
	/* Choose one character at a time. For A the code is 65. Dividing by 16
	 * gives grid row 4 and the remainder is column 1. Multiplying by eight
	 * puts the top left dot at (8, 32). */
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

/**
 * @brief Tell the graphics chip that our instructions are complete, then
 *        wait for it to finish.
 *
 * There are two separate events. First the CPU finishes writing all the
 * instructions. Then the graphics chip finishes reading them and drawing.
 * Replacing a cover between those events could make part of the new album
 * appear in the old picture. Only after the second call can we safely reuse
 * that memory.
 */
static void finish_list(void) {
	/* Finish adds the end marker. Sync waits for the graphics chip to reach
	 * it. Only after that wait may we overwrite the commands array. */
	sceGuFinish();
	sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
}

/**
 * @brief Put two tightly packed sheets into the unused ends of screen rows.
 *
 * A file row holds 32 colors. Its destination starts at column 480 of
 * a 512-color row. The GE copies those 32 colors, skips the next visible
 * screen row and continues at column 480 again. A plain copy of the
 * entire sheet would overwrite the visible part of the screen.
 *
 * Call once after clearing both buffers. Keep the temporary file bytes
 * alive until the chip finishes reading them. If the file is absent or
 * has the wrong size, both pages stay unavailable and buttons use text.
 */
static void load_icons(void) {
	/* One four-byte color per hidden pixel. Align the temporary copy
	 * to a 64-byte CPU cache line so the GE can safely read both sheets. */
	const size_t page_bytes = ICON_WIDTH * PAGE_ROWS * 4;
	const size_t bytes = ICON_PAGES * page_bytes;
	FILE *file = fopen("themes/classic/icons.rgba8888", "rb");
	/* A standalone EBOOT can still play music without the theme folder. */
	if (!file) return;
	unsigned char *packed = memalign(64, bytes);
	/* Check for one extra byte as well as a short read. With no memory,
	 * short-circuit evaluation skips the read and reaches the same cleanup. */
	int complete = packed && fread(packed, 1, bytes, file) == bytes &&
	               fgetc(file) == EOF && !ferror(file);
	fclose(file);
	/* Never publish one good sheet beside a partial second one. */
	if (complete) {
		/* Flush the CPU's latest bytes to RAM before issuing GPU copies.
		 * Unlike draw-buffer offsets, copy and texture addresses include
		 * the base address of the PSP's video memory. */
		sceKernelDcacheWritebackRange(packed, bytes);
		unsigned char *vram = sceGeEdramGetAddr();
		framebuffer_begin_frame();
		/* Advance one complete framebuffer per page. Only the starting
		 * address changes when moving from buttons to media symbols. */
		for (int i = 0; i < ICON_PAGES; ++i) {
			unsigned char *margin = vram + i * FRAME_BYTES + PSP_SCREEN_WIDTH * 4;
			sceGuCopyImage(GU_PSM_8888, 0, 0, ICON_WIDTH, PAGE_ROWS,
			               ICON_WIDTH, packed + i * page_bytes,
			               0, 0, PSP_FRAMEBUFFER_WIDTH, margin);
			icon_pages[i] = (TexturePage){margin, ICON_WIDTH, PAGE_ROWS,
			                               PSP_FRAMEBUFFER_WIDTH, TEXTURE_RGBA8888};
		}
		/* Finish transfers before sampling either page or freeing the
		 * source. The two pages keep only addresses inside video memory. */
		sceGuTexSync();
		finish_list();
	}
	/* free(NULL) is safe when the temporary allocation failed. */
	free(packed);
}

/**
 * @brief Make room for the next drawing before writing any of it.
 *
 * The list holds both the instructions and the coordinates they use. Check
 * how much space is left while the drawing is still in one piece. If it may
 * not fit, let the graphics chip finish this list, then continue in a fresh
 * list on the same screen image. The listener never sees a half-drawn frame.
 */
static void reserve_draw(void) {
	/* sceGuCheckList() reports bytes already used. With a 32 KiB list and 4
	 * KiB set aside for one draw, any use above 28 KiB means we should start
	 * a fresh list. Keep drawing the same picture afterwards. */
	if (sceGuCheckList() > LIST_BYTES - DRAW_RESERVE) {
		finish_list();
		framebuffer_begin_frame();
	}
}

/**
 * @brief Combine red, green and blue into a single screen color.
 *
 * Think of four spaces of eight bits each in one integer. Red sits at the
 * right, then green, then blue. The last space is filled with 255 for a
 * fully opaque color. Red at full strength with no green or blue therefore
 * gives 0xff0000ff.
 *
 * @param red Low byte intensity.
 * @param green Second byte intensity.
 * @param blue Third byte intensity.
 * @return Opaque color with alpha in the high byte.
 */
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue) {
	/* Make each color an unsigned number before moving its bits. Eight bits
	 * make one byte, so << 8 moves green by one byte and << 16 moves blue by
	 * two. The vertical bars combine these separate positions. */
	return 0xff000000u | ((unsigned int)blue << 16) | ((unsigned int)green << 8) | red;
}

/**
 * @brief Start recording instructions for a new screen image.
 *
 * The CPU and the graphics chip can work at the same time. As the CPU adds
 * commands, the chip can begin following them. Forget which picture we used
 * in the previous list so the first image in this one always tells the chip
 * where to read.
 */
void framebuffer_begin_frame(void) {
	/* GU_DIRECT lets the GE start work while we build the rest of the list.
	 * The first textured draw must bind its page even after a list restart. */
	sceGuStart(GU_DIRECT, commands);
	bound_page = NULL;
}

/**
 * @brief Set up two screen images and prepare the font for the first draw.
 *
 * Each image occupies 512 slots per row times 272 rows times four bytes. The
 * first begins at byte zero of video memory. The second begins 557,056 bytes
 * later. We paint both black before enabling the display so the very first
 * exchange cannot reveal leftover colors.
 *
 * The remaining settings tell the chip where drawing is allowed, how to
 * select colors from an image and how to let a background show through it.
 * Later frames can reuse these choices.
 */
void framebuffer_init(void) {
	/* Prepare the letters once. The two (void *) values here are offsets
	 * into video memory as required by the PSP library. Zero selects the
	 * first area for drawing and FRAME_BYTES selects the second for display. */
	prepare_font();
	sceGuInit();
	framebuffer_begin_frame();
	sceGuDrawBuffer(GU_PSM_8888, (void *)0, PSP_FRAMEBUFFER_WIDTH);
	sceGuDispBuffer(PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, (void *)FRAME_BYTES, PSP_FRAMEBUFFER_WIDTH);

	/* A scissor rectangle limits where the chip is allowed to draw. During
	 * initialization include the 32 extra columns in each row so even the
	 * hidden part starts with known values. */
	sceGuScissor(0, 0, PSP_FRAMEBUFFER_WIDTH, PSP_SCREEN_HEIGHT);
	sceGuEnable(GU_SCISSOR_TEST);
	/* The upper byte of a screen color doubles as a stencil, a value the
	 * chip can write separately. Use that feature just for startup. Always
	 * write 255 there so both images start fully opaque, then turn it off
	 * below. */
	sceGuEnable(GU_STENCIL_TEST);
	sceGuStencilFunc(GU_ALWAYS, 255, 0xff);
	sceGuStencilOp(GU_KEEP, GU_KEEP, GU_REPLACE);
	/* Start at buffer one, then clear buffer zero. The signed index
	 * reaches minus one after two iterations, leaving buffer zero as the
	 * first draw target. */
	for (int index = 1; index >= 0; --index) {
		sceGuDrawBufferList(GU_PSM_8888, (void *)(index * FRAME_BYTES), PSP_FRAMEBUFFER_WIDTH);
		framebuffer_fill_rect(0, 0, PSP_FRAMEBUFFER_WIDTH, PSP_SCREEN_HEIGHT, 0xff000000);
	}
	sceGuDisable(GU_STENCIL_TEST);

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
	sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
	finish_list();
	/* Both full-width clears have finished. Every later clear and draw
	 * is clipped to the visible 480 columns, protecting the atlas. */
	load_icons();

	/* Queue later swaps for vertical blank to prevent mid-scan tearing. */
	guSwapBuffersBehaviour(PSP_DISPLAY_SETBUF_NEXTFRAME);
	sceGuDisplay(GU_TRUE);
}

/**
 * @brief Show the completed picture at the start of the next screen refresh.
 *
 * The LCD reads the screen a row at a time. Changing pictures halfway down
 * can leave the top of one and the bottom of another visible together. Let
 * the chip finish its drawing, ask the PSP to exchange the pictures and wait
 * for the gap between refreshes. That gap is called vertical blank.
 */
void framebuffer_swap_buffers(void) {
	/* finish_list protects the instructions and textures from early reuse.
	 * Swap chooses the new display image. Waiting for vertical blank lets
	 * the LCD switch before we draw over the old one. */
	finish_list();
	sceGuSwapBuffers();
	sceDisplayWaitVblankStart();
}

/**
 * @brief Close the graphics library after the last picture is complete.
 *
 * Main stops drawing first. Every frame ends with a swap that waits for any
 * remaining graphics work. That is why we can close the library here and
 * then let main free the theme pictures without a drawing command still
 * using them.
 */
void framebuffer_shutdown(void) {
	/* No list remains open between frames, including an exit while idle. */
	sceGuTerm();
}

/**
 * @brief Paint the visible screen one solid color.
 *
 * If a new screen has much less text than the previous one, uncovered
 * letters could still be in the drawing buffer. A clear gives every visible
 * pixel a known starting color in one graphics operation. Draw the new
 * content afterwards.
 *
 * @param color Background color, as returned by framebuffer_rgb().
 */
void framebuffer_clear(unsigned int color) {
	/* Clear just the color. A screen using four bytes per pixel also has a
	 * stencil byte, set up during initialization. It can stay as it is. */
	reserve_draw();
	sceGuClearColor(color);
	sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);
}

/**
 * @brief Draw a filled rectangle from a position, width, height and color.
 *
 * For a bar at (10, 20) with width 3 and height 2, the two corners are (10,
 * 20) and (13, 22). The far edge is where drawing stops. The filled columns
 * are 10, 11 and 12. The PSP can fill this entire area given just those two
 * corners.
 *
 * @param x Left screen edge in pixels.
 * @param y Top screen edge in pixels.
 * @param width Horizontal extent in pixels.
 * @param height Vertical extent in pixels.
 * @param color Color of the rectangle, as returned by framebuffer_rgb().
 */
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
	vertices[0] = (Position){x, y, 0};
	vertices[1] = (Position){x + width, y + height, 0};

	/* The previous draw might have been a picture with transparent areas.
	 * Turn those settings off for a solid shape. Clear bound_page as well so
	 * the next picture knows it must enable texture drawing again. */
	bound_page = NULL;
	sceGuDisable(GU_TEXTURE_2D);
	sceGuDisable(GU_BLEND);
	sceGuDisable(GU_ALPHA_TEST);
	sceGuColor(color);
	sceGuDrawArray(GU_SPRITES, GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, vertices);
}

/**
 * @brief Tell the graphics chip which stored picture to read and how to use
 *        its colors.
 *
 * Drawing a line of text uses many small areas of the same font picture. The
 * chip can keep using that picture until we switch to a different one. A
 * switch to the cover changes two things. The chip must find a different
 * array of colors, and it must stop applying the previous letter color to
 * them.
 *
 * The font leaves holes around the letters. The cover is fully opaque. A
 * menu overlay can be partly transparent. Set up these three cases here so
 * earlier drawings cannot change the appearance of later ones.
 *
 * @param page Loaded page whose record and pixels survive the current list.
 */
static void bind_page(const TexturePage *page) {
	/* The chip is already looking at the right page if these addresses
	 * match. Changing the letter or the position only changes the corners,
	 * so there is no need to repeat the setup. */
	if (bound_page == page) {
		return;
	}

	/* Match each format to the GE's spelling. A font pixel takes two
	 * bytes and an icon pixel takes four. For icons the GE samples only
	 * 32 columns but advances 512 pixels to find the next row. */
	bound_page = page;
	static const int formats[] = {
		[TEXTURE_RGB565] = GU_PSM_5650, [TEXTURE_RGBA4444] = GU_PSM_4444,
		[TEXTURE_RGBA8888] = GU_PSM_8888
	};
	sceGuEnable(GU_TEXTURE_2D);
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
		/* Both RGBA formats can have translucent edges. The opaque
		 * RGB565 cover can replace the destination color directly. */
		if (page->format != TEXTURE_RGB565) {
			sceGuEnable(GU_BLEND);
		}
	}
}

/**
 * @brief Pair two corners of a stored image with two corners on the LCD.
 *
 * A sprite is a rectangle the graphics chip draws from a picture. Suppose a
 * letter starts at (8, 32) in the font and should appear at (100, 20). The
 * first corner holds both of those positions. Adding the same width and
 * height to both gives the opposite corner and keeps the letter at its
 * original size.
 *
 * @param pair Space for two vertices inside the active command list.
 * @param x Left LCD coordinate in pixels.
 * @param y Top LCD coordinate in pixels.
 * @param region Source rectangle on the currently bound texture page.
 */
static void write_sprite(SpriteVertex *pair, int x, int y, const TextureRegion *region) {
	/* The far edges are just past the last visible pixel. For an eight-pixel
	 * letter starting at x = 100, use 108 here. That draws columns 100
	 * through 107. */
	pair[0] = (SpriteVertex){region->u, region->v, x, y, 0};
	pair[1] = (SpriteVertex){region->u + region->width, region->v + region->height,
	                         x + region->width, y + region->height, 0};
}

/**
 * @brief Copy a chosen rectangle of a stored picture onto the screen.
 *
 * A 168-pixel cover becomes five strips 32 pixels wide and a last strip
 * eight pixels wide. Each strip uses two corners, so this draw needs twelve
 * corners in all. The chip can read small neighboring parts of the picture
 * efficiently, and we still send all the strips together.
 *
 * Follow offset through the loop. We move the reading position and the
 * drawing position right by the same distance. Moving only one would repeat
 * a strip or draw over the previous one.
 *
 * @param x Left LCD coordinate in pixels.
 * @param y Top LCD coordinate in pixels.
 * @param region Borrowed source rectangle, or NULL for a missing asset.
 */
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
	 * A bad crop could sample padding or extend beyond the page. */
	if (!region->width || !region->height || page->stride > 512 || page->height > 512 ||
	    page->width > page->stride || (unsigned)page->format > TEXTURE_RGBA8888 ||
	    region->u + region->width > page->width || region->v + region->height > page->height) {
		return;
	}

	/* Use strips up to 32 pixels wide. Add 31 before dividing by 32 to round
	 * up when any part of a strip remains. Multiply by two because the
	 * graphics chip needs two corners per strip. */
	reserve_draw();
	bind_page(page);
	const int strip = 32;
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

/**
 * @brief Place one button or symbol by its center, regardless of which buffer is visible.
 *
 * The map gives each symbol a fixed physical page. The Cross key always
 * comes from the first margin, even while we draw into that same buffer.
 * A cell includes clear pixels so differently shaped keys share a baseline.
 *
 * @param icon Index in the shared packing map.
 * @param x Horizontal center in LCD pixels.
 * @param y Vertical center in LCD pixels.
 */
void framebuffer_icon(ThemeIcon icon, int x, int y) {
	/* Converting to unsigned also moves a negative index past the end. */
	if ((unsigned)icon >= ICON_COUNT) return;
	const TexturePage *page = &icon_pages[icons[icon].page];
	/* With no atlas, center the short key name in the same space.
	 * A decorative icon has an empty label and draws nothing. */
	if (!page->pixels) {
		const char *label = icons[icon].label;
		framebuffer_text(x - (int)strlen(label) * GLYPH_STEP / 2,
		                 y - GLYPH_SIZE / 2, label, 0xff392817);
		/* No texture can be sampled for this key. */
		return;
	}
	/* The row number counts whole icons. Multiply by their height
	 * to locate the first source pixel, then center the destination. */
	TextureRegion cell = {page, 0, icons[icon].row * ICON_HEIGHT, ICON_WIDTH, ICON_HEIGHT};
	framebuffer_draw_region(x - ICON_WIDTH / 2, y - ICON_HEIGHT / 2, &cell);
}

/**
 * @brief Draw a line of text using the shared picture of letters.
 *
 * First find how many complete characters fit before the right edge. Then
 * make two corners for each one. For the word Play that is eight corners.
 * Each pair picks a different part of the font picture and a different place
 * on the screen. The chip can draw all four letters with one command.
 *
 * The text itself can be a temporary C string. Before returning, we have
 * already recorded everything the chip needs to draw each letter.
 *
 * @param x Nonnegative starting column on the LCD.
 * @param y Top row of the letters on screen.
 * @param text Line of text ending in a zero byte. The font uses one byte per
 *        letter.
 * @param color Color of the letters, as returned by framebuffer_rgb().
 */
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
