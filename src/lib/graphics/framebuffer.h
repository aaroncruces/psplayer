/**
 * @file
 * @brief UI-thread libGU rendering in two PSP VRAM buffers.
 *
 * The visible area is 480 by 272 pixels. Each stored row has a stride
 * of 512 pixels. A screen draws the back buffer and main presents it.
 */
#pragma once

#include "texture.h"

/** Visible columns and rows. Clip screen coordinates against these limits. */
#define PSP_SCREEN_WIDTH 480
#define PSP_SCREEN_HEIGHT 272
/** Distance in pixels between row starts, including 32 hidden columns. */
#define PSP_FRAMEBUFFER_WIDTH 512

/**
 * @brief Pack an opaque pixel for the PSP 8888 framebuffer.
 * @param red Red intensity from 0 to 255.
 * @param green Green intensity from 0 to 255.
 * @param blue Blue intensity from 0 to 255.
 * @return Packed 32-bit color with red in the least significant byte.
 */
unsigned int framebuffer_rgb(unsigned char red, unsigned char green, unsigned char blue);

/**
 * @brief Set the LCD mode, initialize the bitmap font and clear both buffers.
 * Call once before the first draw. The buffers occupy fixed VRAM addresses.
 */
void framebuffer_init(void);

/** @brief Start one GE list before drawing a changed frame on the UI thread. */
void framebuffer_begin_frame(void);

/** @brief Terminate libGU between frames before releasing theme textures. */
void framebuffer_shutdown(void);

/**
 * @brief Queue the completed frame and wait for vertical blank.
 * Only after the switch may the UI reuse the previous front buffer.
 */
void framebuffer_swap_buffers(void);

/**
 * @brief Fill the visible area, leaving each row's padding untouched.
 * @param color Packed 8888 pixel value.
 */
void framebuffer_clear(unsigned int color);

/**
 * @brief Fill the portion of a rectangle inside the visible screen.
 * @param x Left edge in pixels from the screen origin.
 * @param y Top edge in pixels from the screen origin.
 * @param width Rectangle width in pixels. Nonpositive values draw nothing.
 * @param height Rectangle height in pixels. Nonpositive values draw nothing.
 * @param color Packed 8888 pixel value.
 */
void framebuffer_fill_rect(int x, int y, int width, int height, unsigned int color);

/**
 * @brief Draw one element at its natural size. Missing or invalid crops are skipped.
 * @param x Left LCD coordinate in pixels.
 * @param y Top LCD coordinate in pixels.
 * @param region Borrowed source rectangle. The owner must write back the page
 *        to RAM and keep it unchanged until framebuffer_swap_buffers returns.
 */
void framebuffer_draw_region(int x, int y, const TextureRegion *region);

/**
 * @brief Draw a string with the SDK font, stopping at the right edge.
 * @param x Nonnegative left coordinate in pixels.
 * @param y Top coordinate in pixels. Leave room for the full glyph height.
 * @param text Borrowed zero-terminated byte string. Each byte advances 7 pixels.
 * @param color Packed 8888 foreground pixel value.
 */
void framebuffer_text(int x, int y, const char *text, unsigned int color);
