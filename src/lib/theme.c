/**
 * @file
 * @brief Load headerless theme files into heap buffers. Each theme page
 *        owns its pixels until replacement or themeFreeTexture().
 */
#include "theme.h"

#include <malloc.h>
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>

/**
 * @brief Load a 16-bit RGB565 background or RGBA4444 panel on the UI thread.
 * @param path Borrowed path to a raw file selected by the theme module.
 * @param texture Theme-owned page with fixed layout and NULL or owned pixels.
 * @return 1 after replacing the pixels, 0 with the old record intact on failure.
 */
int themeLoadTexture(const char *path, TexturePage *texture) {
	/* Check the page before following the pointer. The two supported
	 * 16-bit layouts use a power-of-two width and height up to 512. */
	if (!path || !texture) {
		return 0;
	}
	/* A nonzero power of two has a single set bit. Subtracting one
	 * clears that bit, so the AND test rejects any additional bits. */
	int stride = texture->stride;
	int height = texture->height;
	if (!stride || stride > 512 || (stride & (stride - 1)) ||
	    !height || height > 512 || (height & (height - 1))) {
		return 0;
	}

	/* Include padding and align the first texel to a PSP cache line.
	 * The allocation belongs to this call until the read succeeds. */
	size_t byte_count = (size_t)stride * height * 2;
	unsigned char *pixels = memalign(64, byte_count);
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
	size_t bytes_read = fread(pixels, 1, byte_count, file);
	fclose(file);

	/* A short file or I/O error leaves some pixels uninitialized. Discard
	 * the temporary image and preserve the previous texture. */
	if (bytes_read != byte_count) {
		free(pixels);
		return 0;
	}

	/* Publish the loaded bytes to the Graphics Engine once per asset. */
	sceKernelDcacheWritebackRange(pixels, byte_count);

	/* Only a complete read may replace the current image. Transfer
	 * ownership to the record before reporting success. */
	themeFreeTexture(texture);
	texture->pixels = pixels;
	return 1;
}

/**
 * @brief Free owned pixels and retain the page layout so it can be reused.
 * @param texture Initialized texture, already cleared record or NULL.
 */
void themeFreeTexture(TexturePage *texture) {
	/* A NULL texture means there is nothing to release. */
	if (texture == NULL) {
		return;
	}

	/* free(NULL) is valid, so this also handles already-empty textures. */
	free(texture->pixels);
	texture->pixels = NULL;
}
