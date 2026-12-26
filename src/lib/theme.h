/**
 * @file
 * @brief Load headerless theme files into heap buffers. Each theme page
 *        owns its pixels until replacement or themeFreeTexture().
 */
#pragma once

#include "graphics/texture.h"

/**
 * @brief Load a 16-bit RGB565 background or RGBA4444 panel on the UI thread.
 * @param path Borrowed path to a raw file selected by the theme module.
 * @param texture Theme-owned page with fixed stride, height and format.
 *        Initialize its pixel pointer to NULL before the first load.
 * @return 1 after replacing the pixels, 0 with the old record intact on failure.
 */
int themeLoadTexture(const char *path, TexturePage *texture);

/**
 * @brief Free owned pixels and retain the page layout so it can be reused.
 * @param texture Initialized texture, already cleared record or NULL.
 */
void themeFreeTexture(TexturePage *texture);
