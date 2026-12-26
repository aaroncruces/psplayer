/**
 * @file track_info.h
 * @brief Describe the information Now Playing can display about one song.
 *
 * A TrackInfo contains its own letters for the title, artist and album. Copy
 * it and you get another copy of those letters. The cover field holds only
 * an address. Two copies of TrackInfo still point at the same picture.
 *
 * Start with track_info_defaults() when a new song is chosen. The file
 * thread can then call track_info_load() on a separate record. Main accepts
 * that record only if the listener is still on that song.
 */
#pragma once

#include "cover.h"

/** Text fields have room for 95 bytes plus a terminating zero. */
typedef struct track_info {
    char title[96];              /**< TIT2, falling back to the filename. */
    char artist[96];             /**< TPE1, empty when unavailable. */
    char album[96];              /**< TALB, falling back to the folder name. */
    unsigned int duration;       /**< Whole seconds from TLEN, zero if unknown. */
    const TextureRegion *cover;  /**< Address of the cover rectangle. NULL means show the placeholder. */
} TrackInfo;

/**
 * @brief Show a useful name immediately, even before opening the MP3.
 *
 * Call when changing songs, after the graphics chip has finished using the
 * old picture. The new record has a filename, a folder name, an empty
 * artist, zero duration and no cover. Those are safe to display while
 * waiting.
 *
 * @param[out] info Track record to fill, either on screen or in the file thread.
 * @param folder Directory containing the track.
 * @param path Path including the filename.
 */
void track_info_defaults(TrackInfo *info, const char *folder, const char *path);

/**
 * @brief Read the song's details and try to find a picture beside it.
 *
 * Run on the file thread. Keep the folder, path and cancellation flag alive
 * until the call returns. Check the return value to see whether the song
 * opened and info->cover to see whether a picture loaded. Discard cancelled
 * answers even if the file opened.
 *
 * @param[out] info Record the file thread fills before telling main it is
 *        ready.
 * @param folder Nonempty directory searched for cover.jpg then cover.png.
 * @param path MP3 path, including the directory.
 * @param cancelled Address of the number main sets to 1 when it no longer
 *        needs this song.
 * @return 1 if the MP3 opened, 0 when only fallback text is available.
 */
int track_info_load(TrackInfo *info, const char *folder, const char *path,
                    const atomic_uint *cancelled);
