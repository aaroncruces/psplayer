/**
 * @file
 * @brief Display data for one selected MP3, owned by the UI thread.
 *
 * The queue selects the song. The file worker prepares a private result
 * that main publishes after checking cancellation. Drawing needs no I/O.
 * See specs/003-now-playing.md for the path from selection to display.
 */
#pragma once

#include "lib/graphics/texture.h"

/** Visible width and height of the square thumbnail, in pixels. */
#define COVER_SIZE 168
/** Power-of-two width and height of the RGB565 texture in memory. */
#define COVER_TEXTURE_SIZE 256

/** Text fields have room for 95 bytes plus a terminating zero. */
typedef struct track_info {
    char title[96];              /**< TIT2, falling back to the filename. */
    char artist[96];             /**< TPE1, empty when unavailable. */
    char album[96];              /**< TALB, falling back to the folder name. */
    unsigned int duration;       /**< Whole seconds from TLEN, zero if unknown. */
    const TextureRegion *cover;  /**< Borrowed crop or NULL for the placeholder. */
} TrackInfo;

/**
 * @brief Clear previous metadata and derive fallback labels without I/O.
 * @param[out] info Private worker result or UI-owned track.
 * @param folder Directory containing the track.
 * @param path Path including the filename.
 */
void track_info_defaults(TrackInfo *info, const char *folder, const char *path);

/**
 * @brief Prepare up to 4 KiB of ID3 tags and one folder thumbnail.
 * @param[out] info Worker-owned output, borrowed by main after completion.
 * @param folder Nonempty directory searched for cover.jpg then cover.png.
 * @param path MP3 path, including the directory.
 * @return 1 if the MP3 opened, 0 when only fallback text is available.
 *
 * Call only on the file worker after the UI relinquishes the previous
 * thumbnail. Both input strings must remain valid for the whole call.
 */
int track_info_load(TrackInfo *info, const char *folder, const char *path);
