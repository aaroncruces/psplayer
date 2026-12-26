/**
 * @file
 * @brief Keep playback order independent of the browser on the UI thread.
 *
 * The UI retains one sorted folder and lends the other to the file worker.
 * Only the UI writes the selection and display record in app_state.
 * It requests audio from mp3_player and display data from track_info.
 * The main loop decides when a finished song should advance.
 */
#include "folder_queue.h"
#include "mp3_player.h"
#include "files/file_worker.h"
#include "state/app_state.h"

#include <stdio.h>
#include <string.h>

/* These replace the original separate browser and queue arrays. Only
 * the selected folder must survive the next scan. A NULL order at
 * startup means that either buffer can hold the first listing. */
static MusicFolder folders[2];
static const MusicFolder *order;

/* The longest directory and filename each reserve a zero byte. Joining
 * them replaces the directory terminator with one slash. */
_Static_assert(MP3_PATH_SIZE >= MUSIC_PATH_SIZE + TRACK_NAME_SIZE,
               "The player must accept the longest queue path");

/**
 * @brief Pick the one folder that a new scan can overwrite.
 * @return Static storage that does not contain the selected tracks.
 */
MusicFolder *folder_queue_scan_target(void) {
    /* Selecting a row pins its entire sorted listing. Until another
     * selection is made, all subsequent scans reuse the other listing. */
    return order == &folders[0] ? &folders[1] : &folders[0];
}

/**
 * @brief Install a successful startup probe as a silent one-row queue.
 * @param info Worker result borrowed only until the next file poll.
 */
void folder_queue_prepare_demo(const TrackInfo *info) {
    /* Startup precedes all scans. Static initialization leaves zero
     * directories and a single playable row at index zero. */
    MusicFolder *demo = &folders[0];
    strcpy(demo->path, "demo");
    strcpy(demo->entries[0].name, "track.mp3");
    demo->count = 1;
    order = demo;
    app_state.track = *info;
    app_state.queue = (QueueSelection){.position = 1, .count = 1};
}

/**
 * @brief Start the selected track using a temporary path on the UI stack.
 * @param refresh_info Nonzero on selection or skip. Replay reuses the labels.
 */
static void play_track(int refresh_info) {
    /* The queue is nonempty here. Convert its display position to a
     * zero-based index only when accessing the private filename table. */
    int index = order->directories + app_state.queue.position - 1;
    char path[MP3_PATH_SIZE];
    /* The compile-time size check and validated names guarantee space.
     * mp3_play copies the path before the audio worker can outlive it. */
    snprintf(path, sizeof(path), "%s/%s", order->path, order->entries[index].name);
    mp3_play(path);

    /* The previous GE frame is complete. Drop its borrowed cover before
     * the worker can reuse the pixels. Replay keeps the current request. */
    if (refresh_info) {
        track_info_defaults(&app_state.track, order->path, path);
        file_worker_track(path);
    }
}

/**
 * @brief Replay the saved selection without rereading tags or artwork.
 */
void folder_queue_play(void) {
    /* Position zero means no selection. Avoid indexing before row zero. */
    if (app_state.queue.position == 0) return;
    play_track(0);
}

/**
 * @brief Pin a published folder and map its browser row to a song number.
 * @param folder One of our two static, worker-sorted listings.
 * @param selected Zero-based row in the full listing.
 * @return 1 on acceptance, 0 without disturbing the previous selection.
 */
int folder_queue_start(const MusicFolder *folder, int selected) {
    /* Never retain stack storage. Subtract the directory prefix only
     * after validating the bounds, including an all-directory listing. */
    if (folder != &folders[0] && folder != &folders[1]) return 0;
    if (folder->directories < 0 || folder->count > FOLDER_CAPACITY ||
        selected < folder->directories || selected >= folder->count) return 0;

    /* Sorting already placed the MP3s together. No loop or filename
     * copy is needed to adopt this playback order. */
    order = folder;
    app_state.queue = (QueueSelection){
        .position = selected - folder->directories + 1,
        .count = folder->count - folder->directories
    };
    play_track(1);
    return 1;
}

/**
 * @brief Check the neighboring index before changing the selection.
 * @param direction Signed step of -1 for previous or 1 for next.
 * @return 1 for a requested change, 0 when idle, out of bounds or given a
 *         different step.
 */
int folder_queue_skip(int direction) {
    /* Idle preserves the selection for replay. Only a single signed step
     * during non-idle playback may move it. */
    if (mp3_state() == PLAYBACK_IDLE || (direction != -1 && direction != 1)) return 0;
    /* Stay in display coordinates here. Zero would move before the first
     * track. Passing count would move beyond the end of the folder. */
    int next = app_state.queue.position + direction;
    if (next < 1 || next > app_state.queue.count) return 0;

    /* Commit only a valid neighbor. A successful skip starts playback
     * and updates the displayed track, leaving the browser cursor alone. */
    app_state.queue.position = next;
    play_track(1);
    return 1;
}
