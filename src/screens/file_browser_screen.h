/**
 * @file file_browser_screen.h
 * @brief Open the music browser and show a list once it is safe to read.
 *
 * A directory can take longer to read than one display refresh. After
 * file_browser_open(), main can keep handling buttons while the file thread
 * prepares the rows. Pass its answer to file_browser_accept(). Once
 * file_browser_ready() is true, the drawing function can use the list.
 *
 * Call file_browser_refresh() before the normal worker poll. This can
 * update the top-level list while the listener stays inside an album.
 *
 * START opens options at the top of Playlist or on a folder or song. If the worker
 * returns an edit, pass the result to file_browser_edit_done() before
 * drawing. The highlighted file can change on success.
 *
 * Playlist uses the same controls, song rows and footer. Its first
 * level combines the startup scan with a Now Playing shortcut while
 * a queue exists. Opening the shortcut borrows the current order at its
 * exact song, including after Stop. Confirm opens an album or local
 * playlist, and another Confirm chooses a song. Back returns to the
 * original collection row without changing Browse or the playing order.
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
 * During a scan Browse keeps the last frame and Playlist shows Loading.
 * In both cases suspend the idle timer and keep accepting Back and
 * SELECT. A true answer can mean a completed empty directory or an error
 * message.
 *
 * @return 1 when safe to draw, 0 while waiting for the worker.
 */
int file_browser_ready(void);

/**
 * @brief Ask whether the listener has opened an item on this tab.
 *
 * Call on main before counting idle time. A highlighted album still
 * belongs to the top level until Cross or Right opens it. The caller
 * checks playback, input and the chosen delay separately.
 *
 * @return One inside a loaded list, zero at either root or on a warning.
 */
int file_browser_idle_allowed(void);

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
 * START on a song or folder lets you extend Now Playing or a saved mix.
 * Remove is offered only inside the shortcut or an open saved mix.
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
 * Draw Playlist even while loading. For Browse, wait for file_browser_ready().
 * This uses the rows main already received and never opens a file while
 * drawing. Song rows keep the queue number and show their format with
 * a badge. Moving the highlight replaces both the note and the badge.
 * The full filename stays available for playback.
 */
void file_browser_screen_render(void);

/**
 * @brief Refit the Playlist window after a confirmed file change.
 *
 * Call on main with the worker's nonzero edit result. An error leaves
 * the selection where it was and the menu explains what happened.
 * @param result One on success, negative on failure.
 */
void file_browser_edit_done(int result);

/**
 * @brief Remove the shortcut when the last song ends on any tab.
 *
 * Main calls this after clearing the queue. If the listener opened
 * the shortcut, return to the normal collection list. A separately
 * opened album or mix still belongs to the listener. Keep it open,
 * even when it happens to contain the last song.
 */
void file_browser_queue_ended(void);

/**
 * @brief Point the open Now Playing shortcut at the current queue.
 *
 * On main, call after replacing an album with its own editable order.
 * Only an open shortcut changes. An album opened directly retains its
 * original entries and cursor even when it supplied the current song.
 */
void file_browser_sync_queue(void);

/**
 * @brief Refresh a saved playlist after the worker confirms a write.
 *
 * Call on main before returning to navigation. If that exact mix is
 * open, wait for its normal folder reply. The playing queue is independent.
 * @param path Full saved playlist path, borrowed until return.
 */
void file_browser_refresh_mix(const char *path);

/**
 * @brief Install a pending library between file jobs on main.
 *
 * Call even on another tab so a cached list can become available before
 * the first visit. An open menu delays the handoff until names are safe
 * to replace. If a selected mix vanished, its playback copy survives.
 * @return One on a list change, zero when the current view is still valid.
 */
int file_browser_refresh(void);
