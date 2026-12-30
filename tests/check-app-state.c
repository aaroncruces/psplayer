/**
 * @file check-app-state.c
 * @brief Check on a computer that browsing does not change the song order.
 *
 * This is a small C program with its own main(). It uses the player's real
 * folder queue and shared state. The small functions above main stand
 * in for the parts that need a PSP or an open file. A silent skip must
 * request new labels without asking the speakers to play. Instead of making sound
 * they record which file the player asked for. Adding to a playing
 * mix must change its count without making a second audio request.
 *
 * Read each assert as a prediction. For example, after choosing the first
 * song and browsing a different folder we expect Replay to request the
 * original filename again. A false prediction stops the test on that line.
 * The file reader here never answers. That lets us inspect the moment
 * between songs when the next MP3 has been requested but its tags are
 * still missing. We can check which words and cover the screen would
 * use, even though this test never draws a picture or plays sound.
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
/* Turn this off to simulate a request that cannot reach the file thread. */
static int accept_request = 1;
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
 * @param second Whole seconds to resume, zero for an ordinary start.
 * @param path Borrowed queue path valid only for this request.
 */
void mp3_play(const char *path, unsigned int second) {
    /* Even a restored selection starts at zero. */
    assert(second == 0);
    /* Catch truncation or overflow at the caller's maximum supported size. */
    assert(strlen(path) < sizeof(requested));
    strcpy(requested, path);
    ++starts;
    playback = PLAYBACK_PLAYING;
}

/**
 * @brief Record a paused song being released for a silent selection.
 *
 * A successful skip leaves the new song Ready. A tap at the last song
 * must never reach this function or we would lose the paused position.
 */
void mp3_stop(void) {
    /* Only a paused worker needs closing during a silent skip. */
    assert(playback == PLAYBACK_PAUSED);
    playback = PLAYBACK_IDLE;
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
 * separately. During a silent skip only the file reader hears about
 * the new row. Compare against the selected filename in that case.
 *
 * @param path Borrowed path of the selected song.
 * @return 1 to simulate a queued request, 0 to exercise the fallback path.
 */
int file_worker_track(const char *path) {
    /* Replay should bypass this function, while every skip must call it. */
    if (playback == PLAYBACK_IDLE) {
        /* Rebuild the current selection. The last sound request still
         * refers to the previous song while this one stays silent. */
        char selected[MP3_PATH_SIZE];
        folder_queue_path(selected);
        assert(!strcmp(path, selected));
    } else {
        /* A playing skip must send both workers exactly the same path. */
        assert(!strcmp(path, requested));
    }
    ++loads;
    /* A rejection still counts as an attempt to look up this song. */
    return accept_request;
}

/**
 * @brief Try selecting, replaying and skipping songs in two different lists.
 *
 * Begin with the one-song demo. Then build a folder with two directories and
 * two MP3s. The first MP3 is row 2, but the listener should see song 1 of 2.
 * Erase the other list on purpose. If the queue kept the wrong address,
 * Replay would now lose its filename.
 *
 * Give the first song a pretend cover and tags. Skip a song, then open
 * the same album again in the other list. Both routes should keep the
 * whole display record until the new one arrives. Starting a different
 * album has to release it before the next read.
 *
 * Finally fill all 128 rows and use the longest allowed path. This checks
 * both ends of the list and whether the final zero byte of a C string still
 * fits.
 *
 * @return Zero when every assertion holds. A failure stops the test.
 */
int main(void) {
    /* Without a song Now Playing opens empty. A successful
     * demo probe supplies labels without launching audio or another read. */
    assert(app_state.active_screen == AUDIO_PLAYER && !app_state.queue.count);
    /* A first launch has no order to show above the ordinary albums. */
    assert(!folder_queue_current());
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
    MusicFolder *album = folder_queue_scan_target(NULL);
    strcpy(album->path, "ms0:/MUSIC/album");
    album->directories = 2;
    album->count = 4;
    strcpy(album->entries[2].name, "first.mp3");
    strcpy(album->entries[3].name, "last.mp3");
    assert(!folder_queue_start(album, 1) && !folder_queue_start(album, 4));
    assert(folder_queue_start(album, 2));
    /* The shortcut borrows these same rows, including two leading folders. */
    assert(folder_queue_current() == album);
    assert(app_state.queue.position == 1 && app_state.queue.count == 2);
    assert(!strcmp(app_state.track.title, "first.mp3") && loads == 1);
    /* The tags deliberately differ from the file and folder names.
     * If a skip puts those names on the screen, we can tell at once.
     * The picture only needs an address since we never draw it. */
    static const TextureRegion artwork = {0};
    app_state.track = (TrackInfo){
        .title = "Opening", .artist = "Singer", .album = "Live",
        .duration = 121, .cover = &artwork
    };

    /* Ask for the space the next scan would use and fill it with zeroes.
     * Only a queue that remembers the original list can still find
     * first.mp3 after this. The visible screen should stay in Files. */
    app_state.active_screen = FILE_BROWSER;
    MusicFolder *other = folder_queue_scan_target(NULL);
    assert(other != album);
    memset(other, 0, sizeof(*other));
    assert(!folder_queue_start(other, 0) && !folder_queue_skip(-1));
    playback = PLAYBACK_IDLE;
    /* At the first row Left preserves the selected song for replay. */
    assert(!folder_queue_skip(-1));
    /* Stopping in another directory keeps the original shortcut. */
    assert(folder_queue_current() == album);
    /* Replay must request the same song at zero without reloading tags. */
    folder_queue_play();
    assert(!strcmp(requested, "ms0:/MUSIC/album/first.mp3"));
    assert(starts == 3 && loads == 1);
    /* Replay keeps the cover. At the end, the queue and audio should
     * advance immediately, but a frame drawn before the file reply
     * should still have one complete set of labels. */
    assert(app_state.track.cover == &artwork);
    playback = PLAYBACK_FINISHED;
    assert(folder_queue_skip(1));
    assert(app_state.active_screen == FILE_BROWSER && app_state.queue.position == 2);
    assert(!strcmp(requested, "ms0:/MUSIC/album/last.mp3") && loads == 2);
    assert(!strcmp(app_state.track.title, "Opening"));
    assert(!strcmp(app_state.track.artist, "Singer"));
    assert(!strcmp(app_state.track.album, "Live"));
    assert(app_state.track.duration == 121 && app_state.track.cover == &artwork);
    assert(!folder_queue_skip(1) && !folder_queue_skip(0));

    /* Press Left, then select a song after reopening the same folder.
     * The second list has a different address but the same folder path. */
    assert(folder_queue_skip(-1) && app_state.track.cover == &artwork);
    assert(!strcmp(app_state.track.artist, "Singer") && loads == 3);
    *other = *album;
    /* Song 1 follows two folders. Selecting its copy in another album
     * must start that file even if both names and row numbers match. */
    assert(folder_queue_matches(other, 2) && !folder_queue_matches(other, 3));
    assert(!folder_queue_matches(other, 1) && !folder_queue_matches(NULL, 2));
    strcpy(other->path, "ms0:/MUSIC/second");
    assert(!folder_queue_matches(other, 2));
    strcpy(other->path, album->path);
    assert(folder_queue_start(other, 3) && app_state.track.cover == &artwork);
    assert(!strcmp(app_state.track.title, "Opening") && loads == 4);
    /* Reject a skip request for metadata. The sound request still goes
     * through, so the old title must give way to the new filename. */
    accept_request = 0;
    assert(folder_queue_skip(-1) && !strcmp(app_state.track.title, "first.mp3"));
    assert(!app_state.track.artist[0] && !app_state.track.duration);
    accept_request = 1;
    /* Simulate the next successful read so the folder change below
     * has a real title and picture to clear. */
    app_state.track = (TrackInfo){.title = "Opening", .artist = "Singer",
                                  .duration = 121, .cover = &artwork};
    /* The first list is free for a different album now. Clear it so
     * neither its directory count nor any old filename survives. */
    album = other;
    other = folder_queue_scan_target(NULL);
    assert(other != album);
    memset(other, 0, sizeof(*other));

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
    /* The worker may overwrite the one texture for this new folder.
     * No frame may still ask the graphics chip to draw from it. */
    assert(!app_state.track.cover);
    assert(!app_state.track.artist[0] && !app_state.track.duration);
    /* The 255-letter filename is longer than the 95 letters the title
     * can hold. Compare only the part that fits before its final zero. */
    assert(!strncmp(app_state.track.title, other->entries[0].name,
                    sizeof(app_state.track.title) - 1));
    assert(folder_queue_scan_target(NULL) == album);
    /* Keep the album open on the other tab while playback pins this
     * list. Reading a mix must leave both earlier slots intact. */
    MusicFolder *mix = folder_queue_scan_target(album);
    assert(mix && mix != album && mix != other);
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
    /* Main only clears after the final song ends. Open rows remain
     * intact even though neither Play nor the shortcut has a song. */
    assert(folder_queue_skip(1) && !folder_queue_skip(1));
    assert(folder_queue_current() == other);
    folder_queue_clear();
    assert(!folder_queue_current() && !app_state.queue.count && !app_state.queue.position);
    assert(!app_state.track.title[0] && !app_state.track.cover);
    assert(other->count == FOLDER_CAPACITY);
    /* Start a saved list, then extend only its playing copy. Keep
     * the original rows unchanged even for an intentional repeat. */
    *album = (MusicFolder){.kind = CUSTOM_LIST, .path = "MUSIC/tst.m3u8", .count = 1,
                           .parents = {"MUSIC/Eve"}, .entries = {{.name = "A.mp3"}}};
    assert(folder_queue_select(album, 0));
    MusicEntry song = {.name = "B.mp3", .rate = 48000};
    int before = starts; /* Neither addition should call Play. */
    assert(folder_queue_add_local("MUSIC/Live/B.mp3", &song) == 1);
    assert(folder_queue_add_local("MUSIC/Live/B.mp3", &song) == 1);
    assert(album->count == 1 && folder_queue_current() != album);
    assert(app_state.queue.count == 3 && app_state.queue.position == 1 && starts == before);
    assert(folder_queue_skip(1) && !strcmp(requested, "MUSIC/Live/B.mp3"));
    /* The selected B becomes first. Its directory and 48 kHz badge
     * follow it. Both copies survive and there is no new decoder call. */
    before = starts;
    app_state.repeat = REPEAT_PLAYLIST;
    assert(folder_queue_shuffle(143) && app_state.queue.position == 1 && starts == before);
    const MusicFolder *mixed = folder_queue_current();
    assert(mixed->entries[0].rate == 48000 && !strcmp(mixed->parents[0], "MUSIC/Live"));
    assert(!strcmp(mixed->entries[1].name, "A.mp3") != !strcmp(mixed->entries[2].name, "A.mp3"));
    /* Manual Right at the end leaves the cursor alone. A natural end
     * goes to the first B. A failure cannot repeatedly request that B. */
    assert(folder_queue_skip(1) && folder_queue_skip(1) && !folder_queue_skip(1));
    playback = PLAYBACK_FINISHED;
    assert(folder_queue_skip(1) && app_state.queue.position == 1 && !strcmp(requested, "MUSIC/Live/B.mp3"));
    assert(app_state.repeat == REPEAT_PLAYLIST && album->count == 1);
    /* Choosing an album replaces the mix. The private copy drops
     * directories but keeps the playing song and the original row. */
    *other = (MusicFolder){.path = "MUSIC/Eve", .directories = 1, .count = 2,
                           .entries = {{.folder = 1}, {.name = "A.mp3"}}};
    assert(folder_queue_select(other, 1) && app_state.repeat == REPEAT_OFF);
    /* A single-song loop reopens itself exactly once per natural end. */
    app_state.repeat = REPEAT_PLAYLIST;
    playback = PLAYBACK_FINISHED;
    assert(folder_queue_skip(1) && app_state.queue.position == 1);
    app_state.repeat = REPEAT_OFF;
    assert(folder_queue_add_local("MUSIC/Live/B.mp3", &song) == 1);
    assert(other->count == 2 && folder_queue_current()->directories == 0);
    assert(folder_queue_current()->entries[1].rate == 48000);
    assert(folder_queue_skip(1) && !strcmp(requested, "MUSIC/Live/B.mp3"));
    /* Repeat the final B without a tag read or a jump to A. The stub
     * above also checks the new request starts at zero. */
    app_state.repeat = REPEAT_ONE;
    int reads = loads;
    before = starts;
    playback = PLAYBACK_FINISHED;
    assert(folder_queue_skip(1) && starts == before + 1 && loads == reads);
    assert(app_state.queue.position == 2);
    assert(!strcmp(requested, "MUSIC/Live/B.mp3"));
    /* Left must still reach A. Its own natural end repeats A, but
     * pressing Right during playback must reach B immediately. */
    assert(folder_queue_skip(-1) && app_state.queue.position == 1);
    playback = PLAYBACK_FINISHED;
    assert(folder_queue_skip(1) && app_state.queue.position == 1);
    assert(folder_queue_skip(1) && app_state.queue.position == 2);
    app_state.repeat = REPEAT_OFF;
    /* Paused on the last song, Right must keep the old decoder. Left
     * crosses to A in silence and releases B's title and artwork. */
    playback = PLAYBACK_PAUSED;
    before = starts;
    reads = loads;
    assert(!folder_queue_skip(1) && playback == PLAYBACK_PAUSED);
    assert(folder_queue_skip(-1) && playback == PLAYBACK_IDLE);
    assert(app_state.queue.position == 1 && !app_state.track.cover);
    assert(!strcmp(app_state.track.title, "A.mp3"));
    /* From Ready, return to B. Two moves needed two metadata reads,
     * but the only new audio request comes from pressing Play. */
    assert(folder_queue_skip(1) && app_state.queue.position == 2);
    assert(starts == before && loads == reads + 2 && playback == PLAYBACK_IDLE);
    folder_queue_play();
    assert(starts == before + 1 && loads == reads + 2);
    assert(!strcmp(requested, "MUSIC/Live/B.mp3"));
    /* The album has A and B is playing from Live. A full incoming
     * album would overflow. No early row may sneak into the order. */
    static MusicFolder group = {.path = "MUSIC/Jazz", .count = FOLDER_CAPACITY,
                                .entries = {{.name = "C.mp3"}, {.name = "D.mp3"}}};
    assert(folder_queue_extend(&group) == -3 && app_state.queue.count == 2);
    group.count = 2;
    assert(folder_queue_extend(&group) == 1 && !group.parents[0]);
    before = starts;
    /* Remove A before B, then D after B. Neither edit restarts B.
     * Removing B itself starts C exactly once in its real directory. */
    assert(folder_queue_remove(0) == 1 && app_state.queue.position == 1);
    assert(folder_queue_remove(2) == 1 && starts == before);
    assert(folder_queue_remove(0) == 1 && starts == before + 1);
    assert(!strcmp(requested, "MUSIC/Jazz/C.mp3") && other->count == 2);
    /* An invalid choice is harmless. The final valid removal asks
     * main to stop and clear the order without replaying an earlier song. */
    assert(folder_queue_remove(1) == 0 && folder_queue_remove(0) == 2);
    folder_queue_clear();
    assert(!folder_queue_current());
    puts("PASS shared application state and pinned folder queue");
    /* Reaching this point means every assertion held, including the
     * refusal to move past the final row. */
    return 0;
}
