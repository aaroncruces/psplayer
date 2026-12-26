/**
 * @file
 * @brief Main-thread directory listing, selection and playback strip.
 *
 * This screen borrows a published list. The playback queue retains it
 * when the user picks a song and then opens another folder.
 */
#pragma once

#include "files/music_folder.h"

/**
 * @brief Request the current folder, resetting the cursor and scroll position.
 *
 * Start at ms0:/MUSIC and try the app-relative MUSIC directory if opening
 * that root fails. Keep at most FOLDER_CAPACITY entries before sorting.
 * Empty, inaccessible and truncated lists are indicated on screen.
 */
void file_browser_open(void);

/**
 * @brief Accept completed rows and their resolved path on the UI thread.
 * @param result Static worker result, valid until the next scan.
 */
void file_browser_accept(const MusicFolder *result);

/**
 * @brief Check whether a Files redraw can use the current listing.
 * @return 1 when safe to draw, 0 while waiting for the worker.
 */
int file_browser_ready(void);

/**
 * @brief Restore the browser when leaving Now Playing.
 *
 * Reuse populated rows and their cursor. Reload an empty listing, including
 * the first visit and a previous failed read.
 */
void file_browser_resume(void);

/**
 * @brief Move the cursor, open a directory or select a song.
 * @param pressed Newly pressed PSP_CTRL_* bits from one controller sample.
 * @return 1 if navigation, selection or a notice needs a frame, otherwise 0.
 *
 * Circle goes up a directory or returns Home at the root. Cross on a song
 * pins the current order, keeping the cursor in place.
 */
int file_browser_screen_update(unsigned int pressed);

/**
 * @brief Draw up to eight rows and the playback strip into the back buffer.
 *
 * Reads cached rows and the UI playback sample. The main loop owns buffer swaps.
 */
void file_browser_screen_render(void);
