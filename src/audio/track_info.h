/**
 * @file
 * @brief Display data for one selected MP3, owned by the UI thread.
 *
 * The queue selects the song. This module reads the metadata and prepares a
 * cover. Now Playing borrows the result without opening files during drawing.
 * See specs/003-now-playing.md for the path from selection to display.
 */
#pragma once

/** Width, height and row stride of the square thumbnail, in pixels. */
#define COVER_SIZE 168

/** Text fields have room for 95 bytes plus a terminating zero. */
typedef struct track_info {
    char title[96];              /**< TIT2, falling back to the filename. */
    char artist[96];             /**< TPE1, empty when unavailable. */
    char album[96];              /**< TALB, falling back to the folder name. */
    unsigned int duration;       /**< Whole seconds from TLEN, zero if unknown. */
    const unsigned char *cover;  /**< Borrowed RGB565 bytes, or NULL for the placeholder. */
} TrackInfo;

/**
 * @brief Replace the current display data when the selected file changes.
 * @param folder Nonempty directory searched for cover.jpg then cover.png.
 * @param path MP3 path as seen by the UI thread, including the directory.
 * @return 1 if the MP3 opened, 0 if opening failed and only defaults remain.
 *
 * Both strings must be terminated and remain valid until this call returns.
 * Reads up to 4 KiB of tag data. A missing tag or failed cover decode still
 * permits playback. This synchronous operation belongs outside the draw loop.
 */
int track_info_load(const char *folder, const char *path);

/**
 * @brief Borrow the display data for the currently selected song.
 * @return Address of a static record, zero-initialized before the first load.
 *
 * Read it on the UI thread. The next load can replace every field and reuse
 * the pixel buffer. Callers must never free the record or the cover.
 */
const TrackInfo *track_info_get(void);
