/**
 * @file
 * @brief Load headerless theme files into heap buffers. Each ThemeTexture
 *        owns its pixels until replacement or themeFreeTexture().
 */
#pragma once

/**
 * One owned 16-bit Home texture. Initialize with {0} before loading.
 * Copying this struct would share the allocation, so borrow it by pointer.
 */
typedef struct ThemeTexture {
	unsigned char *pixels; /**< Owned heap buffer or NULL when empty. */
	int stride;            /**< Stored pixels per row, including padding. */
} ThemeTexture;

/**
 * @brief Load a 16-bit RGB565 background or RGBA4444 panel on the UI thread.
 * @param path Borrowed path to a raw file selected by the theme module.
 * @param stride Stored pixels per row, including padding.
 * @param height Stored rows. Both dimensions come from the fixed asset layout.
 * @param texture Zeroed record or owner of a previous load.
 * @return 1 after replacing the pixels, 0 with the old record intact on failure.
 */
int themeLoadTexture(const char *path, int stride, int height, ThemeTexture *texture);

/**
 * @brief Free owned pixels and reset the record so it can be reused.
 * @param texture Initialized texture, already cleared record or NULL.
 */
void themeFreeTexture(ThemeTexture *texture);
