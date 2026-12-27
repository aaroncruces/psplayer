# File worker and folder ownership

[Function index](functions/README.md) · [Measurements](004-mvp-alignment.md#step-5-evidence)

Open an album and immediately press Circle. The screen should go back
even if the PSP is still reading names from the Memory Stick. To make
that possible, a separate thread does the slow file work. We call it
the file worker. The [main loop](003-now-playing.md#main) can keep
checking buttons while it waits for an answer.

## How a request moves

1. Main remembers the last folder the listener asked to see and the
   last song they selected. These can be in different folders.
2. [file_worker_poll](#file_worker_poll) chooses one request and sends
   WORK (1). If both are waiting, the folder goes first.
3. [file_thread](#file_thread) wakes up, reads the requested information
   and sends DONE (2). Even a cancelled job sends DONE. It means the
   worker has stopped writing and main can safely look at the answer.
4. Main checks for DONE once on each turn. It ignores an answer the
   listener no longer wants. Otherwise it uses the answer before the next
   call to file_worker_poll() can give the same space to another job.
5. At exit, QUIT (4) wakes a sleeping worker. Main gives it up to half
   a second to close.

### Why an old cover cannot replace a new one

Imagine a switch from album A to B. The graphics chip has already finished
drawing A. Main clears the address of the old cover, saves B's path and
marks A's request as cancelled. The [picture readers](006-artwork.md)
check for cancellation between rows. Even if A finishes before the next
check, main discards the unwanted answer. Only after DONE can the worker
start putting B's colors in the same memory.

For two songs in A, a finished cover can stay on screen throughout the
change. [The queue](002-folder-playback.md#play_track) keeps the address
and [the reader](006-artwork.md#cover_load) recognizes the same path and
returns before it writes a single pixel. If A was still loading, the
screen has no address to keep yet.

The PSP gives sound first choice of processor time, then main, then the
file worker. Their priority numbers are 24, 32 and 48. A smaller number
gets to run first. A slow image read can delay the next cover without
making the controller wait for that read.

Only main updates the [shared screen values](functions/startup.md#shared-application-state).
The [queue](002-folder-playback.md#folder_queue_start) keeps the
[folder list](../src/files/music_folder.h) that supplies the playing
songs. Files can let the worker replace the other list.

## Functions

### [`file_worker_start`](../src/files/file_worker.c#L296)

Set up a place for the WORK, DONE and QUIT signals before running the new
thread. Then give it the directory where PSPlayer started. Otherwise a
relative filename like demo/track.mp3 might work on the main thread and fail
on the file thread.

<details>
<summary>Read the full function</summary>

```c
int file_worker_start(void) {
    /* Main checks DONE while the worker waits for WORK on the same flag. */
    events = sceKernelCreateEventFlag("psplayer_files", PSP_EVENT_WAITMULTIPLE, 0, NULL);
    /* Without the event there is no safe way to publish a request. Return
     * before allocating a worker. */
    if (events < 0) return 0;
    /* The PSP runs lower priority numbers first. At 48 a cover can wait
     * behind the controls at 32 and sound at 24. Reserve 64 KiB for the
     * thread's local variables and the functions it calls while reading a
     * picture. */
    thread = sceKernelCreateThread("psplayer_files", file_thread, 48,
                                   64 * 1024, PSP_THREAD_ATTR_USER, NULL);
    char cwd[MUSIC_PATH_SIZE];
    /* Send the folder including its final zero if we found it. If getcwd
     * failed, send zero bytes. Paths beginning with a device name can
     * still work. */
    SceSize bytes = getcwd(cwd, sizeof(cwd)) ? strlen(cwd) + 1 : 0;
    /* A negative ID skips StartThread through short circuit evaluation.
     * Only a successful start transfers responsibility to shutdown. */
    if (thread >= 0 && sceKernelStartThread(thread, bytes, bytes ? cwd : NULL) >= 0) return 1;
    /* Even a thread that never started uses PSP memory. Delete it only if
     * creation actually returned a valid ID. */
    if (thread >= 0) sceKernelDeleteThread(thread);
    thread = -1;
    sceKernelDeleteEventFlag(events);
    /* Main can continue without this service and display the browser's
     * error notice. */
    return 0;
}
```

</details>

### [`file_worker_scan`](../src/files/file_worker.c#L353)

Press Back twice quickly and two directories might be requested before the
first read finishes. Only the latest directory needs to reach the screen.
Replace the waiting name, but leave the name the worker is currently reading
alone.

<details>
<summary>Read the full function</summary>

```c
int file_worker_scan(MusicFolder *target, const char *path) {
    file_worker_cancel_scan();
    /* A missing worker or a path without room for its terminator cannot
     * produce a complete listing. */
    if (thread < 0 || strlen(path) >= sizeof(scan_path)) return 0;
    /* On rapid Back presses the next destination may equal the current
     * one. Only the main thread's waiting path is safe to change at this point. */
    pending_folder = target;
    strcpy(scan_path, path);
    /* This confirms that a request is waiting. Only a later poll can
     * confirm whether the directory opened. */
    return 1;
}
```

</details>

### [`file_worker_cancel_scan`](../src/files/file_worker.c#L334)

There are two possible places for the request. If it is waiting in
pending_folder, removing the address is enough. If it is already running,
set cancelled so the worker will leave the directory loop after its current
read. A request for a song title is unrelated and can continue.

<details>
<summary>Read the full function</summary>

```c
void file_worker_cancel_scan(void) {
    /* A track result belongs to the selection even after leaving Files. */
    pending_folder = NULL;
    /* Cancelling navigation must leave an unrelated metadata job alone. */
    if (active == FILE_SCAN) atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
}
```

</details>

### [`file_worker_track`](../src/files/file_worker.c#L378)

Suppose a slow cover for the previous song arrives just after a skip. Cancel
that job even if the new path is invalid. Otherwise the previous artist
could appear beside the new filename. Only the newest valid path should be
left waiting.

A return of 1 means the path has a place in line. The worker cannot
start that job until main calls [file_worker_poll](#file_worker_poll).
That gives the queue time to release the old picture on a folder change.
If the request returns zero, the queue immediately shows the new filename
because no later reply can replace the old title.

<details>
<summary>Read the full function</summary>

```c
int file_worker_track(const char *path) {
    /* A rejected path must also prevent stale tags from reappearing. */
    if (active == FILE_TRACK) atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    track_path[0] = 0;
    const char *slash = strrchr(path, '/');
    /* The worker later splits the name at the last slash. Check there is
     * a slash, the folder part fits its own array, and the whole path
     * fits track_path. Without a worker or a usable path the queue
     * must retire the previous song's title on its own. */
    if (thread < 0 || !slash || slash - path >= (int)MUSIC_PATH_SIZE ||
        strlen(path) >= sizeof(track_path)) return 0;
    strcpy(track_path, path);
    /* Only the path is ready. Even an unreadable song will produce a
     * reply with its filename once the worker tries to open it. */
    return 1;
}
```

</details>

### [`file_worker_poll`](../src/files/file_worker.c#L410)

This function serves both sides of a request. On the first call it hands
work to the reader and returns NULL. Later calls check DONE without waiting.
When an answer is ready, return it and leave the memory untouched until main
calls us again.

Why return before starting another job? Both jobs would use the same answer.
Starting the second one could overwrite the first while the screen was
reading it. A cancelled answer is safe to skip, so we can start the next job
immediately in that case.

<details>
<summary>Read the full function</summary>

```c
const FileResult *file_worker_poll(void) {
    /* There is one reply area. For a skip from song A to song B, the
     * order below prevents a late A from replacing B's details.
     *
     *   Main thread                        File thread
     *   send A ─────────── WORK ─────────→ read A
     *   save B, cancel A                   finish or abandon A
     *   release A's slot ← DONE ────────── stop writing the reply
     *   discard A, send B ── WORK ───────→ read B
     *   accept B         ← DONE ────────── stop writing the reply
     *
     * If DONE is absent, return to the controls. A cancellation asks
     * for an early stop. Only DONE gives the reply area back to main. */
    /* A failed startup leaves no event to poll. Main already has its
     * fallback state. */
    if (thread < 0) return NULL;
    /* If we sent a job, we must hear back before touching its answer.
     * When no job is running we can go straight to the waiting requests. */
    if (active != FILE_IDLE) {
        /* Check DONE and return immediately if it is still off. WAITCLEAR
         * makes sure we accept a reply only once. Only after a successful
         * check may we read what the worker wrote. */
        if (sceKernelPollEventFlag(events, FILE_DONE,
                PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, NULL) < 0) return NULL;
        active = FILE_IDLE;
        /* With cancelled at zero, main can use this answer until it calls
         * us again. If the listener already chose another song, skip the
         * return and look for that new request below. */
        if (!atomic_load_explicit(&cancelled, memory_order_relaxed)) return &result;
    }

    /* When both requests are waiting, show the folder first so the
     * listener can browse. Leave track_path alone. We will still find
     * that song request here after the folder is ready. */
    if (pending_folder) {
        active = FILE_SCAN;
        result.folder = pending_folder;
        pending_folder = NULL;
        strcpy(active_path, scan_path);
    } else if (track_path[0]) {
        /* With no directory waiting, consume the saved track path. Its first
         * byte becomes zero to prevent scheduling the same request twice. */
        active = FILE_TRACK;
        result.folder = NULL;
        strcpy(active_path, track_path);
        track_path[0] = 0;
    } else {
        /* There is no file to read. Let the reader stay asleep. */
        return NULL;
    }
    /* The worker is free. Reset the cancellation flag
     * before waking the worker, otherwise it would immediately abandon
     * this new job too. */
    atomic_store_explicit(&cancelled, 0, memory_order_relaxed);
    sceKernelSetEventFlag(events, FILE_WORK);
    /* The worker may be writing its answer right now. Wait for DONE
     * before reading it. */
    return NULL;
}
```

</details>

### [`file_thread`](../src/files/file_worker.c#L243)

The PSP calls this function once when the thread starts. Each trip around
the loop handles one job. The thread spends the time between jobs asleep
inside sceKernelWaitEventFlag(). Pressing Back can make a result unwanted,
but we still owe main a DONE signal so it knows we have stopped writing.

<details>
<summary>Read the full function</summary>

```c
static int file_thread(SceSize args, void *argp) {
    /* A new PSP thread starts without main's current folder. When main
     * sent a folder name, switch to it so relative paths work here too. */
    if (args) sceIoChdir(argp);
    /* There is no counting condition in for (;;). Each pass waits for a
     * signal, serves one request, then waits again. QUIT and failed waits
     * are its two exits. */
    for (;;) {
        /* bits receives the reason we woke up. WORK and QUIT concern this
         * thread. Leave DONE for the main thread to read. */
        u32 bits;
        /* WAITOR lets either request wake us. WAITCLEAR turns off the
         * signal we just received so we cannot accidentally repeat the
         * same job. If the PSP reports a failed wait, return -1 instead
         * of reading an unknown value. */
        if (sceKernelWaitEventFlag(events, FILE_WORK | FILE_QUIT,
                PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, &bits, NULL) < 0) return -1;
        /* An exit request takes precedence over any job waiting on the
         * same event. */
        if (bits & FILE_QUIT) return 0;

        /* A folder address tells us where main wants the new rows. A NULL
         * address selects the metadata job instead. */
        if (result.folder) {
            scan_folder(result.folder);
        } else {
            /* A track request always ends in /filename. Copy the prefix
             * to local storage so the full path stays intact for fopen. */
            char folder[MUSIC_PATH_SIZE];
            /* Subtracting two addresses in this character array counts
             * the bytes between them. For demo/track.mp3 the slash is
             * four bytes from the start. Copy those four letters and add
             * a zero so folder contains just "demo". */
            size_t length = strrchr(active_path, '/') - active_path;
            memcpy(folder, active_path, length);
            folder[length] = 0;
            result.opened = track_info_load(&result.track, folder, active_path, &cancelled);
        }
        /* Even a cancelled job returns ownership before another starts. */
        sceKernelSetEventFlag(events, FILE_DONE);
    }
}
```

</details>

### [`scan_folder`](../src/files/file_worker.c#L102)

If opening `ms0:/MUSIC` fails, try `ms0:/PSP/MUSIC` and then the local
`MUSIC`. The first successful open gives us a directory handle and the
path to keep. Use both together so the names we show lead to the same
files on Cross. A missing album never starts another search for a root.

Read one name at a time. A folder becomes a row you can open. Each
candidate song gets a [header check](playback-review.md#audio_probe).
For .oma, .aa3 and .at3, [read the actual codec](playback-review.md#audio_atrac)
to choose the right symbol. If that fails, both rate and ATRAC badge
stay blank. A 48 kHz rate fits in two bytes. The folder flag and format
take one byte each. Together they still take four bytes after the name.
Other files such as cover.jpg take no row. Once we
have 128 rows we still look for one more match so Files knows whether to
show 128 or 128+.

The caller has promised that no screen will read these rows while we fill
them. That lets us sort them in the same memory. When the directory is empty
a count of zero is enough, even if the array still contains names from an
earlier scan.

<details>
<summary>Read the full function</summary>

```c
static void scan_folder(MusicFolder *folder) {
    /* The chained assignment sets all three numbers to zero. That hides
     * the previous names at once. We overwrite just the rows needed for
     * this folder. */
    folder->count = folder->directories = folder->truncated = 0;
    folder->notice = NULL;
    strcpy(folder->path, active_path);

    /* Ask the PSP to open the directory. The returned number goes into
     * later read and close calls. A negative number means we could not
     * open it. */
    int dir = sceIoDopen(folder->path);
    /* Only the first root can fall back. If an album disappears, report
     * that failure instead of showing songs from a different directory. */
    if (dir < 0 && !strcmp(folder->path, MUSIC_ROOT)) {
        /* Try the other Memory Stick layout before looking beside the app.
         * Stop as soon as a directory opens, even if it has no songs. */
        static const char *const alternatives[] = {PSP_MUSIC_ROOT, "MUSIC"};
        /* Divide the array's size by one pointer's size to count paths.
         * Each failed open advances i until we have tried both names. */
        for (size_t i = 0; i < sizeof(alternatives) / sizeof(alternatives[0]); ++i) {
            dir = sceIoDopen(alternatives[i]);
            /* Save the successful path so opening Album later uses the
             * very same parent. The read loop below owns this handle. */
            if (dir >= 0) {
                strcpy(folder->path, alternatives[i]);
                break;
            }
        }
    }
    /* We could not open the directory. Return an empty list
     * with a notice and skip the close because there is no valid handle. */
    if (dir < 0) {
        folder->notice = "Cannot open this folder.";
        return;
    }

    /* item is a single temporary row filled by the PSP. Start its fields
     * at zero and use it again on each read. */
    SceIoDirent item = {0};
    /* Stop before the next read if main has changed its mind. Otherwise
     * each successful read moves the directory forward by one name. Even
     * a continue below leads to a new name. The atomic check needs just
     * the current yes/no answer, so no other data has to travel with it. */
    while (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
        int read = sceIoDread(dir, &item);
        /* A negative read reports a failure. Zero means a normal end. Both
         * stop iteration, but only the error needs a notice. */
        if (read < 0) folder->notice = "Folder read failed.";
        /* Neither end of directory nor an error provides another row. Break
         * to the common close operation before inspecting item. */
        if (read <= 0) break;
        /* The last byte of a C string must be zero. Force it here before
         * using functions that search the name for a dot. */
        item.d_name[sizeof(item.d_name) - 1] = 0;
        /* Skip hidden names and the dot and dot-dot navigation entries.
         * The next iteration obtains a fresh entry. */
        if (item.d_name[0] == '.') continue;
        /* Different PSP file systems can mark a directory in either of
         * two fields. The double vertical bar accepts either indication.
         * Its result is always 1 for a folder or 0 for a file. */
        int directory = FIO_S_ISDIR(item.d_stat.st_mode) || FIO_SO_ISDIR(item.d_stat.st_attr);
        /* Look for the last dot. For live.take.mp3 we want .mp3, even
         * though there is also a dot after live. */
        AudioFormat format = audio_format(item.d_name);
        /* Directories are always navigable. For ordinary files, skip a
         * missing or different suffix before it can consume a row. */
        if (!directory && format == AUDIO_UNKNOWN) continue;

        /* The first additional match sets the plus sign without a write
         * past row 127. Count directories now to avoid a second pass. */
        if (folder->count == FOLDER_CAPACITY) {
            folder->truncated = 1;
            /* The extra matching entry proves the displayed count is a
             * lower bound. Stop before writing past the last slot. */
            break;
        }
        /* Choose the current unused row first. The ++ adds one to count
         * after choosing that index. We can add directory directly to the
         * folder count because it is either 1 or 0. */
        MusicEntry *entry = &folder->entries[folder->count++];
        entry->folder = directory;
        /* Reusing this row must never inherit the last album's speed.
         * The two flags and 16-bit rate still occupy four bytes together. */
        entry->format = directory ? AUDIO_UNKNOWN : format;
        entry->rate = 0;
        /* Only songs need a rate. Keep the directory visible even when
         * a particular song is unreadable or its full name is too long. */
        if (!directory) {
            char song[MP3_PATH_SIZE];
            int length = snprintf(song, sizeof(song), "%s/%s", folder->path, item.d_name);
            /* A shortened path could accidentally open another recording. */
            if (length > 0 && length < (int)sizeof(song)) {
                FILE *file = fopen(song, "rb");
                /* Each probe closes before we advance to another entry.
                 * Playback owns a separate stream and keeps its position. */
                if (file) {
                    /* The same .oma extension may need either drawing.
                     * Remember the answer once for all later repaints. */
                    AtracLayout layout;
                    int atrac = format == AUDIO_AT3 || format == AUDIO_AT1;
                    unsigned int hz = atrac ? audio_atrac(file, &layout).rate :
                                              audio_probe(file, format).rate;
                    /* An invalid header leaves the speed and badge blank. */
                    if (hz && atrac) entry->format = layout.format;
                    /* Only the two supported rates have a drawing. */
                    if (hz == 44100 || hz == 48000) entry->rate = hz;
                    fclose(file);
                }
            }
        }
        folder->directories += directory;
        memcpy(entry->name, item.d_name, sizeof(entry->name));
        entry->name[sizeof(entry->name) - 1] = 0;
    }
    /* All ways out of the loop meet here. Even if a new request cancelled
     * this one, the PSP still has the old directory open. */
    sceIoDclose(dir);
    /* If a newer scan is already waiting, skip sorting the obsolete rows
     * so the worker can return ownership sooner. */
    if (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
        /* Pass the array, the number of rows, the size of one row in
         * bytes and the function that compares two rows. qsort moves the
         * rows here, without asking us for a second copy of the list. */
        qsort(folder->entries, folder->count, sizeof(MusicEntry), compare_entries);
    }
}
```

</details>

### [`compare_entries`](../src/files/file_worker.c#L73)

C provides qsort() to move rows into order. It knows how to move bytes but
has no idea what a music folder is. It calls this function with two row
addresses each time it needs to choose an order. A negative answer puts the
first row earlier. A positive answer puts the second row earlier. Zero means
either order will do.

<details>
<summary>Read the full function</summary>

```c
static int compare_entries(const void *a, const void *b) {
    /* qsort passes plain addresses (void pointers). Giving those
     * addresses the type MusicEntry lets C find fields such as
     * left->name. const says this comparison will not edit the rows. */
    const MusicEntry *left = a, *right = b;
    /* For a directory on the left and a file on the right, 0 minus 1 gives
     * -1. qsort therefore places that directory first. */
    if (left->folder != right->folder) return right->folder - left->folder;
    /* Equal kinds fall back to alphabetical order. Ignore case so upper
     * and lower case extensions sort together. */
    return strcasecmp(left->name, right->name);
}
```

</details>

### [`file_worker_shutdown`](../src/files/file_worker.c#L480)

A busy worker needs to see cancellation. A sleeping worker needs a signal to
wake up. Send both, then give the PSP up to half a second to confirm the
thread has ended. If it is still using the signals, deleting them underneath
it could leave the last file operation with nowhere to send DONE.

<details>
<summary>Read the full function</summary>

```c
void file_worker_shutdown(void) {
    /* A failed start or previous shutdown leaves nothing to join. */
    if (thread < 0) return;
    /* Interrupt enumeration at the next row or wake the sleeping worker.
     * An in-progress library call may need to finish before observing QUIT. */
    atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    sceKernelSetEventFlag(events, FILE_QUIT);
    /* A stalled device must not prevent exit indefinitely. Leave resources
     * still in use to process teardown after the half-second deadline. */
    SceUInt timeout = 500000;
    /* A timeout means the worker may still touch its event. Return without
     * deleting resources out from under it. */
    if (sceKernelWaitThreadEnd(thread, &timeout) < 0) return;
    sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
    thread = -1;
}
```

</details>
