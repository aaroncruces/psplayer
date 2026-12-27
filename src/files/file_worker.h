/**
 * @file file_worker.h
 * @brief Ask for a folder list or song details without stopping the main
 *        loop.
 *
 * Use file_worker_scan() when the listener enters a folder. Use
 * file_worker_track() when they choose a song. Both save a request. Keep
 * calling file_worker_poll() on each turn of the main loop. That call starts
 * waiting work as well as checking for answers.
 *
 * A NULL answer means there is nothing to read yet. When you get a
 * FileResult, look at its folder field. A folder address means a list of
 * rows. A NULL folder means song details. Read or copy the answer before the
 * next poll, because there is only one place for answers.
 */
#pragma once

#include "music_folder.h"
#include "audio/track_info.h"

/** One completed job. A non-NULL folder identifies a directory result. */
typedef struct file_result {
    MusicFolder *folder; /**< Caller-owned scan destination, NULL for a track. */
    TrackInfo track;     /**< Valid for a track, including fallback labels. */
    int opened;          /**< Whether the selected song opened successfully. */
} FileResult;

/**
 * @brief Start the background reader used by Files and Now Playing.
 *
 * Call once at startup. If it returns zero, do not wait for a reply that
 * cannot arrive. Browse can still show a message explaining
 * that the folder is unavailable.
 *
 * @return 1 on success, 0 if unavailable.
 */
int file_worker_start(void);

/**
 * @brief Remember which folder to list and where to put its rows.
 *
 * Pass a buffer from folder_queue_scan_target() after letting go of the
 * browser's previous rows. A return of one means we saved the request. Wait
 * for a FileResult with that folder address before displaying the rows.
 *
 * @param target List from folder_queue_scan_target(). Wait for the reply
 *        before reading it.
 * @param path Path to the folder. The function saves its own copy.
 * @return 1 if queued, 0 if unavailable or the path is too long.
 */
int file_worker_scan(MusicFolder *target, const char *path);

/**
 * @brief Tell the background reader that we have left the requested folder.
 *
 * Use when leaving Files. The worker may be finishing a read when this call
 * returns. Keep calling file_worker_poll() so it can see DONE and let the
 * next job use the rows safely.
 */
void file_worker_cancel_scan(void);

/**
 * @brief Ask for the title, artist, album and picture of the selected song.
 *
 * Pass the full song path including the slash before its filename. The
 * worker makes its own copy so your temporary string may go away. Within
 * one album you can keep showing the last complete labels until the reply.
 * On rejection show the new filename because no reply will arrive.
 *
 * @param path Folder and filename, including the final zero, within
 *        MP3_PATH_SIZE bytes.
 * @return 1 if queued, 0 for an unavailable worker or an unusable path.
 */
int file_worker_track(const char *path);

/**
 * @brief Check for an answer and start the next job when the reader is free.
 *
 * Call on every turn of the main loop. If the answer has a folder, pass it
 * to Files. For a song, copy the TrackInfo before calling again. This copies
 * the text, but the cover still points at the one picture the worker can
 * replace.
 *
 * @return Address of the reply until the next poll, or NULL if none is ready.
 */
const FileResult *file_worker_poll(void);

/**
 * @brief Give the reader a chance to finish and leave its loop before the
 *        player exits.
 *
 * Call once after the main loop ends. This is the only place main waits for
 * the file thread. If the wait expires the program should continue exiting,
 * without trying to start another job.
 */
void file_worker_shutdown(void);
