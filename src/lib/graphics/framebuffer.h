/**
 * @file framebuffer.h
 * Music labels use framebuffer_music() with a width in seven-pixel steps.
 * Keep the original filename for playback and pass only a display copy.
 *
 * @brief Draw a complete picture for the LCD, one layer at a time.
 *
 * For a wide Settings row, use framebuffer_binding().
 * For a compact prompt, pass an action to framebuffer_button(). A listener
 * who confirms with Circle then sees that key on the correct screen.
 * Use framebuffer_icon() for symbols independent of button choices.
 *
 * A screen is 480 pixels wide and 272 tall. Position (0, 0) is the top left.
 * Increasing x moves right. Increasing y moves down. In memory each row has
 * room for 512 pixels. We keep the Classic icons in those last 32
 * places. Always use the visible width to position text on screen.
 *
 * @verbatim
 *             Screen (RGB565)                Icons (RGBA4444)
 *          0                         479 480             511
 *          ┌────────────────────────────┬──────────────────┐
 *   y = 0  │                            │ 32 × 256 sheet   │
 *          │     LCD sees 480 × 272     │ A keys and notes │
 *          │                            │ B symbols, badges│
 *     256  │                            ├──────────────────┤
 *     271  │                            │ 16 unused rows   │
 *          └────────────────────────────┴──────────────────┘
 * @endverbatim
 *
 * Each row uses 960 bytes for the screen and 64 for its margin.
 * Row 256 is the first unused row in each margin. A and B name
 * physical locations. Front and back describe their
 * current jobs. A swap changes the jobs while both sheets stay put.
 * Use framebuffer_strip() to reveal a fill, choose a spinner frame or
 * repeat a narrow tile. Both calls borrow existing theme textures.
 * Call framebuffer_background() before drawing any labels. A switch
 * from Browse to Now Playing reuses two texture pages after buffer B.
 * The renderer keeps the original rows in RAM until shutdown. The
 * first call queues a copy only when the needed artwork changes.
 * For a START menu, draw the tab first, then the menu header and rows.
 * The menu has its own page so these calls leave the tab images in place.
 * A zero result asks you to use a fill and the default text colors.
 *
 * After a theme job, give framebuffer_install_theme() the new sheet
 * between frames. The next draw shows the new pixels with no file reads.
 *
 * Initialize the graphics system once. For a changed screen, begin a frame,
 * draw the background, add images and text, then swap the two screen
 * buffers. Keep image memory valid until the swap finishes. Main handles the
 * beginning and end of each frame so individual screens only need the
 * drawing calls.
 */
#pragma once

#include "texture.h"
#include "theme_cache.h"
#include "input/controls.h"

/** Visible columns and rows. Clip screen coordinates against these limits. */
#define PSP_SCREEN_WIDTH 480
#define PSP_SCREEN_HEIGHT 272
/** Distance in pixels between row starts, including 32 hidden columns. */
#define PSP_FRAMEBUFFER_WIDTH 512

/** Text needs its own colors so a theme with dark rows can use light
 * labels. This list names the positions in the packed color file.
 * The two hash signs join COLOR_ and BROWSE_INK into COLOR_BROWSE_INK.
 * Use theme_colors[COLOR_BROWSE_INK] for an ordinary filename.
 * Read through this pointer after the first background call on each
 * screen. It selects the installed or default table. Both belong to
 * the renderer, so never free the pointer or save it across switches.
 * A missing file leaves the built-in Classic colors in place. Folder
 * variants and all other icons always use their own picture colors. */
typedef enum theme_color {
#define COLOR(name, fallback, digits) COLOR_##name,
#include "themes/classic/colors.def"
#undef COLOR
	COLOR_COUNT
} ThemeColor;
extern const unsigned int *theme_colors;

/** Each line in the desktop map gives one background rectangle a name.
 * Joining BACKGROUND_ to BROWSE_SELECTION lets the screen choose the blue
 * strip without knowing which page it uses. Skip TAB lines here because
 * only the renderer needs the installed file names and row counts. */
typedef enum theme_background {
#define TAB(name, prefix, large, small)
#define BACKGROUND(name, tab, page, left, top, width, height) BACKGROUND_##name,
#include "themes/classic/backgrounds.def"
#undef TAB
#undef BACKGROUND
	BACKGROUND_COUNT
} ThemeBackground;

/**
 * @brief Draw a background at its original size behind the live controls.
 *
 * Call on the main thread between begin and swap. For example, a selection
 * at y = 71 covers rows 71 through 90. Draw the song name afterwards.
 * Use the active tab's regions, then MENU strips over that tab. The first draw also
 * selects the proper label colors. If one required file is missing,
 * every region on that tab returns zero. Draw the built-in fills.
 *
 * @verbatim
 *   Main RAM                      Shared VRAM
 *   Browse, 152 rows          →   A, 512 × 256
 *   Player, 256 and 61 rows   →   A, 512 × 256 and B, 512 × 64
 * @endverbatim
 *
 * @param background Strip name from the Classic map.
 * @param x Left LCD column, e.g. 279 for the center button.
 * @param y First LCD row, e.g. 159 for that same button.
 * @return 1 after submitting the strip, 0 for an unknown or missing strip.
 */
int framebuffer_background(ThemeBackground background, int x, int y);

/**
 * @brief Reveal a meter, select an animation frame or repeat a theme tile.
 *
 * Call on main during a frame, after the tab header. For example, to
 * show the third spinner frame skip 26 columns and request 13. To fill
 * the empty screen request 480 columns from the 32-column tile. The
 * renderer repeats the tile from its beginning whenever it runs out.
 * The caller owns no pixels and must never keep a pointer to a live sheet.
 *
 * @param background Name in backgrounds.def, with the active tab or MENU as owner.
 * @param x Left screen column in pixels.
 * @param y Top screen row in pixels.
 * @param offset First column within this drawing, counting from zero.
 * @param width Width on screen, from 0 to 480 pixels. Height comes from the PNG.
 * @return One for a submitted draw or empty width, zero for invalid or absent artwork.
 */
int framebuffer_strip(ThemeBackground background, int x, int y, int offset, int width);

/**
 * @brief Show the listener which physical button performs an action.
 *
 * Supply the role even when its default key looks obvious. A menu over
 * Now Playing uses NAV_CONFIRM while the player uses PLAYER_PLAY_PAUSE.
 * Both borrow the current theme and mapping until this draw finishes.
 * @param role Button role for the visible control or prompt.
 * @param x Center column on the LCD, in pixels.
 * @param y Center row on the LCD, in pixels.
 */
void framebuffer_button(ControlRole role, int x, int y);

/**
 * @brief Draw a live assignment with room for the widest key.
 *
 * Use inside Settings between beginning and presenting the frame. Allow
 * 32 pixels for the START picture and up to eight text cells for fallback
 * text. The binding and its picture stay owned by the player.
 * @param role Action to look up on the main thread.
 * @param x Center column in pixels.
 * @param y Center row in pixels.
 * @param color Normal or selected text color from the theme.
 */
void framebuffer_binding(ControlRole role, int x, int y, unsigned int color);


/** Turn each row of the desktop packing map into a C name. For example,
 * ICON(CROSS, ...) becomes ICON_CROSS. The two # signs join the pieces.
 * The screen chooses a name. Its sheet and crop stay in the renderer. */
typedef enum theme_icon {
#define ICON(name, page, u, v, width, height, label) ICON_##name,
#include "themes/classic/icons.def"
#undef ICON
	ICON_COUNT
} ThemeIcon;

/**
 * @brief Draw a button, song symbol or format badge centered on an LCD point.
 *
 * Call between begin and swap. For example, center Cross at (21, 255)
 * and start its label at x = 36. The 32 by 20 cell has transparent
 * margins. A 16 × 20 song icon uses the same center convention. Supply
 * the selected name yourself when the cursor moves. The renderer draws
 * each picture at its stored size and preserves its colors.
 * On a missing theme the renderer uses a short key name or
 * leaves a decorative symbol out. There is no file access during drawing.
 *
 * @verbatim
 *   framebuffer_icon(ICON_CROSS, 21, 255)
 *        subtract half the cell size (16, 10)
 *                 ↓
 *     (5,245) ┌───────────────┐
 *             │   (21,255)    │ 20 rows
 *             └───────────────┘ (37,265) just outside
 *                 32 columns
 * @endverbatim
 *
 * @param icon Name from the Classic layout. Invalid numbers draw nothing.
 * @param x Horizontal center in screen pixels.
 * @param y Vertical center in screen pixels.
 */
void framebuffer_icon(ThemeIcon icon, int x, int y);

/**
 * @brief Combine red, green and blue into a single screen color.
 *
 * Each argument ranges from 0 to 255. For example, framebuffer_rgb(255, 255,
 * 255) makes white. Pass the result to any drawing function that takes a
 * color. Keep all eight bits per channel in this command. The GE
 * writes the final RGB565 value to the screen after drawing.
 *
 * @param red Red intensity from 0 to 255.
 * @param green Green intensity from 0 to 255.
 * @param blue Blue intensity from 0 to 255.
 * @return Packed 32-bit color with red in the least significant byte.
 */
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue);

/**
 * @brief Set up two screen images and prepare the font for the first draw.
 *
 * Call once on the main thread before the first frame. This sets up the
 * screen, prepares the font and loads the icons and all tab files.
 * Keep the graphics system running while any screen may still draw.
 *
 * @verbatim
 *   Reserve A and B → paint all 512 columns black
 *                  → limit drawing to the 480 visible columns
 *                  → load the margins and the separate badge sheet
 *                  → retain tab sources in RAM → turn on display
 * @endverbatim
 */
void framebuffer_init(void);

/**
 * @brief Start recording instructions for a new screen image.
 *
 * Call once before drawing a changed screen. Each drawing command affects
 * the image being prepared. Finish with framebuffer_swap_buffers() when the
 * last label or picture is in place.
 */
void framebuffer_begin_frame(void);

/**
 * @brief Close the graphics library after the last picture is complete.
 *
 * Use once at application exit, between frames. This releases the tab
 * images and palette kept in main RAM since startup. Keep graphics
 * running across tab changes so returning to Browse uses the same
 * pixels without reopening files.
 */
void framebuffer_shutdown(void);

/** Optional main-thread drawing by a PSP utility after our commands finish.
 * The callback lives only for the duration of the swap. */
typedef void (*FrameOverlay)(void);

/**
 * @brief Show the completed picture at the start of the next screen refresh.
 *
 * Call after all screen elements have been drawn. The graphics chip has
 * finished reading this frame's textures by the time this returns. The
 * previous display area can take the next drawing.
 * @param overlay Optional PSP utility drawing call, or NULL for a plain swap.
 *
 * @verbatim
 *                  Before swap     After the next vertical blank
 *   LCD reads           B                       A
 *   GE draws into       A                       B
 *   Keys / symbols     A / B                   A / B
 * @endverbatim
 */
void framebuffer_swap_buffers(FrameOverlay overlay);

/**
 * @brief Paint the visible screen one solid color.
 *
 * Use before drawing the first item on a screen whose background is a solid
 * color. A full-screen background image can supply that first layer instead.
 *
 * @param color Color from framebuffer_rgb() or a matching 0xAABBGGRR value.
 */
void framebuffer_clear(unsigned int color);

/**
 * @brief Draw a filled rectangle from a position, width, height and color.
 *
 * For a growing volume or progress bar, keep x and y fixed and vary width. A
 * zero width draws nothing, so the same call also works at the start of a
 * song. For HOLD, pass translucent black after the last label. The high
 * byte controls opacity, from 0 (invisible) to 255 (solid).
 *
 * @param x Left edge in pixels from the screen origin.
 * @param y Top edge in pixels from the screen origin.
 * @param width Rectangle width in pixels. Nonpositive values draw nothing.
 * @param height Rectangle height in pixels. Nonpositive values draw nothing.
 * @param color Color from framebuffer_rgb() or a matching 0xAABBGGRR value.
 */
void framebuffer_fill_rect(int x, int y, int width, int height, unsigned int color);

/**
 * @brief Copy a chosen rectangle of a stored picture onto the screen.
 *
 * Use the same region at different screen locations by changing x and y.
 * Keep the page and its pixel array alive until the frame has finished.
 * Missing or invalid regions draw nothing, which also handles a missing
 * optional theme panel.
 *
 * @verbatim
 *   Source in a page           Destination on the LCD
 *   (u, v) ┌────────┐          (x, y) ┌────────┐
 *          │ region │ ──────────────→ │ pixels │
 *          └────────┘                 └────────┘
 *   u and v choose the picture. x and y place its top left.
 * @endverbatim
 *
 * @param x Left LCD coordinate in pixels.
 * @param y Top LCD coordinate in pixels.
 * @param region Borrowed rectangle. Finish GPU uploads or write CPU changes
 *        back to RAM before drawing. Keep the pixels unchanged until swap returns.
 */
void framebuffer_draw_region(int x, int y, const TextureRegion *region);

/**
 * @brief Draw a line of text using the shared picture of letters.
 *
 * Use this for one line. Each character starts seven pixels after the last
 * one. The final character still needs all eight pixels of its width. Keep y
 * far enough above the bottom for all eight rows. The caller can reuse the
 * string as soon as this call returns.
 *
 * @param x Nonnegative left coordinate in pixels.
 * @param y Top coordinate in pixels. Leave room for the full letter height.
 * @param text Text to draw now. Each byte before the final zero advances 7 pixels.
 * @param color Color to use for the letters, as returned by framebuffer_rgb().
 */
void framebuffer_text(int x, int y, const char *text, unsigned int color);
/**
 * @brief Fit a music title, artist or display filename beside the badges.
 *
 * Call on main while drawing a frame. A width of 35 steps fits seventeen
 * Japanese characters and one Latin letter. The shared texture owns the
 * resulting dots. The caller can reuse the string immediately after drawing.
 *
 * @param x Nonnegative left edge in screen pixels.
 * @param y Top of an eight-pixel letter. Wide text also uses three pixels on each side vertically.
 * @param text Borrowed UTF-8 display string ending in zero.
 * @param cells Maximum width in seven-pixel steps.
 * @param color Theme color, including the selected row color if appropriate.
 * @param bold One for a heavier ASCII title, zero for ordinary rows.
 */
void framebuffer_music(int x, int y, const char *text, int cells, unsigned int color, int bold);


/**
 * @brief Draw a full header with a single highlighted tab.
 *
 * Call once before adding the tab captions. Each header PNG contains
 * two 240-pixel examples, one selected and one inactive. For Playlist
 * the caller asks for the selected style at x = 140 with width 100.
 * The renderer borrows the existing page for this frame. No caller
 * has to load another image when a new tab becomes active.
 *
 * @param header BACKGROUND_BROWSE_TABS or BACKGROUND_NOW_PLAYING_HEADER.
 * @param left First LCD column to highlight, counted from zero.
 * @param width Width in pixels, from 1 to 240, ending within the LCD.
 * @return 1 if drawn, 0 for invalid geometry or missing theme pages.
 */
int framebuffer_tab_header(ThemeBackground header, int left, int width);

/**
 * @brief Accept one validated replacement from the file worker.
 *
 * Call on main before beginning a new frame. For example, a fresh
 * Browse strip replaces that tab's RAM copy until shutdown. The next
 * draw uploads it, even when the listener has stayed in Settings.
 * @param sheet Page number returned with the worker's pixels.
 * @param packed Non-NULL aligned data. Never free or reuse it after this call.
 */
void framebuffer_install_theme(ThemeSheet sheet, unsigned char *packed);
