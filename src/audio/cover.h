/**
 * @file cover.h
 * @brief Get a square cover for the selected song's folder.
 *
 * A 1200 by 1200 cover.jpg can supply a 300 by 300 image during decoding.
 * The screen shows a 168-pixel square.
 * The PSP graphics chip reads that square from a larger 256-pixel square in
 * memory. The extra space at the right and bottom stays outside the visible
 * picture.
 *
 * Only the background file thread calls cover_load(). The result tells the
 * drawing code where to find the square. It does not give the caller another
 * copy. If there is no usable picture, the screen can draw the empty cover
 * instead. The worker tries cover.jpg, cover.jpeg and cover.png in order.
 * Album files stay untouched. The player keeps one page in RAM and
 * saves reusable rows under cache/artwork/ beside the executable.
 *
 * @verbatim
 *   In RAM, 2 bytes per color            On Now Playing
 *       0          168      256
 *     0 ┌────────────┬────────┐           (19,47)
 *       │   cover    │        │              ┌────────────┐
 *       │ 168 × 168  │ unused │ ── GE ────→  │ 168 × 168  │
 *   168 ├────────────┘        │              └────────────┘
 *       │     unused          │                       (187,215)
 *   256 └─────────────────────┘
 * @endverbatim
 *
 * The numbers on the far edges mark where drawing stops. The last
 * picture pixel on the LCD is at (186, 214). Even when the source
 * JPEG is large, this one page occupies 128 KiB between songs.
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
 * Call from the file thread. A second song in the same folder can keep
 * showing the finished picture because that lookup reads no new pixels.
 * Coming back after another album checks the file sizes and dates first.
 * Only a missing or invalid saved square needs the image reader module.
 * If saving fails, this call still returns the complete picture in RAM.
 * Before requesting a different folder, let the graphics chip finish and
 * clear the screen's reference to the picture. The new request can replace
 * every color at that address. The storage belongs to cover.c for the
 * life of the player, so callers never free it.
 *
 * @param folder Nonempty folder path shorter than MUSIC_PATH_SIZE, valid for
 *        the whole call.
 * @param cancelled Address of the number main sets to 1 when a newer song
 *        takes priority or the player exits.
 * @return Address of the finished square, or NULL on cancellation or if
 *        no picture worked.
 */
const TextureRegion *cover_load(const char *folder, const atomic_uint *cancelled);
