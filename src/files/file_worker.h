/**
 * @file file_worker.h
 *
 * After Confirm in Theme, queue the row and keep drawing the current
 * interface. A design reply gives main all eight pages or none. Handle
 * it before considering the single-sheet cache updates described below.
 * @brief Ask for a folder list or song details without stopping the main
 *        loop.
 *
 * Use file_worker_scan() when the listener enters a folder. Use
 * file_worker_track() when they choose a song. Both save a request. Keep
 * calling file_worker_poll() on each turn of the main loop. That call starts
 * waiting work as well as checking for answers. The list arrives first
 * so the listener can press Cross while the worker reads song headers.
 *
 * Between polls, main can install a saved or refreshed library with
 * file_worker_publish() when no menu borrows a filename. The worker
 * prepares covers only after the final album numbers are known.
 *
 * To rebuild from Settings, call file_worker_rebuild() once. Keep polling
 * as usual. The current song and visible list survive while the worker
 * checks the card. The request lives in RAM and ends with this pass.
 * Ask file_worker_problem() for the first bad resource. For example,
 * a broken font can be reported even if no Japanese title has appeared.
 *
 * To inspect a highlighted song, call file_worker_inspect() instead.
 * Keep polling as usual, then check file_worker_information() in the
 * menu. Only that menu receives this answer. The player keeps its song.
 *
 * A NULL answer means there is nothing to read yet. When you get a
 * FileResult with theme_data, transfer those bytes to the renderer
 * before the next poll. Otherwise handle a nonzero edit first. It answers file_worker_edit()
 * and has no track information. For other replies, redraw Playlist for tile_only. Otherwise look at its folder field. A folder address means a list of
 * rows. When badges_only is set the same rows have new labels. Leave
 * the cursor alone. A NULL folder means song details unless art_only is
 * set. In that case copy just track.cover into the current song. Read or copy
 * the answer before the next poll because there is only one reply slot.
 */
#pragma once

#include "collections.h"
#include "lib/graphics/theme_cache.h"
#include "audio/track_info.h"

/** One completed job. A non-NULL folder identifies a directory result. */
typedef struct file_result {
    int design; /**< 1 transfers the full set, -1 keeps the old theme, 0 is another job. */
    unsigned char *pages[THEME_COUNT]; /**< Owned by main only for a successful switch. */
    unsigned char *theme_data; /**< Main takes ownership of a complete replacement, if present. */
    ThemeSheet sheet; /**< Meaningful only with theme_data. */
    int edit;            /**< Zero for other jobs, 1 saved, -1 failed, -2 name taken, -3 full, -4 empty. */
    MusicFolder *folder; /**< Caller-owned scan destination, NULL for a track. */
    int tile_only;       /**< Playlist gained a picture. Ignore the other fields. */
    int art_only;        /**< One when only track.cover is valid after a startup conversion. */
    int badges_only;     /**< One for an update to an already visible list. */
    TrackInfo track;     /**< Full labels for a track or just the cover for art_only. */
    int opened;          /**< Whether the selected song opened successfully. */
} FileResult;

/**
 * @brief Queue a theme change from Settings without interrupting music.
 *
 * Call on main after confirmation. Wait for a nonzero design reply
 * before accepting another theme. Main owns all pages on success.
 * @param row Installed theme index, with Classic at zero.
 * @return One if queued, zero if the reader is unavailable or busy.
 */
int file_worker_theme(int row);

/**
 * @brief Queue one confirmed playlist edit without blocking playback.
 *
 * Keep both paths alive and unmodified until file_worker_poll() reports a
 * nonzero edit. For example, a failed save leaves main responsible for
 * freeing the name it reserved. Do not queue another edit until then.
 * @param request Copied command. Its strings and rows must live until the reply.
 * @return One when queued, zero when the worker cannot accept it.
 */
int file_worker_edit(PlaylistRequest request);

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
 * @param kind Choose Browse directories, album songs or a playlist file.
 * @param target List from folder_queue_scan_target(). Wait for the reply
 *        before reading it.
 * @param path Path to the folder. The function saves its own copy.
 * @return 1 if queued, 0 if unavailable or the path is too long.
 */
int file_worker_scan(MusicFolder *target, const char *path, FolderKind kind);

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
 * worker saves a copy and counts the bytes before that slash, so your
 * temporary string may go away. For "demo/track.mp3" it keeps 4 as
 * the folder length. A bare "track.mp3" has no slash and is rejected.
 * Within one album keep showing the last complete labels until the reply.
 * On rejection show the new filename because no reply will arrive.
 *
 * @param path Folder and filename, including the final zero, within
 *        MP3_PATH_SIZE bytes.
 * @return 1 if queued, 0 for an unavailable worker or an unusable path.
 */
int file_worker_track(const char *path);

/** One answer shared by the worker and the menu at different times.
 * The file closes before the menu sees this record. No cover is borrowed. */
typedef struct song_details {
    TrackInfo track; /**< Title, source rate and duration of the highlighted file. */
    SongProperties properties; /**< Extra tags and measurements, zero when unknown. */
    int opened; /**< Zero asks the menu to show a read error. */
} SongDetails;

/**
 * @brief Ask for the highlighted song's tags without starting it.
 *
 * Main can close the panel immediately. A later inspection supersedes
 * the old one even if the worker was still reading the earlier song.
 *
 * @param path Full filename with folder, copied before returning.
 * @return One if queued, zero for a bad path or an unavailable worker.
 */
int file_worker_inspect(const char *path);

/**
 * @brief Check whether the most recent inspection finished.
 *
 * Call on main after requesting a song. For example, a non-NULL reply
 * with opened equal to zero means the file disappeared. Stop waiting
 * and display an error instead of retrying each frame.
 *
 * @return NULL while waiting, otherwise a borrowed record until the next inspection.
 */
const SongDetails *file_worker_information(void);

/**
 * @brief Check for an answer and start the next job when the reader is free.
 *
 * Call on every turn of the main loop. While a decoder is opening, a
 * new song's details stay queued. Keep reading buttons and polling so
 * a skip can replace that request. Pass a fresh folder to Browse.
 * A badges_only reply means main has already copied the new labels into
 * the same rows. Redraw Browse without selecting the first row again.
 * For art_only, keep the title and replace only the cover address.
 * For a song, copy the TrackInfo before calling again. This copies
 * the text, but the cover still points at the one picture the worker can
 * replace.
 *
 * @return Address of the reply until the next poll, or NULL if none is ready.
 */
const FileResult *file_worker_poll(void);

/**
 * @brief Pause file work while main prepares a manual sleep request.
 *
 * Stop polling before calling this on main. A pending playlist write
 * gets up to 250 ms to finish. Its answer stays available on wake.
 * An unfinished library walk restarts without replacing visible rows.
 * @return One when quiet, zero to skip an explicit suspend request.
 */
int file_worker_prepare_sleep(void);

/**
 * @brief Give the reader a chance to finish and leave its loop before the
 *        player exits.
 *
 * Call once after the main loop ends. This is the only place main waits for
 * the file thread. If the wait expires the program should continue exiting,
 * without trying to start another job.
 */
void file_worker_shutdown(void);

/**
 * @brief Accept a saved or refreshed index on the main thread.
 *
 * Before polling, pass the Playlist cursor while all menus are closed.
 * A new playlist above an album can move that album down one line.
 * A removed album should take the listener back to the top-level list.
 * @param row Highlight to update in place, with -1 reserved for the queue.
 * @return Zero while busy, one on installation or two for a removed item.
 */
int file_worker_publish(int *row);

/**
 * @brief Choose the library label for the animated footer.
 *
 * Call on main. Once the walk has finished, the usual cover indicator
 * can use the same space without adding another progress bar.
 * @return One during discovery, zero when the library is idle.
 */
int file_worker_indexing(void);

/** Settings reads this on main. Startup is quiet. Once a manual pass
 * finishes, its result stays available until the next request. */
typedef enum cache_status {
    CACHE_IDLE,       /**< No explicit refresh this session. */
    CACHE_BUSY,       /**< Waiting for the current job or rebuilding. */
    CACHE_COMPLETE,   /**< The walk reached the last picture. */
    CACHE_INCOMPLETE  /**< Some files could not be prepared or saved. */
} CacheStatus;

/**
 * @brief Schedule one full cache rebuild without blocking the controls.
 *
 * Call on main only after confirming the action in Settings. A second
 * press while busy shares the same pass. If the file thread never
 * started, file_worker_cache_status() reports an incomplete rebuild.
 */
void file_worker_rebuild(void);

/**
 * @brief Read the result of the last manual cache request.
 *
 * Use on main to choose the Settings footer. For instance, an album
 * waiting for RAM keeps BUSY even between two artwork conversions.
 * @return Current status. An ordinary startup scan leaves this IDLE.
 */
CacheStatus file_worker_cache_status(void);

/**
 * @brief Read the first installation problem found in the current pass.
 *
 * On main, show the filename when the listener highlights Force rebuild
 * cache. If the file was repaired, confirming the action checks it again.
 * @return Borrowed path until the next pass, or NULL if no issue is known.
 */
const char *file_worker_problem(void);
