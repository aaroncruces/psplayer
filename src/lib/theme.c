/**
 * @file
 * @brief Load headerless theme files into heap buffers. Each ThemeTexture
 *        owns its pixels until replacement or themeFreeTexture().
 */
#include "theme.h"

#include <stdio.h>
#include <stdlib.h>

/**
 * @brief Load a 16-bit RGB565 background or RGBA4444 panel on the UI thread.
 * @param path Borrowed path to a raw file selected by the theme module.
 * @param stride Stored pixels per row, including padding.
 * @param height Stored rows. Both dimensions come from the fixed asset layout.
 * @param texture Zeroed record or owner of a previous load.
 * @return 1 after replacing the pixels, 0 with the old record intact on failure.
 */
int themeLoadTexture(const char *path, int stride, int height, ThemeTexture *texture) {
	/* Both packed Home formats use two bytes per stored pixel. The theme
	 * supplies fixed dimensions of at most 512 by 512 pixels. Reject bad
	 * sizes before converting to size_t and allocating a temporary image. */
	if (!path || !texture || stride <= 0 || stride > 512 || height <= 0 || height > 512) {
		return 0;
	}

	/* Include the padded columns. An entire row is 1,024 bytes even if
	 * the renderer copies only the first 480 or 320 pixels. */
	size_t byteCount = (size_t)stride * height * 2;
	unsigned char *pixels = malloc(byteCount);
	/* Allocation failed before opening the file. There is nothing to
	 * release and the previous texture is still usable. */
	if (pixels == NULL) {
		return 0;
	}

	/* Open in binary mode to preserve raw bytes. On open failure we own
	 * only the temporary allocation, so release it before returning. */
	FILE *file = fopen(path, "rb");
	if (file == NULL) {
		free(pixels);
		return 0;
	}

	/* Read the whole expected texture and close the file immediately. */
	size_t bytesRead = fread(pixels, 1, byteCount, file);
	fclose(file);

	/* A short file or I/O error leaves some pixels uninitialized. Discard
	 * the temporary image and preserve the previous texture. */
	if (bytesRead != byteCount) {
		free(pixels);
		return 0;
	}

	/* Only a complete read may replace the current image. Transfer
	 * ownership to the record before reporting success. */
	themeFreeTexture(texture);
	texture->pixels = pixels;
	texture->stride = stride;
	return 1;
}

/**
 * @brief Free owned pixels and reset the record so it can be reused.
 * @param texture Initialized texture, already cleared record or NULL.
 */
void themeFreeTexture(ThemeTexture *texture) {
	/* A NULL texture means there is nothing to release. */
	if (texture == NULL) {
		return;
	}

	/* free(NULL) is valid, so this also handles already-empty textures. */
	free(texture->pixels);
	texture->pixels = NULL;
	texture->stride = 0;
}
