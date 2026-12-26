# Checking application state on a PC

[Function index](README.md) · [Shared state](startup.md#shared-application-state)

Compile the same state and folder queue sources as the player. The test
provides stand-ins for playback, fallback labels and file requests. Keep assertions enabled. Run from the
repository root with a C11 compiler.

```sh
mkdir -p tmp
cc -std=c11 -Wall -Wextra -Werror -Isrc src/state/app_state.c src/audio/folder_queue.c tests/check-app-state.c -o tmp/check-app-state
./tmp/check-app-state
```

This standalone C test covers queue decisions. PPSSPP covers actual MP3
output, artwork decoding and drawing. There are no changes to the Python
tooling test count.

### [`mp3_play`](../../tests/check-app-state.c#L29)

Copy the temporary path so assertions can inspect it after the queue
returns. The real audio player also takes its own copy.

<details>
<summary>Read the full function</summary>

```c
void mp3_play(const char *path) {
    /* Catch truncation or overflow at the caller's maximum supported size. */
    assert(strlen(path) < sizeof(requested));
    strcpy(requested, path);
    ++starts;
    playback = PLAYBACK_PLAYING;
}
```

</details>

### [`mp3_state`](../../tests/check-app-state.c#L41)

The test controls when a stream is idle or finished so queue bounds
can be checked without waiting for an actual song.

<details>
<summary>Read the full function</summary>

```c
PlaybackState mp3_state(void) {
    /* A transition to Finished should permit automatic advance. */
    return playback;
}
```

</details>

### [`track_info_defaults`](../../tests/check-app-state.c#L52)

Verify that the UI receives the full joined path before a worker
request and that a new selection replaces the previous display record.

<details>
<summary>Read the full function</summary>

```c
void track_info_defaults(TrackInfo *info, const char *folder, const char *path) {
    /* Check the join before clearing old labels and borrowed artwork. */
    assert(info == &app_state.track);
    const char *slash = strrchr(path, '/');
    assert(slash && (size_t)(slash - path) == strlen(folder));
    assert(strncmp(path, folder, strlen(folder)) == 0);
    *info = (TrackInfo){0};
    snprintf(info->title, sizeof(info->title), "%s", slash + 1);
}
```

</details>

### [`file_worker_track`](../../tests/check-app-state.c#L66)

Compare the metadata request with the audio path. Separate counters
distinguish a replay from a new selection.

<details>
<summary>Read the full function</summary>

```c
void file_worker_track(const char *path) {
    /* Replay should bypass this function, while every skip must call it. */
    assert(!strcmp(path, requested));
    ++loads;
}
```

</details>

### [`main`](../../tests/check-app-state.c#L76)

Simulate a mixed listing and overwrite the next scan target. Then
traverse a full second listing. These checks catch a reused playback
buffer, incorrect directory offsets and missed end-of-list boundaries.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>
