/**
 * @file session.h
 * @brief Reopen the album you heard last, with the speakers silent.
 *
 * Only main uses these calls. After the optional demo probe misses, call
 * session_scan(). If it returns one, pass the file worker's next folder
 * to session_restore(). Either call can fail, for example if the album was
 * removed. Keep Now Playing empty and prepare the root list for Browse.
 *
 * A bookmark in store/session.ini contains [session], path and seconds.
 * For example, seconds=118 puts 01:58 on the clock. A missing INI lets
 * the first run import an older session.bin. If the album still exists,
 * normal exit replaces that old save with the text version.
 *
 * During playback, call session_remember() when sound starts. It keeps a
 * private filename in RAM so browsing elsewhere cannot change the song
 * we remember. Only session_save() at orderly shutdown writes the file.
 */
#pragma once

#include "files/music_folder.h"

/**
 * @brief Ask the file worker to list the saved album.
 *
 * Call once at startup with the worker idle. A song can move from row
 * 2 to row 3, so the saved path must match a name in a new listing.
 * Invalid INI content leaves Now Playing empty and the file untouched.
 *
 * @return 1 if a folder reply is due, 0 for missing or unusable state.
 */
int session_scan(void);

/**
 * @brief Select the saved song and request its labels and cover.
 *
 * A match puts the Browse cursor on the song behind Now Playing. Poll
 * again for the track details before showing Now Playing. No sound starts.
 *
 * @param album Finished listing from session_scan(), borrowed by the queue.
 * @return 1 if waiting for details, 0 to open the music root instead.
 */
int session_restore(const MusicFolder *album);

/**
 * @brief Remember the song that just started without writing to storage.
 *
 * Call when the player reports actual playback. Moving the cursor or
 * unsuccessfully opening another song must leave this name alone.
 */
void session_remember(void);

/**
 * @brief Save the last confirmed path and whole seconds on normal exit.
 *
 * Call once after the workers stop. Restoring a song and exiting at the
 * same time without playback skips the write. A pending conversion is
 * saved even on a silent exit. A storage error never prevents shutdown.
 */
void session_save(void);
