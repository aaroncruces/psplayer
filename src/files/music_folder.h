/**
 * @file
 * @brief Fixed storage for a sorted browser listing and its playback order.
 *
 * A worker fills an unpinned folder. After publication the UI and queue
 * can share it read-only, even when playback outlives the browser view.
 */
#pragma once

/** Limit all visible rows together, including subdirectories. */
#define FOLDER_CAPACITY 128
/** Capacities include the terminating zero byte. */
#define TRACK_NAME_SIZE 256
/** Space for the device prefix and the directory path. */
#define MUSIC_PATH_SIZE 1024

/** The directory reader reuses its buffer, so each retained row owns a name. */
typedef struct music_entry {
    char name[TRACK_NAME_SIZE]; /**< Name without the parent directory. */
    int folder;                 /**< One for a directory, zero for an MP3. */
} MusicEntry;

/** Directories come first. Rows [directories, count) are the playable queue. */
typedef struct music_folder {
    char path[MUSIC_PATH_SIZE];         /**< Actual directory, including fallback. */
    MusicEntry entries[FOLDER_CAPACITY]; /**< Only the first count rows are live. */
    int count;                          /**< Rows retained, from 0 through 128. */
    int directories;                    /**< Index of the first MP3, or count. */
    int truncated;                      /**< Another matching entry existed. */
    const char *notice;                 /**< Borrowed error literal or NULL. */
} MusicFolder;
