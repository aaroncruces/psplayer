/**
 * @file framebuffer.c
 * @brief Draw the player's screens with the PSP graphics chip.
 *
 * Startup prefers the chosen theme’s own verified cache. When the
 * worker hands main a replacement, framebuffer_install_theme swaps that
 * one sheet between frames. No drawing call decodes a PNG or opens a file.
 *
 * For a control hint, framebuffer_button() first looks up the physical
 * key from the live settings. Settings borrows the same sheet for its full-width button column.
 * When the listener presses Pause, the LCD must keep showing a complete
 * picture while we prepare the new one. For music labels we expand
 * just the Japanese letters we need into the free quadrants of the
 * font texture in main RAM. They stay valid through the last GPU read.
 * We use two areas of video memory,
 * each large enough for one screen. Such an area is a framebuffer. One is on
 * display and the other is where we draw. After the picture is complete we
 * exchange their roles.
 *
 * Each screen row ends with 32 columns the LCD never sees. Once the
 * initial black fill finishes, load_theme() puts keys and notes in the
 * first margin and playback and folder symbols in the second. Each
 * margin ends with MP3, CPU and AAC Main badges. The other formats
 * and speeds live beyond the shared backgrounds. Swapping the
 * displayed picture never moves any of these images. Normal draws stop
 * at column 479, leaving both strips available through shutdown.
 *
 * Press R in Settings for Now Playing. The LCD keeps showing the list while
 * the GE replaces the shared textures with the player header and body from
 * main RAM. The first background draw requests that copy. Later
 * draws on the same tab reuse the result, even across screen swaps.
 * START draws the menu from a separate page that stays in video memory.
 * Closing the menu simply draws the same tab again without the overlay.
 * Both tab layouts keep their original pixels in RAM until shutdown, so
 * returning to Browse needs no file access. If any part of a tab
 * failed to load, its screen uses the built-in fills and text colors.
 *
 * The LCD only needs the final color. Each visible pixel gets 5 bits
 * of red, 6 of green and 5 of blue (RGB565). A key needs opacity,
 * so its hidden pixels split the same 16 bits four ways (RGBA4444).
 * The fourth part tells the GE how much of the key to mix into the
 * background before writing the final RGB565 color. The packer
 * adjusts edge opacity once according to theme.ini. Classic keeps
 * a narrow transition around the outline of each button.
 *
 * @verbatim
 *   Main RAM                       Video RAM
 *   ┌───────────────────┐          ┌───────────────────┬─────────┐
 *   │ Commands + corners│──┐       │ A  480 × 272      │ keys    │
 *   │ Font and cover    │──┼─→ GE ─┤                   │         │
 *   └───────────────────┘  │       ├───────────────────┼─────────┤
 *     Tab artwork in RAM ──┘       │ B  480 × 272      │ symbols │
 *                                  ├───────────────────┴─────────┤
 *                                  │ Backgrounds for active tab  │
 *                                  │ Format and rate icons 16 KiB│
 *                                  └─────────────────────────────┘
 *   The GE writes one visible area. The LCD reads the other.
 * @endverbatim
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
#include "state/language.h"
#include "framebuffer.h"
#include "lib/music_text.h"

#include <pspdisplay.h>
#include <pspge.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>

/* A visible color and a hidden icon sample both occupy two bytes.
 * If their sizes ever differ, the copy stride and page layout must
 * change together. The GE measures both row lengths in pixels. */
#define PIXEL_BYTES 2

/* Offsets count bytes from the start of video memory. A row includes
 * the 32 off-screen places. Each of its 512 colors takes two bytes.
 *
 *     0x000000 ┌──────────────────────────────────┐
 *              │ A   512 × 272 × 2 = 272 KiB      │
 *     0x044000 ├──────────────────────────────────┤
 *              │ B   512 × 272 × 2 = 272 KiB      │
 *     0x088000 ├──────────────────────────────────┤
 *              │ Page A   512 × 256 × 2 = 256 KiB │
 *     0x0c8000 ├──────────────────────────────────┤
 *              │ Page B   512 ×  64 × 2 =  64 KiB │
 *     0x0d8000 ├──────────────────────────────────┤
 *              │ Badges    64 × 128 × 2 =  16 KiB │
 *     0x0dc000 ├──────────────────────────────────┤
 *              │ Menu     512 × 128 × 2 = 128 KiB │
 *     0x0fc000 ├──────────────────────────────────┤
 *              │ 1,040 KiB outside these areas    │
 *     0x200000 └──────────────────────────────────┘
 *
 * This is a 2 MiB planning budget. The last address is the first byte
 * beyond it. The first two icon sheets are inside the 272 KiB areas. */
#define FRAME_BYTES (PSP_FRAMEBUFFER_WIDTH * PSP_SCREEN_HEIGHT * PIXEL_BYTES)

/* Upload and drawing must agree about each page. These are the GE
 * names for the two pixel formats stored by the desktop packer. */
static const int formats[] = {
	[TEXTURE_RGB565] = GU_PSM_5650,
	[TEXTURE_RGBA4444] = GU_PSM_4444
};

/* The two background pages start after both framebuffers. A page
 * height must be a power of two. The files only need the rows we use.
 * Both strides are 512 pixels, so one stored row occupies 1 KiB. */
enum { LARGE_ROWS = 256, SMALL_ROWS = 64, PAGE_COUNT = 2 };
#define ROW_BYTES (PSP_FRAMEBUFFER_WIDTH * PIXEL_BYTES)
/* After the last shared background, one permanent badge sheet lives
 * at [0x0d8000, 0x0dc000). Each of its 128 rows takes 64 × 2 bytes. */
enum { BADGE_WIDTH = 64, BADGE_ROWS = 128 };
/* A menu can appear over any tab, including one still updating its
 * clock. Give its 328 visible columns a permanent 512-pixel stride.
 * [0x0dc000, 0x0fc000) holds 128 rows. No tab upload can overwrite it. */
enum { MENU_ROWS = 128 };
static TexturePage menu_page = {NULL, PSP_FRAMEBUFFER_WIDTH, MENU_ROWS,
                                PSP_FRAMEBUFFER_WIDTH, TEXTURE_RGB565};
_Static_assert(2 * FRAME_BYTES + (LARGE_ROWS + SMALL_ROWS + MENU_ROWS) * ROW_BYTES +
               BADGE_WIDTH * BADGE_ROWS * PIXEL_BYTES <= 2 * 1024 * 1024,
               "Classic must fit in 2 MiB of video memory");
static TexturePage background_pages[PAGE_COUNT] = {
	{NULL, PSP_FRAMEBUFFER_WIDTH, LARGE_ROWS, PSP_FRAMEBUFFER_WIDTH, TEXTURE_RGB565},
	{NULL, PSP_FRAMEBUFFER_WIDTH, SMALL_ROWS, PSP_FRAMEBUFFER_WIDTH, TEXTURE_RGB565}
};

/* The fallback words in colors.def keep labels readable on the fallback
 * screen. A valid tab can instead use the author's table from RAM.
 * Only the pointer changes on a switch. Icons keep their own colors. */
static const unsigned int defaults[COLOR_COUNT] = {
#define COLOR(name, fallback, digits) [COLOR_##name] = fallback,
#include "themes/classic/colors.def"
#undef COLOR
};
static unsigned int *palette;
const unsigned int *theme_colors = defaults;

/* A tab owns its files until shutdown. The two array positions match
 * pages A and B. A count of zero skips a page, as in Browse below.
 *
 *   Tab in RAM        A rows       B rows      First frame after a switch
 *   Browse            0..151       none        copy 152 KiB to A
 *   Menu              0..127       none        separate upload at startup
 *   Now Playing       0..255       0..60       copy 256 KiB to A, 61 to B
 *
 * Each inclusion of the map reads different fields. First, TAB turns
 * "browse" into two paths by joining neighboring strings. BACKGROUND
 * expands to nothing here. The last pass links each drawing to its
 * owner and to the shared destination. No image data lives in the map. */
typedef struct background_tab {
	const char *path[PAGE_COUNT];
	unsigned short rows[PAGE_COUNT];
	unsigned char *source[PAGE_COUNT];
} BackgroundTab;

/* The row counts become GE copy heights. Reject an oversized transfer
 * at compile time even when a build reuses already packed artwork. */
#define TAB(name, prefix, large, small) \
	_Static_assert((large) > 0 && (large) <= LARGE_ROWS && (small) >= 0 && (small) <= SMALL_ROWS, \
	               "Background rows must fit the destination pages"); \
	static BackgroundTab tab_##name = { \
		{"themes/classic/" prefix "_a.rgb565", "themes/classic/" prefix "_b.rgb565"}, \
		{large, small}, {NULL, NULL} \
	};
#define BACKGROUND(name, tab, page, left, top, width, height)
#include "themes/classic/backgrounds.def"
#undef TAB
#undef BACKGROUND

/* Iterate over the owners once at startup and once on exit. Deriving
 * the count from the array includes any future tab in both operations. */
static BackgroundTab *const tabs[] = {
#define TAB(name, prefix, large, small) &tab_##name,
#define BACKGROUND(name, tab, page, left, top, width, height)
#include "themes/classic/backgrounds.def"
#undef TAB
#undef BACKGROUND
};
#define TAB_COUNT (sizeof(tabs) / sizeof(tabs[0]))

/* The crop borrows its page. For example, the highlight and player
 * body both start at (0, 0) on A. The owner tells us which set of
 * pixels must be there before the GE reads the crop. */
static const struct {
	BackgroundTab *owner;
	TextureRegion region;
} backgrounds[BACKGROUND_COUNT] = {
#define TAB(name, prefix, large, small)
#define BACKGROUND(name, tab, page, left, top, width, height) \
	[BACKGROUND_##name] = {&tab_##tab, {&background_pages[page], left, top, width, height}},
#include "themes/classic/backgrounds.def"
#undef TAB
#undef BACKGROUND
};
/* NULL forces the first visible tab to upload even on a direct demo
 * launch. This tracks VRAM contents independently of the current menu. */
static const BackgroundTab *resident;

/* Reserve 32 KiB in main RAM for instructions and corner positions. Allow
 * 4 KiB free before starting a draw, enough even for the longest line of
 * 68 characters. commands holds integers, so divide the byte count by the
 * size of one integer to count the array elements. */
#define LIST_BYTES (32 * 1024)
#define DRAW_RESERVE 4096
static unsigned int commands[LIST_BYTES / sizeof(unsigned int)] __attribute__((aligned(64)));

/* msx is the set of dot patterns supplied by the PSP development kit. The
 * finished grid has 16 letters across and 16 down, each eight dots
 * square. It fills the first 128 by 128 quadrant of the shared page.
 * Moving seven pixels per letter
 * keeps the labels close together. */
extern unsigned char msx[256 * 8];
#define FONT_SIDE 256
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
enum { ICON_PAGE_WIDTH = 32, PAGE_ROWS = 256 };
_Static_assert(PSP_FRAMEBUFFER_WIDTH - PSP_SCREEN_WIDTH == ICON_PAGE_WIDTH &&
               PAGE_ROWS <= PSP_SCREEN_HEIGHT, "Icons must fit the hidden columns");

/* The descriptors stay in RAM. Their pixels live inside VRAM. A NULL
 * address selects the text fallback if the startup read failed. */
static TexturePage icon_pages[] = {
	{NULL, ICON_PAGE_WIDTH, PAGE_ROWS, PSP_FRAMEBUFFER_WIDTH, TEXTURE_RGBA4444}, /* A, keys */
	{NULL, ICON_PAGE_WIDTH, PAGE_ROWS, PSP_FRAMEBUFFER_WIDTH, TEXTURE_RGBA4444}, /* B, symbols */
	{NULL, BADGE_WIDTH, BADGE_ROWS, BADGE_WIDTH, TEXTURE_RGBA4444} /* independent */
};
/* Each name points to a source rectangle in one permanent sheet.
 * u measures columns from the left of each sheet, v measures rows
 * from its top. The LCD cannot see any of the sheets directly.
 *
 *    Page 2    0          20         40         60 64 (excluded)
 *      0..9    | FLAC     | WAV      | 44.1k    |  |
 *     10..19   | highlighted versions           |  |
 *     20..29   | 48k      | 48k sel  | AT1      |  |
 *     30..39   | WMA      | WMA sel  | AT3      |  |
 *     40..49   | AC3      | AC3 sel  | AT3 sel  |  |
 *     50..59   | AT3+     | AT3+ sel | AT1 sel  |  |
 *     60..69   | VORBIS [0,26) | sel [26,52) | free |
 *     70..79   | OPUS     | OPUS sel | FF  | FF sel |
 *     80..89   | HE-AAC1 [0,30) | sel [30,60) |free |
 *     90..99   | HE-AAC2 [0,30) | sel [30,60) |free |
 *    100..109  | MONO [0,20)   | sel [20,40) | free |
 *    110..119  | AAC-LC [0,26) | sel [26,52) | free |
 *    120..127  | free                               |
 *
 *      v           A, page 0                 B, page 1
 *             0        16        32     0                   32
 *             ┌──────────────────┐      ┌───────────────────┐
 *    0..119   │ Cross to Right   │      │ Play to Replay    │
 *  120..139   │ Up      │ Down   │      │ Headphones        │
 *  140..159   │ START            │      │ Speaker           │
 *  160..199   │ L then R         │      │ Lock then Mute    │
 *  200..219   │ Select           │      │ Folder            │
 *  220..239   │ Song    │Selected│      │ Folder selected   │
 *  240..249   │ MP3, 20 px │CPU │      │ MP3 sel    │CPU sel│
 *  250..255   │ AAC-MAIN         │      │ AAC-MAIN selected │
 *             └──────────────────┘      └───────────────────┘
 *  256..271   outside the two 32 × 256 textures, left black
 *
 * The right note starts at column 16. Its 16 pixels end just before
 * column 32. MP3 uses columns [0,20) on ten rows of each margin.
 * Store the page address once per region so drawing needs no search. */
static const struct {
	TextureRegion region; /* Borrows one icon page until shutdown. */
	const char *label;    /* Fixed field address. Language changes its contents. */
} icons[ICON_COUNT] = {
/* For SONG_SELECTED, ## joins ICON_ to the name. The initializer then
 * points at sheet A and selects the rectangle (16, 220) to (32, 240). */
#define ICON(name, page, u, v, width, height, label) \
	[ICON_##name] = {{&icon_pages[page], u, v, width, height}, label},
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
 * @brief Read a whole texture or text color table into aligned main RAM.
 *
 * A short background page could leave old colors in the selected row.
 * The theme reader uses Classic filenames to identify the matching
 * Dark Mode sheets too. It tries a verified cache first.
 * Read the expected byte count and check for one more byte to catch
 * oversized files too. Buttons can still work without a header. If
 * the backgrounds fail, their labels also use the Classic defaults.
 *
 * @param path Installed filename, borrowed only during this startup call.
 * @param bytes Exact size of the packed file including all padding.
 * @return Owned bytes, or NULL on failure. Free icons after upload and tab data at exit.
 */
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

/**
 * @brief Transfer one icon or menu file to its permanent place in VRAM.
 *
 * The file stores adjacent rows. A key sheet uses only 32 pixels at
 * the end of each screen row, so we tell the GE to advance 512 pixels
 * between writes. The separate badge sheet advances 64 pixels in
 * both the file and VRAM. Icons and the menu stay in the same place for the
 * entire run, so only their RAM copies can be freed immediately.
 *
 * @verbatim
 *   Buttons file in RAM            Column 480 of framebuffer A
 *   byte 0    [32 pixels]   ──→    destination + 0
 *   byte 64   [32 pixels]   ──→    destination + 1,024
 *   ...                            ...
 *   byte 16,384 (end)              rows 256 through 271 untouched
 * @endverbatim
 *
 * @param path Installed file to read once during startup, NULL for a replacement.
 * @param packed New aligned pixels to consume, NULL to read the startup file.
 * @param page Permanent descriptor with dimensions, format and row step.
 *             Its pixel pointer stays NULL if the transfer cannot start.
 * @param destination First pixel of this page inside video memory.
 */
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

/**
 * @brief Load icons now and keep each tab's background files for later draws.
 *
 * The first screen depends on the music files. Read the artwork once,
 * then let the first draw choose which tab the GE copies into VRAM.
 * A missing player header disables the player backgrounds as a group.
 * Browse can still use its own file and all three icon pages.
 *
 * @verbatim
 *   file                      RAM lifetime           VRAM offset
 *   buttons.rgba4444           until upload           0x0003c0
 *   symbols.rgba4444           until upload           0x0443c0
 *   browse_a.rgb565            152 KiB until exit     0x088000
 *   now_playing_a.rgb565       256 KiB until exit     0x088000
 *   now_playing_b.rgb565        61 KiB until exit     0x0c8000
 *   formats.rgba4444           16 KiB during upload   0x0d8000
 *   menu_a.rgb565             128 KiB during upload   0x0dc000
 *   colors.rgba8888            56 bytes until exit    CPU reads directly
 * @endverbatim
 */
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

/**
 * @brief Apply one finished sheet between frames, leaving the live song alone.
 *
 * Buttons use the hidden part of each framebuffer. The tab strips instead
 * live in RAM until their next draw. Replacing a strip clears resident so
 * even staying on the same tab refreshes its pixels. Main owns this call
 * after the worker signals DONE and before another frame starts.
 * @param sheet Output number identifying the exact destination.
 * @param packed Complete aligned image. This function takes ownership.
 */
void framebuffer_install_theme(ThemeSheet sheet, unsigned char *packed) {
	/* Text and overlay colors stay in RAM. Update the public pointer too
	 * so no caption can refer to memory that was just released. */
	if (sheet == THEME_COLORS) {
		free(palette);
		palette = (unsigned int *)packed;
		theme_colors = palette;
	} else if (sheet >= THEME_BROWSE && sheet <= THEME_HEADER) {
		/* Browse uses one sheet. Player uses A for the body, B for
		 * the header. No GPU work is outstanding between frames. */
		BackgroundTab *tab = sheet == THEME_BROWSE ? &tab_BROWSE : &tab_PLAYER;
		int page = sheet == THEME_HEADER;
		free(tab->source[page]);
		tab->source[page] = packed;
		resident = NULL;
	} else {
		/* Use the same permanent VRAM offsets as startup, even if
		 * the original file was missing and that page has no pointer. */
		unsigned char *vram = sceGeEdramGetAddr();
		unsigned char *formats_base = vram + 2 * FRAME_BYTES + (LARGE_ROWS + SMALL_ROWS) * ROW_BYTES;
		/* The menu starts just past the formats sheet. */
		if (sheet == THEME_MENU) {
			upload_page(NULL, &menu_page, formats_base + BADGE_WIDTH * BADGE_ROWS * PIXEL_BYTES, packed);
		} else {
			/* Buttons use margin A, symbols margin B. Formats sit
			 * beyond both tab pages. Upload frees the worker's copy. */
			unsigned char *margin = vram + PSP_SCREEN_WIDTH * PIXEL_BYTES;
			unsigned char *dest = sheet == THEME_FORMATS ? formats_base : margin + sheet * FRAME_BYTES;
			upload_page(NULL, &icon_pages[sheet], dest, packed);
		}
	}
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
 * gives 0xff0000ff in the command. When the GE draws that solid red
 * into the screen, only the low five bits are set (RGB565 value 0x001f).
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

/**
 * @brief Set up two screen images and prepare the font for the first draw.
 *
 * Each image occupies 512 slots per row times 272 rows times two bytes. The
 * first begins at byte zero of video memory. The second begins 278,528 bytes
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

/**
 * @brief Show the completed picture at the start of the next screen refresh.
 *
 * The LCD reads the screen a row at a time. Changing pictures halfway down
 * can leave the top of one and the bottom of another visible together. Let
 * the chip finish its drawing, ask the PSP to exchange the pictures and wait
 * for the gap between refreshes. That gap is called vertical blank.
 * The PSP keyboard can draw only after our command list has finished
 * and before we hand this frame to the LCD.
 * @param overlay Borrowed drawing function for this frame, or NULL.
 */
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

/**
 * @brief Close the graphics library after the last picture is complete.
 *
 * Main stops drawing first. Every frame ends with a swap that waits for any
 * remaining graphics work. Only now can we release the sources the
 * GE could read during the last tab switch. The two background pages
 * and three icon sheets use fixed VRAM addresses and require no free.
 */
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
 * @param color Packed 0xAABBGGRR. The high byte selects opacity for HOLD.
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
 * key edge can be partly transparent. Set up these three cases here so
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

/**
 * @brief Queue the active tab's background copies before its first draw.
 *
 * Imagine switching from Browse to Now Playing. The previous swap
 * waited for the GE to finish reading Browse. The LCD now reads the
 * completed framebuffer, so replacing the source textures is safe.
 * Copy and draw commands share one ordered list. A redraw for the
 * clock sees the same owner and can read those textures immediately.
 *
 * @param tab Permanent owner selected by the region map on the UI thread.
 * @return 1 when the requested pixels are ready or queued, 0 for built-in fills.
 */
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

/**
 * @brief Draw a tab region at the requested LCD position.
 *
 * Menu strips have a permanent page so they can overlay any active tab.
 * The first background on each screen selects its artwork. Moving the
 * Browse cursor afterwards changes only the destination. The GE draws
 * fifteen adjacent 32-pixel strips for a 480-pixel highlight.
 *
 * @verbatim
 *   page A (0, 0) ... (480, 20)    first excluded corner
 *           ↓ selected row 0            ↓ selected row 1
 *   LCD (0, 51) ... (480, 71)     (0, 71) ... (480, 91)
 * @endverbatim
 *
 * @param background Name of the strip chosen by the screen.
 * @param x Left LCD column. The volume track begins at column 390.
 * @param y First visible row of the destination, measured in pixels.
 * @return 1 when drawn, 0 when the caller should draw the original fill.
 */
int framebuffer_background(ThemeBackground background, int x, int y) {
	/* A corrupt identifier must never index the table, even to get its width. */
	if ((unsigned)background >= BACKGROUND_COUNT) return 0;
	/* Starting at zero and taking the full width gives exactly one copy. */
	return framebuffer_strip(background, x, y, 0, backgrounds[background].region.width);
}

/**
 * @brief Show part of a theme image or repeat a narrow pattern across a row.
 *
 * At 47 seconds in a 94-second song, the caller asks for 174 of the
 * 348 progress pixels. The first pixel lives beside Play on player B.
 * Shorten a local rectangle so the next frame can grow to 175 pixels
 * without losing the original width. The graphics engine reads the
 * existing sheet directly. No new texture or file read is needed.
 *
 * @verbatim
 *   Page B, rows [31,39)     0       108       282        456   512
 *                            | Play   | played  | unplayed | gap |
 *   LCD, rows [231,239)               66       240        414
 *                                     | drawn   | track    |
 * @endverbatim
 * @param background Compiled rectangle, owned by the renderer until shutdown.
 * @param x First screen column.
 * @param y First screen row.
 * @param offset Number of source columns to skip before the first draw.
 * @param width Number of LCD columns to cover, at most one screen.
 * @return One on success, including a zero width, or zero for a bad or missing strip.
 */
int framebuffer_strip(ThemeBackground background, int x, int y, int offset, int width) {
	/* Validate the identifier before looking up the artwork. A negative
	 * width also fails the unsigned comparison instead of wrapping around. */
	if ((unsigned)background >= BACKGROUND_COUNT || (unsigned)width > PSP_SCREEN_WIDTH) return 0;
	/* A stopped song or volume zero leaves its entire empty track visible. */
	if (!width) return 1;
	TextureRegion tile = backgrounds[background].region;
	/* A first pixel outside this tile could read the neighboring control. */
	if ((unsigned)offset >= tile.width) return 0;
	/* Spinner frames and menu panels share a permanent page, even when
	 * the user switches from the music list to the player underneath. */
	if (backgrounds[background].owner == &tab_MENU) {
		/* Without the permanent page, leave a plain menu or text-only notice. */
		if (!menu_page.pixels) return 0;
		tile.page = &menu_page;
	} else if (!select_backgrounds(backgrounds[background].owner)) {
		/* A missing tab cannot safely reuse the previous tab's pixels. */
		return 0;
	}
	/* The empty screen takes fifteen 32-pixel tiles. A 70-pixel divider
	 * takes two whole tiles and six pixels. Each draw consumes at least
	 * one column, so the last shortened copy ends precisely at the label gap. */
	while (width > 0) {
		TextureRegion part = tile; /* Change only this copy of the coordinates. */
		int available = tile.width - offset;
		part.u += offset;
		part.width = width < available ? width : available;
		framebuffer_draw_region(x, y, &part);
		x += part.width;
		width -= part.width;
		offset = 0; /* Only the first copy can begin partway through a tile. */
	}
	return 1; /* The caller can now draw text over the completed background. */
}

/**
 * @brief Place one button or symbol by its center, regardless of which buffer is visible.
 *
 * The map gives each symbol a fixed physical page. The Cross key always
 * comes from the first margin, even while we draw into that same buffer.
 * A cell includes clear pixels so differently shaped keys share a baseline.
 * Each selected drawing has its own rectangle. The screen picks
 * a name. GU_TFX_REPLACE keeps the chosen drawing's own colors.
 *
 * @param icon Index in the shared packing map.
 * @param x Horizontal center in LCD pixels.
 * @param y Vertical center in LCD pixels.
 */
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

/* All twelve keys have a drawing. Binding Menu to Square instead
 * of START changes the prompt without moving any pixels in VRAM. */
static const ThemeIcon pictures[CONTROL_BUTTON_COUNT] = {
    [BUTTON_CROSS] = ICON_CROSS, [BUTTON_CIRCLE] = ICON_CIRCLE,
    [BUTTON_SQUARE] = ICON_SQUARE, [BUTTON_TRIANGLE] = ICON_TRIANGLE,
    [BUTTON_UP] = ICON_UP, [BUTTON_DOWN] = ICON_DOWN,
    [BUTTON_LEFT] = ICON_LEFT, [BUTTON_RIGHT] = ICON_RIGHT,
    [BUTTON_L] = ICON_L, [BUTTON_R] = ICON_R,
    [BUTTON_START] = ICON_START, [BUTTON_SELECT] = ICON_SELECT
};

/**
 * @brief Show a binding in a wide Settings row or the button prompt.
 *
 * A wide slot holds the whole 32-pixel START or SELECT key. If the
 * sheet is unavailable, use the row's own text color for the label.
 * A white caption on a white settings row would disappear.
 *
 * @param role Action whose assignment main is showing.
 * @param x Center of the button column in screen pixels.
 * @param y Center of the row in screen pixels.
 * @param color Theme ink for this row, including the selected state.
 */
void framebuffer_binding(ControlRole role, int x, int y, unsigned int color) {
    ControlButton button = controls_button(role);
    /* Only draw an atlas cell if the theme supplies one for this button. */
    if (!icons[pictures[button]].region.page->pixels) {
        const char *name = icons[pictures[button]].label;
        framebuffer_text(x - (int)strlen(name) * GLYPH_STEP / 2, y - GLYPH_SIZE / 2, name, color);
    } else {
        /* Reuse the same positions and textures as the footer icons. */
        framebuffer_icon(pictures[button], x, y);
    }
}

/**
 * @brief Draw the current physical key in the existing space for a prompt.
 *
 * A round key uses 20 visible pixels. A shoulder needs 26 and SELECT
 * needs 32. Keep the wide drawings in the tab and menu slots. In smaller
 * slots use their short dictionary captions so adjacent keys stay legible.
 * For example START mapped to Up uses the two-letter caption.
 *
 * @param role The action this screen promises, such as NAV_CONFIRM.
 * @param x Center column of the prompt in LCD pixels.
 * @param y Center row in LCD pixels.
 */
void framebuffer_button(ControlRole role, int x, int y) {
	ControlButton button = controls_button(role);
	/* The tabs and menu prompts have at least 32 pixels to spare.
	 * Adjacent direction prompts have centers just 19 pixels apart. */
	int wide = role == NAV_TAB_LEFT || role == NAV_TAB_RIGHT || role == NAV_CONTEXT ||
	           role == PLAYER_TAB_LEFT || role == PLAYER_TAB_RIGHT || role == PLAYER_CONTEXT;
	/* Use local short names where a full button would cover a neighbor. */
	if (!wide && (button == BUTTON_START || button == BUTTON_SELECT ||
	              button == BUTTON_L || button == BUTTON_R)) {
		const char *label = button == BUTTON_START ? ui.icon_start : icons[pictures[button]].label;
		/* The center action sits on blue. Use its theme text color there. */
		unsigned int color = theme_colors[role == PLAYER_PLAY_PAUSE ? COLOR_PLAYER_BUTTON : COLOR_BROWSE_INK];
		framebuffer_text(x - (int)strlen(label) * GLYPH_STEP / 2, y - GLYPH_SIZE / 2, label, color);
		return;
	}
	/* The original call also handles a missing theme with a short label. */
	framebuffer_icon(pictures[button], x, y);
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

/* The original SDK grid occupies the top left. Each other quadrant has
 * nine rows of nine 14-pixel drawings. A 128-pixel side leaves two spare
 * pixels. The whole atlas lives in system RAM and uses one GU binding.
 *
 *     0             128             256
 *   0 +---------------+---------------+
 *     | SDK 8 x 8     | slots   0..80 |
 * 128 +---------------+---------------+
 *     | slots 81..161 | slots 162..242|
 * 256 +---------------+---------------+
 */
enum { MUSIC_SIDE = 14, MUSIC_SLOTS = 3 * 81 };
static unsigned short letters[MUSIC_SLOTS]; /* Unicode key per occupied slot. */
static int occupied; /* Only the first occupied keys have matching pixels. */

/**
 * @brief Reuse a Japanese character or unpack its fourteen rows once.
 *
 * The first occurrence of 勇 fills slot zero at (128, 0). Another row
 * can borrow that rectangle even on a later frame. Only main writes
 * the texture. framebuffer_music() makes room for the entire line first.
 *
 * @param code Unicode number fitting the two-byte key.
 * @param rows Permanent dot pattern returned by music_bitmap().
 * @return Rectangle to use until the graphics list finishes.
 */
static TextureRegion music_region(unsigned int code, const unsigned short *rows) {
	int slot = 0;
	/* A short linear search visits only characters that are already visible
	 * or were used earlier. Reaching occupied gives the next free slot. */
	while (slot < occupied && letters[slot] != code) ++slot;
	int quadrant = 1 + slot / 81; /* Skip the SDK letters in quadrant zero. */
	int x = (quadrant % 2) * 128 + (slot % 9) * MUSIC_SIDE;
	int y = (quadrant / 2) * 128 + (slot % 81 / 9) * MUSIC_SIDE;
	/* A hit already has white dots in RAM and needs no new writes. */
	if (slot == occupied) {
		letters[occupied++] = code;
		/* Step down one atlas row per source word. The first row starts
		 * at y and the fourteenth ends just before y + MUSIC_SIDE. */
		for (int row = 0; row < MUSIC_SIDE; ++row) {
			unsigned short *pixels = font + (y + row) * FONT_SIDE + x;
			/* The leftmost pixel is bit 15. Clear absent dots too because
			 * this slot may still contain an earlier character's strokes. */
			for (int column = 0; column < MUSIC_SIDE; ++column)
				pixels[column] = rows[row] & (0x8000 >> column) ? 0xffff : 0;
		}
		/* Each row begins one page stride later. Publish the touched
		 * span before asking the graphics chip to sample the new dots. */
		sceKernelDcacheWritebackRange(font + y * FONT_SIDE + x,
		                             ((MUSIC_SIDE - 1) * FONT_SIDE + MUSIC_SIDE) * sizeof(*font));
	}
	/* The rectangle borrows the same texture as the Latin letters. */
	return (TextureRegion){&font_page, x, y, MUSIC_SIDE, MUSIC_SIDE};
}

/**
 * @brief Draw a music label without splitting a wide letter at a badge.
 *
 * In "01 勇者", the first three characters advance 21 pixels. Each
 * Japanese letter advances fourteen more. They share the same vertical
 * center and one GPU command. Plain ASCII keeps the original fast path
 * and the title's second pass. Doubling a dense kanji would close its gaps.
 *
 * @param x Left edge of this line, in screen pixels.
 * @param y Top of the usual eight-pixel letters. Leave three pixels above and below.
 * @param text Borrowed UTF-8 label. Single-byte dictionary accents remain usable.
 * @param cells Maximum number of seven-pixel steps before the next element.
 * @param color Text color from the current theme.
 * @param bold Request the extra title stroke for an ordinary ASCII line.
 */
void framebuffer_music(int x, int y, const char *text, int cells, unsigned int color, int bold) {
	int available = (PSP_SCREEN_WIDTH - x - 1 - bold) / GLYPH_STEP;
	/* The last small letter is one pixel wider than its advance. */
	if (cells > available) cells = available;
	size_t length = music_prefix(text, cells);
	/* Empty labels need no space in the GPU command list. */
	if (!length) return;
	size_t latin = 0;
	/* Stop as soon as this line needs the multi-byte reader. */
	while (latin < length && (unsigned char)text[latin] < 128) ++latin;
	/* Keep the existing look and batching for English song titles. */
	if (latin == length) {
		char line[PSP_SCREEN_WIDTH / GLYPH_STEP + 1];
		memcpy(line, text, length);
		line[length] = 0;
		framebuffer_text(x, y, line, color);
		/* Only the main song title requests a heavier stroke. */
		if (bold) framebuffer_text(x + 1, y, line, color);
		return; /* No Japanese slots were needed. */
	}
	/* In the worst case each pair of steps adds a new character. Finish
	 * earlier GPU reads before recycling any rectangle, without swapping. */
	if (occupied + cells / 2 > MUSIC_SLOTS) {
		finish_list();
		framebuffer_begin_frame();
		occupied = 0;
	}
	reserve_draw();
	bind_page(&font_page);
	/* Even all narrow characters need at most two corners per step. */
	SpriteVertex *vertices = sceGuGetMemory(2 * cells * sizeof(SpriteVertex));
	int count = 0, before = occupied;
	size_t pos = 0;
	/* Consume one complete character per sprite, stopping at the measured end. */
	while (pos < length) {
		size_t start = pos;
		int code = music_next(text, length, &pos);
		const unsigned short *rows = code >= 128 ? music_bitmap(code) : NULL;
		TextureRegion glyph;
		/* A fourteen-pixel character extends three pixels above and below
		 * the eight-pixel letters on the same line. */
		if (rows) {
			glyph = music_region(code, rows);
			write_sprite(vertices + count, x, y - 3, &glyph);
			x += MUSIC_SIDE;
		} else {
			/* A lone byte can be an SDK accent from a translated footer.
			 * A valid but unavailable Unicode character gets one question mark. */
			int cell = code < 0 ? (unsigned char)text[start] : code < 128 ? code : '?';
			glyph = (TextureRegion){&font_page, cell % 16 * 8, cell / 16 * 8, 8, 8};
			write_sprite(vertices + count, x, y, &glyph);
			x += GLYPH_STEP;
		}
		count += 2;
	}
	/* Forget old samples only when we published new dots to this page. */
	if (occupied != before) sceGuTexFlush();
	sceGuColor(color);
	sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, count, NULL, vertices);
}


/**
 * @brief Move the underline by choosing smaller rectangles from the same PNG.
 *
 * The player image puts its active example on the right. Browse has
 * it on the left. Paint the inactive half twice, then place just the
 * requested width of the active half over it. Only the coordinates
 * change. The GPU reads the same texture and no extra VRAM is needed.
 *
 * @verbatim
 *   Player PNG   0 [ inactive    ) 240 [ active      ) 480
 *   Browse PNG   0 [ active      ) 240 [ inactive    ) 480
 *   LCD base     0 [ inactive    ) 240 [ inactive    ) 480
 *   Playlist           140 [ active ) 240    (100 pixels)
 * @endverbatim
 *
 * @param header One of the two full-width header regions.
 * @param left First screen column of the selected tab.
 * @param width Number of highlighted columns, at most one source half.
 * @return 1 for a complete header, 0 to use the built-in colors instead.
 */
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
