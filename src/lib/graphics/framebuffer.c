/**
 * @file
 * @brief Submit the UI thread's 2D sprites to the PSP Graphics Engine (GE).
 *
 * The GE owns pixel writes. The CPU builds one list at a time and waits for
 * completion before reusing its vertices or letting a loader replace pixels.
 * Textures and commands live in RAM. Only the two color buffers use VRAM.
 */
#include "framebuffer.h"

#include <pspdisplay.h>
#include <pspgu.h>
#include <pspkernel.h>

/* VRAM offsets count bytes. The second color buffer follows 272 padded
 * rows of 32-bit pixels. The 2D renderer has no depth buffer. */
#define FRAME_BYTES (PSP_FRAMEBUFFER_WIDTH * PSP_SCREEN_HEIGHT * 4)

/* The longest call emits 68 glyphs, each with two 10-byte vertices.
 * Reserve another 2 KiB for commands, alignment and the list terminator. */
#define LIST_BYTES (32 * 1024)
#define DRAW_RESERVE 4096
static unsigned int commands[LIST_BYTES / sizeof(unsigned int)] __attribute__((aligned(64)));

/* The SDK's debug font stores eight bytes per character, MSB on the left.
 * Arrange all 256 characters in a 16 by 16 grid of 8 by 8 cells. */
extern unsigned char msx[256 * 8];
#define FONT_SIDE 128
#define GLYPH_SIZE 8
#define GLYPH_STEP 7
static unsigned short font[FONT_SIDE * FONT_SIDE] __attribute__((aligned(64)));

/* In 2D mode the GE reads texture coordinates first, then screen position.
 * Each pair of opposite corners describes one axis-aligned sprite. */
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
static const TexturePage font_page = {font, FONT_SIDE, FONT_SIDE, TEXTURE_RGBA4444};
static const TexturePage *bound_page;

/**
 * @brief Expand the SDK font into a reusable transparent white texture once.
 */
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

/**
 * @brief End the active list and wait until the GE has consumed its data.
 */
static void finish_list(void) {
	/* Finish queues the ending commands. Sync makes reuse safe for the CPU. */
	sceGuFinish();
	sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
}

/**
 * @brief Reserve space for a whole primitive group before libGU appends it.
 */
static void reserve_draw(void) {
	/* sceGuCheckList reports bytes already used, including vertices.
	 * An unusually busy frame can continue on the same back buffer after
	 * the GE finishes this chunk. No display swap occurs here. */
	if (sceGuCheckList() > LIST_BYTES - DRAW_RESERVE) {
		finish_list();
		framebuffer_begin_frame();
	}
}

/**
 * @brief Pack three color channels for the GU's 8888 format.
 * @param red Low byte intensity.
 * @param green Second byte intensity.
 * @param blue Third byte intensity.
 * @return Opaque color with alpha in the high byte.
 */
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue) {
	/* Promote the bytes before shifting them into non-overlapping fields. */
	return 0xff000000u | ((unsigned int)blue << 16) | ((unsigned int)green << 8) | red;
}

/**
 * @brief Start a list on the current back buffer without allocating a frame.
 */
void framebuffer_begin_frame(void) {
	/* GU_DIRECT lets the GE start work while we build the rest of the list.
	 * The first textured draw must bind its page even after a list restart. */
	sceGuStart(GU_DIRECT, commands);
	bound_page = NULL;
}

/**
 * @brief Configure 2D drawing and initialize both color buffers before use.
 */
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

/**
 * @brief Present a completed back buffer and wait until the old front is free.
 */
void framebuffer_swap_buffers(void) {
	/* GE completion protects texture and list memory. Vertical blank protects
	 * the LCD scanout. Both must finish before we draw the next frame. */
	finish_list();
	sceGuSwapBuffers();
	sceDisplayWaitVblankStart();
}

/**
 * @brief Release libGU after the final synchronized frame.
 */
void framebuffer_shutdown(void) {
	/* No list remains open between frames, including an exit while idle. */
	sceGuTerm();
}

/**
 * @brief Clear the visible area with a GE color clear.
 * @param color Packed 8888 background color.
 */
void framebuffer_clear(unsigned int color) {
	/* Restrict writes to color channels. Stencil remains opaque. */
	reserve_draw();
	sceGuClearColor(color);
	sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);
}

/**
 * @brief Draw an untextured sprite clipped by the GE scissor.
 * @param x Left screen edge in pixels.
 * @param y Top screen edge in pixels.
 * @param width Horizontal extent in pixels.
 * @param height Vertical extent in pixels.
 * @param color Packed 8888 fill color.
 */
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

/**
 * @brief Bind a page once for adjacent elements and select its opacity rules.
 * @param page Loaded page whose record and pixels survive the current list.
 */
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

/**
 * @brief Write two opposing corners for a natural-size textured sprite.
 * @param pair Space for two vertices inside the active command list.
 * @param x Left LCD coordinate in pixels.
 * @param y Top LCD coordinate in pixels.
 * @param region Source rectangle on the currently bound texture page.
 */
static void write_sprite(SpriteVertex *pair, int x, int y, const TextureRegion *region) {
	/* The exclusive bottom-right edge advances by the same distance in
	 * texture and screen space, so the GPU never scales the selected area. */
	pair[0] = (SpriteVertex){region->u, region->v, x, y, 0};
	pair[1] = (SpriteVertex){region->u + region->width, region->v + region->height,
	                         x + region->width, y + region->height, 0};
}

/**
 * @brief Draw a region from a standalone texture or shared atlas.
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

/**
 * @brief Draw a line of tinted glyphs with one sprite batch.
 * @param x Nonnegative starting column on the LCD.
 * @param y Top row of the glyphs.
 * @param text Borrowed zero-terminated string of SDK character codes.
 * @param color Packed 8888 foreground color.
 */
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
