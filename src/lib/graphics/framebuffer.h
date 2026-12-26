/**
 * @file framebuffer.h
 * @brief Draw a complete picture for the LCD, one layer at a time.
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
 *          │     LCD sees 480 × 272     │ A holds keys     │
 *          │                            │ B holds symbols  │
 *     256  │                            ├──────────────────┤
 *     271  │                            │ 16 unused rows   │
 *          └────────────────────────────┴──────────────────┘
 * @endverbatim
 *
 * Each row uses 960 bytes for the screen and 64 for its margin.
 * Row 256 is the first unused row in each margin. A and B name
 * physical locations. Front and back describe their
 * current jobs. A swap changes the jobs while both sheets stay put.
 *
 * Initialize the graphics system once. For a changed screen, begin a frame,
 * draw the background, add images and text, then swap the two screen
 * buffers. Keep image memory valid until the swap finishes. Main handles the
 * beginning and end of each frame so individual screens only need the
 * drawing calls.
 */
#pragma once

#include "texture.h"

/** Visible columns and rows. Clip screen coordinates against these limits. */
#define PSP_SCREEN_WIDTH 480
#define PSP_SCREEN_HEIGHT 272
/** Distance in pixels between row starts, including 32 hidden columns. */
#define PSP_FRAMEBUFFER_WIDTH 512

/** Turn each row of the desktop packing map into a C name. For example,
 * ICON(CROSS, ...) becomes ICON_CROSS. The two # signs join the pieces.
 * Only the renderer needs to know which page and row to sample. */
typedef enum theme_icon {
#define ICON(name, page, row, label) ICON_##name,
#include "themes/classic/icons.def"
#undef ICON
	ICON_COUNT
} ThemeIcon;

/**
 * @brief Draw a physical button or playback symbol centered on an LCD point.
 *
 * Call between begin and swap. For example, center Cross at (21, 255)
 * and start its label at x = 36. The 32 by 20 cell has transparent
 * margins. On a missing theme the renderer uses a short key name or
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
 * screen, prepares the font and loads Classic into the two margins.
 * Keep the graphics system running while any screen may still draw.
 *
 * @verbatim
 *   Reserve A and B → paint all 512 columns black
 *                  → limit drawing to the 480 visible columns
 *                  → put icons in the margins → turn on display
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
 * Use once at application exit, between frames. Classic's temporary
 * upload buffer was freed at startup. Its icons share the framebuffers
 * and need no separate release. Keep graphics running across tab changes.
 */
void framebuffer_shutdown(void);

/**
 * @brief Show the completed picture at the start of the next screen refresh.
 *
 * Call after all screen elements have been drawn. The graphics chip has
 * finished reading this frame's textures by the time this returns. The
 * previous display area can take the next drawing.
 *
 * @verbatim
 *                  Before swap     After the next vertical blank
 *   LCD reads           B                       A
 *   GE draws into       A                       B
 *   Keys / symbols     A / B                   A / B
 * @endverbatim
 */
void framebuffer_swap_buffers(void);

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
 * song.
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
