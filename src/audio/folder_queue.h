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
 * In Now Playing, Left and Right follow that queue. A silent selection
 * stays quiet until folder_queue_play() starts the chosen song.
 * An edit to Now Playing copies the original rows into private RAM.
 * Saving a separate playlist never changes the running order.
 */
#pragma once

#include "files/music_folder.h"
#include "track_info.h"

/**
 * @brief Find the album or mix behind Now Playing, even after Stop.
 *
 * On the main thread, use this list together with app_state.queue.position.
 * If the first and third lines of a mix name Dawn, position 3 identifies
 * the second copy. Looking up Dawn by filename would lose that distinction.
 * The list stays protected while it supplies playback. A tab keeping it
 * open after a song change must pass it to folder_queue_scan_target()
 * when the other tab opens a folder.
 * @return Borrowed rows, or NULL before a song is selected or restored, or after the final song.
 */
const MusicFolder *folder_queue_current(void);

/**
 * @brief Find writable rows while the other tab and playback keep theirs.
 *
 * With Jazz playing and Browse open on Piano, opening a mix requires a
 * third slot. If Browse is already showing Jazz, only one slot is busy.
 * Call before each scan and wait for the file worker to finish writing.
 * @param other List retained by the other tab, or NULL at startup.
 * @return A slot for this launch, or NULL if a new slot could not fit.
 */
MusicFolder *folder_queue_scan_target(const MusicFolder *other);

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
 * @brief Play the selected song from the beginning.
 *
 * Use this after Stop or a fresh launch. System wake uses mp3_wake(). To continue at a live
 * paused position use mp3_toggle_pause(). An empty queue ignores this request.
 */
void folder_queue_play(void);

/**
 * @brief Copy the selected song's full path on the main thread.
 *
 * Use this name for a bookmark even while the cursor points elsewhere.
 * The copy survives replacement of the old listing or a later skip.
 *
 * @param[out] path At least MP3_PATH_SIZE bytes. Empty with no selection.
 */
void folder_queue_path(char *path);

/**
 * @brief Ask whether the highlighted row names the current song.
 *
 * Use this on the main thread before giving Cross its meaning. If the
 * song is already playing, pause it. A second press can resume it.
 * The same title in another album still starts a different file.
 *
 * @param folder Completed listing borrowed for the call, or NULL.
 * @param selected Zero-based row in Browse, including folders.
 * @return 1 when folder and filename match the selection, otherwise 0.
 */
int folder_queue_matches(const MusicFolder *folder, int selected);

/**
 * @brief Pin an album and set the song number without requesting sound.
 *
 * At startup find the saved filename in the freshly sorted list. Pass
 * its current row here, then request its labels and art separately.
 * Leave playback idle until the listener presses Cross.
 *
 * @param folder Completed list from folder_queue_scan_target().
 * @param selected Zero-based row including folders.
 * @return 1 when selected, 0 for a bad list, invalid row or known
 *         unsupported song. On failure the old queue stays intact.
 */
int folder_queue_select(const MusicFolder *folder, int selected);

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
 * Use -1 for Left and 1 for Right or automatic advance. While playing,
 * a valid step starts the next song. From Ready or Pause it loads the
 * new labels and cover, leaving Play to start at 00:00. Going past an
 * end leaves the selection unchanged on a manual press. On a natural end,
 * Repeat song replays the current row at zero without loading tags again.
 * Known unsupported entries keep their numbers but are skipped in
 * either direction. Repeat playlist wraps to the first playable row.
 * The new number appears immediately.
 * Within one folder, keep the old labels until the reader replies.
 * Crossing folders releases the picture and shows the new filename.
 *
 * @param direction -1 for previous or 1 for next.
 * @return 1 when a new selection was requested, 0 without a selection,
 *         an invalid direction or a position outside the list.
 */
int folder_queue_skip(int direction);

/**
 * @brief Leave Now Playing empty when the last song runs out.
 *
 * Use this at the natural end or when removing the playing final row. Stop still
 * needs these rows for replay. Release the queue's claim on the list
 * without erasing its entries, since Browse can still be reading them.
 * The tabs protect their own open lists when asking for more rows.
 */
void folder_queue_clear(void);

/**
 * @brief Append to an album’s Now Playing order without touching the folder.
 *
 * Call on main for an album, mix or restored private queue. On
 * success point any open shortcut at folder_queue_current() again and
 * remember the changed order for normal exit. Use the same call for a queue
 * started from a saved playlist. Its file is never changed here.
 * @param path Borrowed song path with a slash before the filename.
 * @param entry Borrowed song row. The queue takes its own copy.
 * @return 1 added, -3 at the song limit, -1 for no album or insufficient RAM.
 */
int folder_queue_add_local(const char *path, const MusicEntry *entry);

/**
 * @brief Append a complete group to Now Playing on the main thread.
 *
 * Pass a completed, song-only scan after the worker replies. For a mix
 * with A, B, A expect all three songs in that order. Free any remaining
 * parent pointers and the temporary group after either result.
 * @param group Owned temporary rows. Transferred strings become NULL.
 * @return One on success, -3 for capacity or -1 with no change to playback.
 */
int folder_queue_extend(MusicFolder *group);

/**
 * @brief Drop only the highlighted occurrence from the private order.
 *
 * Pass the song index from the open shortcut on the main thread.
 * In A, B, A the second A is row 2. Removing B while it plays starts
 * that second A. Update the open cursor before the next frame.
 * @param row Song number counting from zero, excluding directory rows.
 * @return One on success, two when the caller must stop and clear a
 *         playing final row, zero on failure with no playback change.
 */
int folder_queue_remove(int row);

/**
 * @brief Shuffle the current queue on the main thread.
 *
 * Pass a fresh clock reading on each press. The selected song becomes
 * number 1 even if it occurs twice. The borrowed album remains intact.
 * On success refresh any open shortcut and remember the changed queue
 * for normal exit. Never send a new Play command for this edit.
 * @param seed Clock sample for choosing the remaining rows.
 * @return One on success, zero if no order or insufficient memory.
 */
int folder_queue_shuffle(unsigned int seed);
