/**
 * @file collections.h
 * For a confirmed shuffle, send PLAYLIST_SHUFFLE with a saved path
 * and a fresh clock reading. The file thread reorders complete entries
 * in a temporary file. It never borrows the playing queue for this edit.
 *
 * @brief Find a mix or an album by its position in Playlist.
 *
 * For a mix followed by two albums, rows 0, 1 and 2 name real items.
 * The two section headings belong to the screen and take no positions
 * here. On a second launch the file worker can offer the last good list
 * while it checks the card. Main installs either list between jobs, only
 * after menus release their names. Ask collections_ready()
 * first, even for an empty library. Use collections_path() for a visible
 * item and copy its name before the next edit could remove it. For an
 * addition, lend the worker the playlist and song paths until it replies.
 */
#pragma once

#include "music_folder.h"
#include <stdatomic.h>

/** The menu specifies the operation explicitly. A missing song must
 * never turn an append into a request to delete the destination. */
typedef enum playlist_edit {
    PLAYLIST_CREATE, /**< New M3U8, optionally starting with one song. */
    PLAYLIST_APPEND, /**< Add one song or a whole group to an existing M3U or M3U8. */
    PLAYLIST_COPY,   /**< Export every song under a new M3U8 name. */
    PLAYLIST_REPLACE, /**< Replace a selected M3U8 after confirmation. */
    PLAYLIST_EXTEND, /**< Read songs for the private queue, without a file write. */
    PLAYLIST_REMOVE, /**< Omit one playable occurrence without deleting audio. */
    PLAYLIST_SHUFFLE, /**< Reorder playable rows of a confirmed saved list only. */
    PLAYLIST_DELETE  /**< Remove only the confirmed playlist file. */
} PlaylistEdit;

/** Send the worker one choice. Only the small record is copied.
 * For example, removing the second A in A,B,A supplies row 2 and A's
 * path. The menu holds every borrowed name and list until the reply. */
typedef struct playlist_request {
    unsigned int seed; /**< Press time for a saved shuffle. Other edits ignore it. */
    PlaylistEdit kind; /**< Action that decides which fields are needed. */
    const char *path; /**< Destination, or the source path for a RAM addition. */
    const char *song; /**< Full song name for a single addition or removal. */
    int row; /**< Zero-based playable occurrence for removal only. */
    const MusicFolder *queue; /**< Stable order for an explicit save. */
    MusicFolder *group; /**< Temporary rows filled by the worker for a group. */
} PlaylistRequest;

/** The file worker keeps names in a bounded pool. A long library can
 * reach the byte limit before it reaches the number of available rows. */
enum { COLLECTION_LIMIT = 1024 };

typedef struct collection_index {
    const char *paths[COLLECTION_LIMIT]; /**< Albums at the front, mixes at the end. */
    const char *root; /**< First accessible music root, a permanent string or NULL. */
    int albums; /**< Fixed on publication so artwork can advance during edits. */
    int count, mixes; /**< Total selectable rows and length of the first group. */
    int truncated; /**< Show a plus by the count if a name did not fit. */
} CollectionIndex;

extern CollectionIndex collections;

/** Startup alternates worker turns and main-thread handoffs. Two lists
 * can be ready at different times. A cached list lets you listen during
 * discovery. Only the verified order supplies album slots to artwork. */
typedef enum library_step {
    LIBRARY_SCAN,      /**< Read the cache once, then advance up to 64 directory entries. */
    LIBRARY_CACHED,    /**< Main can install last launch's list and resume the walk. */
    LIBRARY_REFRESHED, /**< Main can install a changed list, then request a save. */
    LIBRARY_SAVE,      /**< Worker writes the newly accepted names once. */
    LIBRARY_DONE       /**< Artwork can now use stable album numbers. */
} LibraryStep;

/**
 * @brief Look for albums and saved playlists during a free worker turn.
 *
 * Begin with LIBRARY_SCAN. A cached result needs the same handoff to main
 * as a finished scan. Only the latter can require a new file on disk.
 * On a failed refresh the previous list remains available.
 * @param cancelled Flag owned by main. A newer request can interrupt a walk.
 * @param force Pass one throughout a manual walk to skip restoring cached
 *        rows and request a write even if the songs have the same names.
 * @return The next step for the file scheduler. During a forced walk DONE
 *         without a save means a complete new index could not be built.
 */
LibraryStep collections_scan(const atomic_uint *cancelled, int force);

/**
 * @brief Install a complete list between frames on the main thread.
 *
 * Call once per CACHED or REFRESHED reply with no menu borrowing names.
 * The same song can keep playing even when its album moves down a row.
 * @param row Previous selection or -1 for the independent queue.
 * @return New position, -1 for the shortcut or -2 if the item disappeared.
 */
int collections_publish(int row);

/**
 * @brief Install a closed file in the application directory.
 *
 * Use on the file thread, or on main for controls after worker shutdown. The destination is
 * expanded to a full path for drivers that resolve it from the old file.
 * Only rename a closed file. Handle any existing destination beforehand.
 * @param source Old relative filename, borrowed until this call returns.
 * @param target New relative filename, borrowed for the same time.
 * @return One if moved, zero if the path could not be built or renamed.
 */
int cache_rename(const char *source, const char *target);

/**
 * @brief Save names in the application's cache on the file thread.
 *
 * Only use after a complete refresh or a confirmed create or delete.
 * Opening a song always reads its own current file. A failed cache write
 * leaves the active names in RAM and the next launch can scan again.
 * @return One if the new index is readable on disk, zero otherwise.
 */
int collections_save(void);

/**
 * @brief Discard a private walk when leaving or restarting after an edit.
 *
 * Call on the worker. For example, deleting a playlist during discovery
 * can invalidate an entry already found. Close its folder and start fresh
 * next turn. The currently visible list continues to belong to main.
 */
void collections_discard(void);

/**
 * @brief Decide whether a cursor may refer to the shared index.
 *
 * Show a loading message until the first list is ready. Zero rows can
 * mean an empty cached list while the worker looks for new albums.
 * @return One when the paths and counts can be read, otherwise zero.
 */
int collections_ready(void);

/**
 * @brief Find the file or folder behind a highlighted Playlist item.
 *
 * Call on main after publication. Item zero names the first mix or,
 * without mixes, the first album. The shortcut has its own queue
 * and must never be passed here.
 * @param row Selectable index from zero through collections.count minus one.
 * @return Borrowed full path, valid until the next publication or deletion.
 */
const char *collections_path(int row);

/**
 * @brief Prepare an M3U8 path for the file worker.
 *
 * Use on main after publication. Keep the returned memory until the
 * edit finishes. Free it on failure or pass it to collections_commit().
 * @param name New filename stem without a directory or suffix.
 * @return Allocated path or NULL if no name or catalog slot is available.
 */
char *collections_reserve(const char *name);

/**
 * @brief Update the displayed order after the worker confirms a change.
 *
 * For creation give main's newly allocated path to the index. For
 * deletion pass NULL and the same mix index the listener confirmed.
 * Only call once per successful operation.
 * @param path New owned name, or NULL to release a deleted entry.
 * @param row Valid mix index on deletion, ignored on creation.
 * @return Highlight to show next, or -1 when no ordinary items remain.
 */
int collections_commit(char *path, int row);

/**
 * @brief Load a saved M3U, M3U8 or the private queue in session.ini.
 *
 * For RAM_QUEUE the path is the original label. Read only the fixed
 * session file. For CUSTOM_LIST read the supplied playlist path. Each accepted
 * line gets a copy of its parent so Next can cross album boundaries.
 * Unreadable songs are skipped. The worker discards cancelled results.
 *
 * @param folder Destination, owned until the next scan of this slot.
 * @param cancelled Main sets this flag to stop a superseded request.
 */
void collections_read_mix(MusicFolder *folder, const atomic_uint *cancelled);

/**
 * @brief Append a local song to an existing playlist on the file worker.
 *
 * After publication, pass two full paths from the same music root.
 * Repeating the call adds a second copy at the end. The open saved
 * list can refresh without changing the independent playing queue.
 * @param mix Borrowed M3U or M3U8 path, valid throughout this call.
 * @param song Borrowed path including the actual album and filename.
 * @return 1 after close, -3 for a full queue, -1 for a path or card error.
 */
int collections_append(const char *mix, const char *song);

/**
 * @brief Prepare a whole playlist before changing the visible file.
 *
 * Call from the worker after collecting the group or pinning the queue.
 * Shuffle needs only a path and a seed. Supply no queue or group.
 * Append keeps old bytes. Remove drops one matching occurrence. Only a
 * confirmed Replace discards the entire original text. A failed write
 * leaves the old file alone and a failed rollback leaves its .bak copy.
 * @param request Borrowed paths and completed rows valid through this call.
 * @return 1 saved, -5 too few songs, -3 full, -2 name collision or -1 on storage or row error.
 */
int collections_export(PlaylistRequest request);
