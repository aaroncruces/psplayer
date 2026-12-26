/**
 * @file
 * @brief Main-thread directory listing, selection and playback strip.
 *
 * This screen owns the visible rows. The playback queue keeps its own
 * filenames so the user can browse another folder during playback.
 */
#pragma once

/**
 * @brief Read the current folder, resetting the cursor and scroll position.
 *
 * Start at ms0:/MUSIC and try the app-relative MUSIC directory if opening
 * that root fails. Keep at most FOLDER_CAPACITY entries before sorting.
 * Empty, inaccessible and truncated lists are indicated on screen.
 */
void file_browser_open(void);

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
 *
 * Circle goes up a directory or returns Home at the root. Cross on a song
 * gives the queue a copy of the current order, keeping the cursor in place.
 */
void file_browser_screen_update(unsigned int pressed);

/**
 * @brief Draw up to eight rows and the playback strip into the back buffer.
 *
 * Reads cached rows and player state. The main loop owns buffer swaps.
 */
void file_browser_screen_render(void);
