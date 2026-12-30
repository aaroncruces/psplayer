/**
 * @file cover.h
 * @brief Get a square picture for the selected album or MP3.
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
 * in order. If none works, try the front cover in each MP3 instead.
 * Main calls cover_publish() after a track reply, before showing its title.
 * During the walk the worker has a separate scratch page. Settings
 * can restart the walk with cover_rebuild() to replace good files too.
 * Main also calls cover_publish() for artwork replies so that replacing
 * the current song's cover never overlaps a draw.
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
 * Call from the file thread. A second song can keep a shared folder
 * picture without reading any pixels. Embedded pictures belong to one MP3.
 * Coming back after another album checks the file sizes and dates first.
 * A miss returns immediately. If the startup walk reaches this folder
 * later, cover_step() can supply the picture through a separate reply.
 * For an MP3 without a folder cover, look up its full name. The worker
 * stages new colors separately until main accepts the track reply.
 * The display page belongs to cover.c for the life of the player. Callers
 * never free it.
 *
 * @param song Full path for an MP3, NULL for other formats. Borrowed for the call.
 * @param folder Nonempty folder path shorter than MUSIC_PATH_SIZE, valid for
 *        the whole call.
 * @param cancelled Address of the number main sets to 1 when a newer song
 *        takes priority or the player exits.
 * @return Address of the finished square, or NULL on cancellation or if
 *        no picture worked.
 */
const TextureRegion *cover_load(const char *folder, const char *song, const atomic_uint *cancelled);

/**
 * @brief Accept or discard one complete set of cached colors between frames.
 *
 * Call on main after the file worker finishes a song or artwork job.
 * A rapid skip can leave a complete picture for the wrong track. Pass zero
 * then to discard its temporary rows. Never call during a worker read.
 *
 * @param accept Nonzero only while this track is still selected.
 */
void cover_publish(int accept);

/** Main keeps scheduling short steps until DONE. WAIT means the current
 * album still needs memory, so let other jobs run before trying again. */
typedef enum cover_progress { COVER_MORE, COVER_WAIT, COVER_DONE, COVER_PARTIAL } CoverProgress;

/**
 * @brief Give startup one turn on the file worker between user requests.
 *
 * Begin once the library has assigned final album numbers. Keep the walk
 * alive across song changes and stop scheduling it after COVER_DONE. On a low memory reply, space
 * out retries. The caller can still queue a song immediately.
 *
 * @param cancelled Borrow main's request to yield to a newer job or exit.
 * @param[out] ready Borrowed screen square only if the selected album just
 *        gained a cover. NULL leaves the current song and picture alone.
 * @return Continue, wait for RAM or finish. PARTIAL ends a manual pass with a warning.
 */
CoverProgress cover_step(const atomic_uint *cancelled, const TextureRegion **ready);

/**
 * @brief Force the next complete picture walk to regenerate healthy entries too.
 *
 * Call once on main between jobs, after closing the previous walk.
 * For example, replacing a JPEG with another of the same size and date
 * normally leaves its cache valid. A rebuild reads the JPEG regardless.
 * Playback can still borrow the old picture while conversion runs.
 */
void cover_rebuild(void);

/**
 * @brief Close the current folder and release the startup walk.
 *
 * Call on the worker when finished or on main once the worker is quiet
 * before sleep. Releasing the temporary page leaves the displayed cover
 * intact. A later turn can restart from the first album.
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
