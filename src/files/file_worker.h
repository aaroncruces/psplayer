/**
 * @file
 * @brief UI interface to the sleeping PSP file worker.
 *
 * Only main calls this API. One scan and one track request may wait behind
 * the running job. A newer request supersedes work of the same kind.
 */
#pragma once

#include "music_folder.h"
#include "audio/track_info.h"

/** One completed job. A non-NULL folder identifies a directory result. */
typedef struct file_result {
    MusicFolder *folder; /**< Caller-owned scan destination, NULL for a track. */
    TrackInfo track;     /**< Valid for a track, including fallback labels. */
    int opened;          /**< Whether the selected MP3 opened successfully. */
} FileResult;

/** @brief Start the worker once. Return 1 on success, 0 if unavailable. */
int file_worker_start(void);

/**
 * @brief Request a scan without touching the current playback list.
 * @param target Static unpinned folder. Do not read it until publication.
 * @param path Terminated path, copied before return.
 * @return 1 if queued, 0 if unavailable or the path is too long.
 */
int file_worker_scan(MusicFolder *target, const char *path);

/** @brief Discard outstanding directory work when leaving the root. */
void file_worker_cancel_scan(void);

/**
 * @brief Request labels and the existing thumbnail for a new selection.
 * @param path Terminated folder/filename that fits MP3_PATH_SIZE bytes.
 *
 * Clear the UI's old cover reference before requesting a new track.
 */
void file_worker_track(const char *path);

/**
 * @brief Check completed work and dispatch pending jobs without waiting.
 * @return Result borrowed until the next poll, or NULL if nothing is ready.
 */
const FileResult *file_worker_poll(void);

/** @brief Request exit and wait up to 500 ms during application teardown only. */
void file_worker_shutdown(void);
