#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Builds a full path without assuming whether the root ends with a slash.
 *
 * Theme state can keep only the root directory, while screens and loaders ask
 * for assets by relative path.
 */
int themeBuildPath(
	const char *themeRoot,
	const char *relativePath,
	char *output,
	size_t outputSize
) {
	size_t rootLength;
	const char *separator;
	int written;

	if (themeRoot == NULL || relativePath == NULL || output == NULL || outputSize == 0) {
		return 0;
	}

	rootLength = strlen(themeRoot);
	separator = "";
	if (rootLength > 0 && themeRoot[rootLength - 1] != '/') {
		separator = "/";
	}

	written = snprintf(output, outputSize, "%s%s%s", themeRoot, separator, relativePath);
	if (written < 0 || (size_t)written >= outputSize) {
		output[0] = '\0';
		return 0;
	}

	return 1;
}

/*
 * Loads exactly width * height RGBA pixels from a raw file.
 *
 * Raw files have no metadata, so a short read means the asset does not match
 * the dimensions the code expects.
 */
int themeLoadRgba8888Texture(
	const char *path,
	int width,
	int height,
	int stride,
	ThemeTexture *texture
) {
	FILE *file;
	size_t byteCount;
	size_t bytesRead;
	unsigned char *pixels;

	if (path == NULL || texture == NULL || width <= 0 || height <= 0 || stride < width) {
		return 0;
	}

	byteCount = (size_t)stride * (size_t)height * 4u;
	pixels = (unsigned char *)malloc(byteCount);
	if (pixels == NULL) {
		return 0;
	}

	file = fopen(path, "rb");
	if (file == NULL) {
		free(pixels);
		return 0;
	}

	bytesRead = fread(pixels, 1, byteCount, file);
	fclose(file);

	if (bytesRead != byteCount) {
		free(pixels);
		return 0;
	}

	themeFreeTexture(texture);
	texture->pixels = pixels;
	texture->width = width;
	texture->height = height;
	texture->stride = stride;

	return 1;
}

/*
 * Frees loaded texture memory and leaves a predictable empty texture behind.
 */
void themeFreeTexture(ThemeTexture *texture) {
	if (texture == NULL) {
		return;
	}

	free(texture->pixels);
	texture->pixels = NULL;
	texture->width = 0;
	texture->height = 0;
	texture->stride = 0;
}
