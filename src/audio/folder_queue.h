/**
 * @file folder_queue.h
 * @brief Use the songs in a folder as the playback queue.
 *
 * A queue is the list the player follows when you press Next or a song
 * finishes. In Files you select a row, which might be a folder or a song. In
 * Now Playing you see a song number, which leaves out the folders.
 *
 * Ask folder_queue_scan_target() where the file thread may put the next
 * list. After it has finished, pass the chosen row to folder_queue_start().
 * You can then browse other folders without changing what comes next.
 */
#pragma once

#include "files/music_folder.h"
#include "track_info.h"

/**
 * @brief Choose the list that is safe to overwrite with new filenames.
 *
 * Ask again before each scan. Starting playback can change which of the two
 * lists the player is using. Wait for the file worker to finish before
 * reading the rows it places here.
 *
 * @return Address of the list that playback is not using. It stays in
 *         memory for the whole run, but later scans can replace its rows.
 */
MusicFolder *folder_queue_scan_target(void);

/**
 * @brief Make the startup demo look like an ordinary one-song folder.
 *
 * Use only at startup, before Files has begun scanning. Give it the
 * successful demo reply while that reply is still available. The text is
 * copied, and the picture stays in the cover buffer.
 *
 * @param info Details of the demo song found at startup.
 */
void folder_queue_prepare_demo(const TrackInfo *info);

/**
 * @brief Start the selected song again from the beginning.
 *
 * Call for a fresh start after Stop or Finished. To continue at a paused
 * position use mp3_toggle_pause(). An empty queue ignores this request.
 */
void folder_queue_play(void);

/**
 * @brief Make the selected row the current song and keep its folder for
 *        playback.
 *
 * Pass the completed list and the highlighted row from Files. After a
 * successful choice, get a new scan target before filling another list. A
 * directory or an invalid row leaves the current song alone. Choosing a
 * different folder immediately removes the previous album's details.
 *
 * @param folder Completed list from folder_queue_scan_target().
 * @param selected Zero-based browser row including directories.
 * @return 1 after requesting playback, 0 for an invalid row or folder.
 */
int folder_queue_start(const MusicFolder *folder, int selected);

/**
 * @brief Move to the previous or next song if it exists.
 *
 * Use -1 for Left and 1 for Right or automatic advance. A successful move
 * starts the new song even if the previous song was paused. Going past an
 * end leaves the selection unchanged. The number changes immediately.
 * The displayed title, artist, album and duration change together when
 * the reader answers, so the filename never flashes between tagged songs.
 *
 * @param direction -1 for previous or 1 for next.
 * @return 1 when a new selection was requested, 0 for idle playback,
 *         an invalid direction or a position outside the list.
 */
int folder_queue_skip(int direction);
