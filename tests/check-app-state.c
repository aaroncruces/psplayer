/**
 * @file check-app-state.c
 * @brief Check on a computer that browsing does not change the song order.
 *
 * This is a small C program with its own main(). It uses the player's real
 * folder queue and shared state. The four short functions above main stand
 * in for the parts that need a PSP or an open file. Instead of making sound
 * they record which file the player asked for.
 *
 * Read each assert as a prediction. For example, after choosing the first
 * song and browsing a different folder we expect Replay to request the
 * original filename again. A false prediction stops the test on that line.
 * Passing these checks tells us about selection and filenames. It cannot
 * tell us how the music sounds.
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
 * @brief Record the filename the queue would have sent to the real audio
 *        thread.
 *
 * The queue constructs a path inside a function, so its local array will
 * disappear when it returns. Save the letters in requested to let the test
 * inspect them afterwards. Counting starts also tells us whether pressing
 * Replay actually did anything.
 *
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
 * @brief Let the test choose whether the player appears to be playing or
 *        stopped.
 *
 * The real queue asks for this answer before skipping. The test can set
 * playback to Idle and then Finished to check both paths without waiting for
 * a song to end.
 *
 * @return Simulated audio state selected by this test.
 */
PlaybackState mp3_state(void) {
    /* A transition to Finished should permit automatic advance. */
    return playback;
}

/**
 * @brief Check the folder and filename that would supply the first screen
 *        labels.
 *
 * If the folder is Piano then the last slash of Piano/01.mp3 must be exactly
 * five bytes from the start. Check the distance and the actual letters, then
 * copy just the filename. This catches a wrong folder even when two albums
 * have a song with the same name.
 *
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
 * @brief Check which song the queue asked the file reader to describe.
 *
 * Play and the file reader should use the same path. Count their requests
 * separately. A new song needs both, whereas a replay can start the sound
 * again without reading the same picture twice.
 *
 * @param path Same joined path the audio stand-in just accepted.
 */
void file_worker_track(const char *path) {
    /* Replay should bypass this function, while every skip must call it. */
    assert(!strcmp(path, requested));
    ++loads;
}

/**
 * @brief Try selecting, replaying and skipping songs in two different lists.
 *
 * Begin with the one-song demo. Then build a folder with two directories and
 * two MP3s. The first MP3 is row 2, but the listener should see song 1 of 2.
 * Erase the other list on purpose. If the queue kept the wrong address,
 * Replay would now lose its filename.
 *
 * Finally fill all 128 rows and use the longest allowed path. This checks
 * both ends of the list and whether the final zero byte of a C string still
 * fits.
 *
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

    /* Pretend the worker has just finished reading four rows. Row 1 is a
     * directory. Row 4 would be past the end. Both requests must be
     * refused before we try the real song at row 2. */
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

    /* Ask for the space the next scan would use and fill it with zeroes.
     * Only a queue that remembers the original list can still find
     * first.mp3 after this. The visible screen should stay in Files. */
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

    /* Make the directory name as long as possible, leaving one zero at
     * the end. The first filename below also uses all its available
     * letters. The combined name must have room for a slash and its last
     * zero. */
    memset(other->path, 'd', MUSIC_PATH_SIZE - 1);
    other->count = FOLDER_CAPACITY;
    /* Fill every slot, starting at index zero. Zero-padded numbers make
     * ordering errors easy to identify in the requested filename. */
    for (int i = 0; i < other->count; ++i) {
        snprintf(other->entries[i].name, TRACK_NAME_SIZE, "%03d.mp3", i);
    }
    memset(other->entries[0].name, 'n', TRACK_NAME_SIZE - 1);
    assert(folder_queue_start(other, 0));
    assert(folder_queue_scan_target() == album);
    assert(strlen(requested) == MP3_PATH_SIZE - 1);
    /* Row zero is already playing. Move right once for each remaining
     * song. The directory plus the slash occupy MUSIC_PATH_SIZE bytes, so
     * adding that number to requested points at the filename we want to
     * compare. */
    for (int i = 1; i < other->count; ++i) {
        assert(folder_queue_skip(1));
        assert(!strcmp(requested + MUSIC_PATH_SIZE, other->entries[i].name));
    }
    assert(!folder_queue_skip(1) && folder_queue_skip(-1));
    assert(app_state.queue.position == FOLDER_CAPACITY - 1);
    puts("PASS shared application state and pinned folder queue");
    /* Reaching this point means every assertion held, including the
     * refusal to move past the final row. */
    return 0;
}
