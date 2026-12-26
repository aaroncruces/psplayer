/**
 * @file cover.h
 * @brief Get a square cover for the selected song's folder.
 *
 * There are three different sizes to keep straight. The original image can
 * be up to 512 pixels on either side. The screen shows a 168-pixel square.
 * The PSP graphics chip reads that square from a larger 256-pixel square in
 * memory. The extra space at the right and bottom stays outside the visible
 * picture.
 *
 * Only the background file thread calls cover_load(). The result tells the
 * drawing code where to find the square. It does not give the caller another
 * copy. If there is no usable picture, the screen can draw the empty cover
 * instead.
 */
#pragma once

#include "lib/graphics/texture.h"
#include <stdatomic.h>

/** Visible square in texels. The screen draws this crop at natural size. */
#define COVER_SIZE 168
/** Power-of-two side of the texture page, including unused padding. */
#define COVER_TEXTURE_SIZE 256

/**
 * @brief Find the best available cover or report that the screen needs a
 *        placeholder.
 *
 * Call from the file thread after the previous frame is finished and its
 * track has released the picture. The result points into storage shared by
 * all songs. Never free it. A later request for another folder can change
 * every color behind that same address.
 *
 * @param folder Nonempty folder path shorter than MUSIC_PATH_SIZE, valid for
 *        the whole call.
 * @param cancelled Address of the number main sets to 1 when a newer song
 *        takes priority or the player exits.
 * @return Address of the finished square, or NULL on cancellation or if
 *        neither picture worked.
 */
const TextureRegion *cover_load(const char *folder, const atomic_uint *cancelled);
