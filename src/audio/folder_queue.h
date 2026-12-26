/**
 * @file
 * @brief Main-thread playback order for one folder.
 *
 * The browser owns the visible rows. The queue copies the selected folder's
 * MP3 names so a directory change cannot invalidate the current selection.
 * The decoder owns playback of just one file. See specs/002-folder-playback.md.
 */
#pragma once

/** Maximum browser entries and maximum queued tracks, including the current one. */
#define FOLDER_CAPACITY 128
/** Filename capacity in bytes, including the terminating zero. */
#define TRACK_NAME_SIZE 256
/** Directory capacity in bytes, including the terminating zero. */
#define MUSIC_PATH_SIZE 1024

/**
 * @brief Prepare the optional one-track demo during startup, leaving audio idle.
 * @return 1 if demo/track.mp3 opened and the queue contains that file,
 *         0 if the caller should open Home instead.
 *
 * Call once before any user selection. Opening the file does not validate
 * its MP3 frames. Decoding starts when the listener presses Cross.
 */
int folder_queue_prepare_demo(void);

/**
 * @brief Request playback of the current selection from its beginning.
 *
 * Does nothing before the first selection. A stopped or finished song is
 * still selected. Use mp3_toggle_pause() to keep the current position.
 * Check mp3_state() for asynchronous errors.
 */
void folder_queue_play(void);

/**
 * @brief Replace the playback order and request the selected MP3.
 * @param directory Terminated directory path shorter than MUSIC_PATH_SIZE bytes.
 * @param names Array of count terminated filenames in the displayed order.
 *              Each name must fit in TRACK_NAME_SIZE bytes including its zero.
 * @param count Number of MP3s, from 1 through FOLDER_CAPACITY.
 * @param selected Zero-based position among files after excluding directories.
 * @return 1 if the selection was accepted, 0 for invalid lengths or indexes.
 *
 * Pass valid pointers throughout the call. Validation happens before the
 * old queue changes. The caller can reuse all strings and the pointer array
 * after return. Playback can still fail later in the audio thread.
 */
int folder_queue_start(const char *directory, const char *const names[], int count, int selected);

/**
 * @brief Start an adjacent track without moving the browser cursor.
 * @param direction -1 for previous or 1 for next.
 * @return 1 when a new selection was requested, 0 for idle playback,
 *         an invalid direction or a position outside the list.
 *
 * Moving while paused starts the new song. The list never wraps.
 */
int folder_queue_skip(int direction);

/**
 * @brief Convert the internal index to the track number shown on screen.
 * @return One-based position, or zero before any selection.
 */
int folder_queue_position(void);

/**
 * @brief Get the size of the saved playback order.
 * @return Number of MP3s, including the current one, or zero for an empty queue.
 */
int folder_queue_count(void);
