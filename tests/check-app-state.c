/**
 * @file
 * @brief Run the real folder queue and shared state on a development PC.
 *
 * Link only app_state.c and folder_queue.c with this file. Stand-ins below
 * replace PSP audio and file access. No console, music or SDK is needed.
 */
#include "audio/folder_queue.h"
#include "audio/mp3_player.h"
#include "files/file_worker.h"
#include "state/app_state.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Record the last request beyond the lifetime of the queue's stack frame.
 * Both counters start at zero so an early, unwanted call is observable. */
static char requested[MP3_PATH_SIZE];
static int starts;
static int loads;
/* A stopped decoder retains its queue selection for replay. */
static PlaybackState playback = PLAYBACK_IDLE;

/**
 * @brief Record the path synchronously as the real player does before startup.
 * @param path Borrowed queue path valid only for this request.
 */
void mp3_play(const char *path) {
    /* Catch truncation or overflow at the caller's maximum supported size. */
    assert(strlen(path) < sizeof(requested));
    strcpy(requested, path);
    ++starts;
    playback = PLAYBACK_PLAYING;
}

/**
 * @brief Supply the state used by the queue's skip guard.
 * @return Simulated audio state selected by this test.
 */
PlaybackState mp3_state(void) {
    /* A transition to Finished should permit automatic advance. */
    return playback;
}

/**
 * @brief Imitate immediate fallback text without reading a file.
 * @param[out] info Main thread's live display record.
 * @param folder Borrowed directory of the selected row.
 * @param path Joined path, valid for this call only.
 */
void track_info_defaults(TrackInfo *info, const char *folder, const char *path) {
    /* Check the join before clearing old labels and borrowed artwork. */
    assert(info == &app_state.track);
    const char *slash = strrchr(path, '/');
    assert(slash && (size_t)(slash - path) == strlen(folder));
    assert(strncmp(path, folder, strlen(folder)) == 0);
    *info = (TrackInfo){0};
    snprintf(info->title, sizeof(info->title), "%s", slash + 1);
}

/**
 * @brief Count metadata requests separately from audio requests.
 * @param path Same joined path the audio stand-in just accepted.
 */
void file_worker_track(const char *path) {
    /* Replay should bypass this function, while every skip must call it. */
    assert(!strcmp(path, requested));
    ++loads;
}

/**
 * @brief Exercise startup, shared folder lifetimes, replay and row limits.
 * @return Zero when every assertion holds. A failure stops the test.
 */
int main(void) {
    /* No startup result means Home with nothing to replay. A successful
     * demo probe supplies labels without launching audio or another read. */
    assert(app_state.active_screen == HOME && !app_state.queue.count);
    folder_queue_play();
    assert(starts == 0);
    TrackInfo demo = {.title = "Piano"};
    folder_queue_prepare_demo(&demo);
    assert(app_state.queue.position == 1 && app_state.queue.count == 1);
    assert(!strcmp(app_state.track.title, "Piano") && starts == 0);
    folder_queue_play();
    assert(!strcmp(requested, "demo/track.mp3") && loads == 0);

    /* Simulate a sorted, published listing with two directories before
     * its first track. Reject folders and rows beyond the end. */
    MusicFolder *album = folder_queue_scan_target();
    strcpy(album->path, "ms0:/MUSIC/album");
    album->directories = 2;
    album->count = 4;
    strcpy(album->entries[2].name, "first.mp3");
    strcpy(album->entries[3].name, "last.mp3");
    assert(!folder_queue_start(album, 1) && !folder_queue_start(album, 4));
    assert(folder_queue_start(album, 2));
    assert(app_state.queue.position == 1 && app_state.queue.count == 2);
    assert(!strcmp(app_state.track.title, "first.mp3") && loads == 1);

    /* Overwrite the whole next scan target. Replay and advance must
     * still use the pinned list, even with a different folder visible. */
    app_state.active_screen = FILE_BROWSER;
    MusicFolder *other = folder_queue_scan_target();
    assert(other != album);
    memset(other, 0, sizeof(*other));
    assert(!folder_queue_start(other, 0) && !folder_queue_skip(-1));
    playback = PLAYBACK_IDLE;
    assert(!folder_queue_skip(1));
    folder_queue_play();
    assert(!strcmp(requested, "ms0:/MUSIC/album/first.mp3"));
    assert(starts == 3 && loads == 1);
    playback = PLAYBACK_FINISHED;
    assert(folder_queue_skip(1));
    assert(app_state.active_screen == FILE_BROWSER && app_state.queue.position == 2);
    assert(!strcmp(app_state.track.title, "last.mp3") && loads == 2);
    assert(!folder_queue_skip(1) && !folder_queue_skip(0));

    /* Fill the second buffer to capacity. Pinning it must release the
     * former album. Check the longest path and a full traversal in order. */
    memset(other->path, 'd', MUSIC_PATH_SIZE - 1);
    other->count = FOLDER_CAPACITY;
    for (int i = 0; i < other->count; ++i) {
        snprintf(other->entries[i].name, TRACK_NAME_SIZE, "%03d.mp3", i);
    }
    memset(other->entries[0].name, 'n', TRACK_NAME_SIZE - 1);
    assert(folder_queue_start(other, 0));
    assert(folder_queue_scan_target() == album);
    assert(strlen(requested) == MP3_PATH_SIZE - 1);
    for (int i = 1; i < other->count; ++i) {
        assert(folder_queue_skip(1));
        assert(!strcmp(requested + MUSIC_PATH_SIZE, other->entries[i].name));
    }
    assert(!folder_queue_skip(1) && folder_queue_skip(-1));
    assert(app_state.queue.position == FOLDER_CAPACITY - 1);
    puts("PASS shared application state and pinned folder queue");
    return 0;
}
