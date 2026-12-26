/**
 * @file
 * @brief Retain a published folder for playback while browsing elsewhere.
 *
 * The UI owns the two buffer lifetimes. The file worker may fill only the
 * unselected folder. The decoder receives a private path, never a row.
 */
#pragma once

#include "files/music_folder.h"
#include "track_info.h"

/**
 * @brief Choose a writable buffer after the browser gives up its current rows.
 * @return Static folder that is independent of the current playback order.
 *
 * Pass it to file_worker_scan. The worker serializes writes, including
 * cancellation followed by a new request for the same buffer.
 */
MusicFolder *folder_queue_scan_target(void);

/**
 * @brief Install the optional one-song selection without starting playback.
 * @param info Completed metadata from the successful startup probe.
 */
void folder_queue_prepare_demo(const TrackInfo *info);

/** @brief Replay the current selection, reusing its metadata. Ignore an empty queue. */
void folder_queue_play(void);

/**
 * @brief Adopt the playable suffix of a sorted, published folder.
 * @param folder Static listing obtained from folder_queue_scan_target().
 * @param selected Zero-based browser row including directories.
 * @return 1 after requesting playback, 0 for an invalid row or folder.
 */
int folder_queue_start(const MusicFolder *folder, int selected);

/**
 * @brief Start an adjacent track without moving the browser cursor.
 * @param direction -1 for previous or 1 for next.
 * @return 1 when a new selection was requested, 0 for idle playback,
 *         an invalid direction or a position outside the list.
 *
 * Moving while paused starts the new song. The list never wraps.
 */
int folder_queue_skip(int direction);
