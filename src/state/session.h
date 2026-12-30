/**
 * @file session.h
 * @brief Reopen the selected song and queue with the speakers silent.
 *
 * Only main uses these calls. After the optional demo probe misses, call
 * session_scan(). If it returns one, pass the file worker's next folder
 * to session_restore(). Either call can fail, for example if the album was
 * removed. Keep Now Playing empty and prepare the root list for Browse.
 *
 * A bookmark in store/session.ini keeps the path under [session].
 * Older players require seconds=0. New readers ignore that key.
 * Use loop=1 to repeat the queue or loop=one for the song. A missing key means
 * play once. An edited queue also records its origin, one-based position and one
 * numbered path per song. The worker reads those rows once on startup.
 * Load settings before session_scan(). For song 3 at 01:58, the first
 * choice selects song 1 at 00:00. The default selects song 3 at 00:00.
 * Opening without a playlist skips the
 * bookmark entirely. A missing INI lets
 * the first run import an older session.bin. If the album still exists,
 * normal exit replaces that old save with the text version.
 *
 * Call session_remember() when sound starts or after a silent step in
 * Now Playing. This updates a private filename in RAM. Moving a Browse
 * highlight leaves it alone. Only session_save() writes it on exit.
 */
#pragma once

#include "files/music_folder.h"

/** Main writes the bookmark here. Only the file worker loads the extra rows. */
#define SESSION_FILE "store/session.ini"

/**
 * @brief Check whether a saved name can safely identify a local song.
 *
 * The worker uses this before opening an entry from an editable INI.
 * A path such as MUSIC/../notes must be rejected before any card access.
 * @param path Borrowed complete name, including its music root.
 * @return One for a local, bounded name, zero for an unsafe or incomplete path.
 */
int session_music_path(const char *path);

/**
 * @brief Ask the file worker to list the saved album.
 *
 * Call once at startup with the worker idle. Opening without a playlist returns zero
 * without opening the bookmark. A song can move from row
 * 2 to row 3, so the saved path must match a name in a new listing.
 * Invalid INI content leaves Now Playing empty and the file untouched.
 *
 * @return 1 if a folder reply is due, 0 to open Browse at the root.
 */
int session_scan(void);

/**
 * @brief Select the first or last played song and request its labels and cover.
 *
 * A plain album also restores the Browse cursor. A saved queue has
 * independent rows, so Browse starts at its own music root. Poll
 * again for the track details before showing Now Playing. No sound starts.
 *
 * @param album Finished listing from session_scan(), borrowed by the queue.
 * @return 1 if waiting for details, 0 to open the music root instead.
 */
int session_restore(const MusicFolder *album);

/**
 * @brief Record a confirmed start, silent song selection, queue edit or end in RAM.
 *
 * Call when playback begins and again after the final song clears the
 * queue. Also call after selecting a different track silently in Now
 * Playing. Manual Stop keeps the selection. Moving a Browse cursor or
 * unsuccessfully opening another song must leave this name alone.
 */
void session_remember(void);

/**
 * @brief Save the last confirmed path and queue on normal exit.
 *
 * Call once after the workers stop. Restoring a song and exiting
 * without playing or changing it skips the write. A pending conversion is
 * saved even on a silent exit. A finished queue leaves only [session]
 * if a previous path needs clearing. A storage error never blocks exit.
 */
void session_save(void);
