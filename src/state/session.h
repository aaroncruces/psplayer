/**
 * @file session.h
 * @brief Reopen the album you heard last, with the speakers silent.
 *
 * Only main uses these calls. After the optional demo probe misses, call
 * session_scan(). If it returns one, pass the file worker's next folder
 * to session_restore(). Either call can fail, for example if the album was
 * removed. Open Browse at the music root in that case.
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
 * Call once at startup with the worker idle. The saved row number could
 * now point to a different song, so wait for a fresh list of filenames.
 *
 * @return 1 if a folder reply is due, 0 for missing or unusable state.
 */
int session_scan(void);

/**
 * @brief Select the saved song and request its labels and cover.
 *
 * A match puts the cursor on the song and restores the saved tab. Poll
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
 * unsuccessfully opening another MP3 must leave this name alone.
 */
void session_remember(void);

/**
 * @brief Write the last song and current tab once during normal shutdown.
 *
 * Call after the workers stop. A missing song or an unwritable application
 * folder must never keep the listener from exiting.
 */
void session_save(void);
