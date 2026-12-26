/**
 * @file theme.h
 * @brief Load a Home picture without keeping its empty bottom rows in RAM.
 *
 * The background file has 512 rows. Only the first 272 appear on the LCD.
 * The PSP draws textures with heights such as 256 and 16, so we let it
 * see those 272 rows as two pictures placed one below the other. The two
 * pages share a single allocation that lasts until the theme is released.
 *
 * Set the visible width and height, the top page layout and the bottom
 * page height before loading. Keep both pixel pointers NULL to start.
 * Only the theme loader owns these pixels. Wait for the last frame to
 * finish before reloading or freeing them.
 */
#pragma once

#include "graphics/texture.h"

/** One padded file, two views of the same block of memory. The file has
 * twice the top page's height. Both pages use the file's full row length. */
typedef struct theme_image {
	TexturePage top;        /**< Owns the allocation, starting at file row zero. */
	TexturePage bottom;     /**< Borrows the rows immediately after the top. */
	unsigned short width;   /**< Visible columns on both pages, starting at zero. */
	unsigned short height;  /**< Total visible rows, including the whole top page. */
} ThemeImage;

/**
 * @brief Read the rows needed to draw a Home picture.
 *
 * For the 320 by 190 panel, supply a 512 by 128 top page and a bottom
 * height of 64. The loader checks the original 512 by 256 file, reads
 * 192 rows and leaves the last 64 on disk. The screen uses 62 rows of
 * the bottom page. Its last two rows are padding.
 *
 * @param path Name of the raw 16-bit theme file. Used only during this call.
 * @param image Theme-owned layout and pixels. Finish drawing before reloading.
 * @return 1 when both pages are ready, 0 with the old picture intact on failure.
 */
int themeLoadTexture(const char *path, ThemeImage *image);

/**
 * @brief Release both views of a Home picture in one operation.
 *
 * Call after the graphics chip finishes using the image. The loader keeps
 * the dimensions for a future load. It clears both addresses so the screen
 * can tell that neither page is available.
 *
 * @param image Theme image initialized as above, already freed image or NULL.
 */
void themeFreeTexture(ThemeImage *image);
