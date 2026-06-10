#pragma once

#include <stddef.h>

/*
 * Maximum path length used by the small theme helpers.
 *
 * PSP paths can vary depending on emulator or real hardware setup, so this is
 * intentionally roomy while still being fixed-size and simple.
 */
#define THEME_PATH_MAX 256

/*
 * Holds one raw texture loaded from the active theme.
 *
 * pixels points to heap memory owned by this struct. width and height describe
 * the raw texture size, while stride is the number of pixels between rows.
 */
typedef struct ThemeTexture {
	unsigned char *pixels;
	int width;
	int height;
	int stride;
} ThemeTexture;

/*
 * Builds a full theme file path from a theme root and a relative asset path.
 *
 * Returns 1 when the path fits in output, or 0 when the arguments are invalid
 * or the destination buffer is too small.
 */
int themeBuildPath(
	const char *themeRoot,
	const char *relativePath,
	char *output,
	size_t outputSize
);

/*
 * Loads a raw RGBA8888 texture from disk.
 *
 * The caller provides the expected dimensions because raw texture files do not
 * contain headers. The loaded bytes are owned by texture until
 * themeFreeTexture() is called.
 */
int themeLoadRgba8888Texture(
	const char *path,
	int width,
	int height,
	int stride,
	ThemeTexture *texture
);

/*
 * Releases memory owned by a ThemeTexture and resets it to an empty value.
 */
void themeFreeTexture(ThemeTexture *texture);
