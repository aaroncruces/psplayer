/**
 * @file file_browser_screen.h
 * @brief Open the music browser and show a list once it is safe to read.
 *
 * A directory can take longer to read than one display refresh. After
 * file_browser_open(), main can keep handling buttons while the file thread
 * prepares the rows. Pass its answer to file_browser_accept(). Once
 * file_browser_ready() is true, the drawing function can use the list.
 *
 * The Browse tab opens MUSIC on the Memory Stick, then PSP/MUSIC or the
 * local MUSIC folder if the previous location cannot be opened. Left or Circle
 * at any of these roots stays there. Inside an album it goes up one level.
 * Go up from Jazz with song seven highlighted. The browser remembers
 * that path in RAM, highlights Jazz in its parent and finds song seven
 * by name on reentry. A different path can replace that memory. Opening
 * Now Playing leaves both the folder and cursor alone.
 */
#pragma once

#include "files/music_folder.h"
#include "input/controls.h"

/**
 * @brief Ask for a fresh list of the current directory.
 *
 * Call after changing folders or to refresh the current one. This starts the
 * request. Wait for file_browser_ready() before trying to show the answer.
 */
void file_browser_open(void);

/**
 * @brief Start using the list the background reader just finished.
 *
 * Pass the completed folder from the worker reply. The browser reads the
 * rows where they already live. Keep that memory intact until
 * file_browser_open() gives it up. A name along the last path takes
 * precedence over the default first row. A missing name leaves the
 * supplied row alone. Badge updates never call here.
 *
 * @param row Valid restored row or zero for a fresh or empty folder.
 * @param result Static worker result, valid until the next scan.
 */
void file_browser_accept(const MusicFolder *result, int row);

/**
 * @brief Tell main whether Files has something safe to draw.
 *
 * When false, keep the last image on the LCD and continue accepting Back and
 * SELECT. A true answer can mean a completed empty directory or an error
 * message.
 *
 * @return 1 when safe to draw, 0 while waiting for the worker.
 */
int file_browser_ready(void);

/**
 * @brief Return to the folder the listener was browsing.
 *
 * Call on the way back from Now Playing. A populated list keeps its scroll
 * position. If a scan starts, keep checking file_browser_ready() before
 * drawing.
 */
void file_browser_resume(void);

/**
 * @brief Move the highlight, go back, open a folder or start a song.
 *
 * Pass one set of actions from controls_read(). Use the return value to
 * request a new picture. Moving the cursor alone does not change the playing
 * order. Cross on the playing row pauses it and a second press resumes.
 * Cross on another song starts that file and selects its folder for skips.
 * Right opens folders only. On a song it leaves playback unchanged.
 *
 * @param actions InputAction bits for this turn, supplied by controls_read().
 * @return 1 if navigation, selection or a notice needs a frame, otherwise 0.
 */
int file_browser_screen_update(unsigned int actions);

/**
 * @brief Draw the folder name, up to eight rows and the playback summary.
 *
 * Call inside an open drawing frame once file_browser_ready() returns true.
 * This uses the rows main already received and never opens a file while
 * drawing. Song rows keep the queue number and show their format with
 * a badge. Moving the highlight replaces both the note and the badge.
 * The full filename stays available for playback.
 */
void file_browser_screen_render(void);
