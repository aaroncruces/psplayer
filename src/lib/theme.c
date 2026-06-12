#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Returns whether text ends with suffix.
 */
static int hasSuffix(const char *text, const char *suffix) {
	size_t textLength;
	size_t suffixLength;

	/* Missing strings cannot match safely. */
	if (text == NULL || suffix == NULL) {
		return 0;
	}

	/* Measure both strings so the comparison can start at the suffix position. */
	textLength = strlen(text);
	suffixLength = strlen(suffix);
	if (suffixLength > textLength) {
		return 0;
	}

	/* Compare only the tail of text against the requested suffix. */
	return strcmp(text + textLength - suffixLength, suffix) == 0;
}

/*
 * Returns the byte size of one pixel for a supported theme texture format.
 */
static int bytesPerPixel(ThemeTextureFormat format) {
	/* Keep raw-file byte sizes in one place for all supported texture formats. */
	switch (format) {
		case THEME_TEXTURE_RGBA8888:
			return 4;
		case THEME_TEXTURE_RGB565:
			return 2;
		case THEME_TEXTURE_RGBA4444:
			return 2;
		default:
			return 0;
	}
}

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

	/* Reject invalid inputs before inspecting strings or writing output. */
	if (themeRoot == NULL || relativePath == NULL || output == NULL || outputSize == 0) {
		return 0;
	}

	/* Add a slash only when the caller did not already include one. */
	rootLength = strlen(themeRoot);
	separator = "";
	if (rootLength > 0 && themeRoot[rootLength - 1] != '/') {
		separator = "/";
	}

	/* Compose the path and reject truncation so callers never open junk paths. */
	written = snprintf(output, outputSize, "%s%s%s", themeRoot, separator, relativePath);
	if (written < 0 || (size_t)written >= outputSize) {
		output[0] = '\0';
		return 0;
	}

	return 1;
}

/*
 * Loads raw pixels from a file.
 *
 * Raw files have no metadata, so a short read means the asset does not match
 * the dimensions the code expects.
 */
static int themeLoadRawTexture(
	const char *path,
	int width,
	int height,
	int stride,
	ThemeTextureFormat format,
	ThemeTexture *texture
) {
	FILE *file;
	size_t byteCount;
	size_t bytesRead;
	unsigned char *pixels;
	int pixelSize;

	/* Raw textures need valid dimensions because the file carries no header. */
	if (path == NULL || texture == NULL || width <= 0 || height <= 0 || stride < width) {
		return 0;
	}

	/* Convert the detected format into the exact number of bytes to read. */
	pixelSize = bytesPerPixel(format);
	if (pixelSize <= 0) {
		return 0;
	}

	/* Allocate enough heap memory for the full padded texture. */
	byteCount = (size_t)stride * (size_t)height * (size_t)pixelSize;
	pixels = (unsigned char *)malloc(byteCount);
	if (pixels == NULL) {
		return 0;
	}

	/* Open the raw file after allocation so error cleanup stays local. */
	file = fopen(path, "rb");
	if (file == NULL) {
		free(pixels);
		return 0;
	}

	/* Read the whole expected texture and close the file immediately. */
	bytesRead = fread(pixels, 1, byteCount, file);
	fclose(file);

	/* A short read means the raw file does not match the expected dimensions. */
	if (bytesRead != byteCount) {
		free(pixels);
		return 0;
	}

	/* Replace any previous texture owned by this ThemeTexture. */
	themeFreeTexture(texture);
	texture->pixels = pixels;
	texture->width = width;
	texture->height = height;
	texture->stride = stride;
	texture->format = format;

	return 1;
}

/*
 * Loads exactly width * height RGBA8888 pixels from a raw file.
 */
int themeLoadRgba8888Texture(
	const char *path,
	int width,
	int height,
	int stride,
	ThemeTexture *texture
) {
	/* Use the shared raw loader with a fixed RGBA8888 format. */
	return themeLoadRawTexture(path, width, height, stride, THEME_TEXTURE_RGBA8888, texture);
}

/*
 * Loads a raw theme texture after detecting the format from its path.
 */
int themeLoadTexture(
	const char *path,
	int width,
	int height,
	int stride,
	ThemeTexture *texture
) {
	/* Match the filename extension to the raw byte layout on disk. */
	if (hasSuffix(path, ".rgba8888")) {
		return themeLoadRawTexture(path, width, height, stride, THEME_TEXTURE_RGBA8888, texture);
	}

	/* RGB565 files are smaller, then expanded by the framebuffer renderer. */
	if (hasSuffix(path, ".rgb565")) {
		return themeLoadRawTexture(path, width, height, stride, THEME_TEXTURE_RGB565, texture);
	}

	/* RGBA4444 files keep alpha at half the memory cost of RGBA8888. */
	if (hasSuffix(path, ".rgba4444")) {
		return themeLoadRawTexture(path, width, height, stride, THEME_TEXTURE_RGBA4444, texture);
	}

	/* Unknown extensions are rejected so bad theme paths fail predictably. */
	return 0;
}

/*
 * Frees loaded texture memory and leaves a predictable empty texture behind.
 */
void themeFreeTexture(ThemeTexture *texture) {
	/* A NULL texture means there is nothing to release. */
	if (texture == NULL) {
		return;
	}

	/* free(NULL) is valid, so this also handles already-empty textures. */
	free(texture->pixels);
	texture->pixels = NULL;
	texture->width = 0;
	texture->height = 0;
	texture->stride = 0;
	texture->format = THEME_TEXTURE_RGBA8888;
}
