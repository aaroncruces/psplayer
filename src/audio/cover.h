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
 * instead. After library refresh, one pass tries cover.jpg, cover.jpeg and cover.png
 * in order. During that walk the worker has a separate scratch page.
 * Album files stay untouched. The player keeps one page in RAM and
 * saves reusable rows under cache/artwork/ beside the executable.
 *
 * @verbatim
 *   In RAM, 2 bytes per color            On Now Playing
 *       0          168      256
 *     0 ┌────────────┬────────┐           (19,47)
 *       │   cover    │        │              ┌────────────┐
 *       │ 168 × 168  │ tile¹  │ ── GE ────→  │ 168 × 168  │
 *   168 ├────────────┘        │              └────────────┘
 *       │     unused          │                       (187,215)
 *   256 └─────────────────────┘
 * @endverbatim
 *
 * ¹ The first four rows store the 16 × 16 miniature at x = 168..231.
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
 * A miss returns immediately. If the startup walk reaches this folder
 * later, cover_step() can supply the picture through a separate reply.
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

/** Main keeps scheduling short steps until DONE. WAIT means the current
 * album still needs memory, so let other jobs run before trying again. */
typedef enum cover_progress { COVER_MORE, COVER_WAIT, COVER_DONE } CoverProgress;

/**
 * @brief Give startup one turn on the file worker between user requests.
 *
 * Begin after the library has settled on its final album numbers. Keep the walk alive across song changes
 * and stop scheduling it after COVER_DONE. On a low memory reply, space
 * out retries. The caller can still queue a song immediately.
 *
 * @param cancelled Borrow main's request to yield to a newer job or exit.
 * @param[out] ready Borrowed screen square only if the selected album just
 *        gained a cover. NULL leaves the current song and picture alone.
 * @return Whether to continue, wait for RAM or finish for this launch.
 */
CoverProgress cover_step(const atomic_uint *cancelled, const TextureRegion **ready);

/**
 * @brief Release the startup walk when the file worker exits.
 *
 * Call on the worker after any conversion returns. The scratch page can
 * go away while the display keeps its own picture. Safe after normal completion.
 */
void cover_scan_close(void);

/**
 * @brief Ask from the main loop which dot to light in the footer.
 *
 * Save the last answer to avoid repainting the LCD on every input poll.
 * The return to zero also needs one redraw to erase the indicator.
 *
 * @return Zero while idle, otherwise a clockwise position from 1 through 8.
 */
unsigned int cover_spinner(void);


/* Four mini rows of 16 colors fit in each 88-color strip beside the cover. */
enum { TILE_SIDE = 16, TILE_STRIP = 64, TILE_COLORS = TILE_SIDE * TILE_SIDE };

/**
 * @brief Ask for an album thumbnail while drawing a Playlist row.
 *
 * On main, pass the sorted index. Draw the fallback folder until a later
 * frame receives a valid region. No file is opened from this call.
 * @param index Fixed zero-based album slot, excluding mixes.
 * @param line Playlist line including headings, before subtracting scroll.
 * @param[out] region Borrowed pixels valid until the next worker poll.
 * @return One when the requested picture is ready to draw.
 */
int cover_tile(int index, int line, TextureRegion *region);

/**
 * @brief Schedule one outstanding thumbnail after user requests.
 *
 * Call on main only when the worker is free. A picture still waiting
 * for conversion will get another chance on the next poll.
 * @return One if the worker should run cover_read_tile(), zero otherwise.
 */
int cover_request_tile(void);

/**
 * @brief Read the requested album's four short strips on the file thread.
 *
 * Between request and completion the worker owns a private reply. A read
 * failure leaves the fallback visible without retrying on every frame.
 */
void cover_read_tile(void);

/**
 * @brief Give a completed tile to the graphics chip between frames.
 *
 * Call once on main after the file worker signals completion. When the
 * user has scrolled away, discard an obsolete reply instead.
 */
void cover_accept_tile(void);
