# File worker and folder ownership

[Function index](functions/README.md) · [Measurements](004-mvp-alignment.md#step-5-evidence)

The file worker runs at priority 48, below main at 32 and audio at 24.
It sleeps when idle. Only the UI owns [application state](functions/startup.md#shared-application-state).
The [main loop](003-now-playing.md#main) passes a completed list to Files
or copies a matching track result into the visible record.

## How a request moves

1. The UI records the latest directory and track requests in separate slots.
2. When the worker is free, main gives it one path and signals WORK (1).
3. The worker finishes or cancels the job, signals DONE (2) and sleeps.
4. Main checks for DONE once per frame while a job is active. It ignores
   cancelled results. An accepted result lasts until the next poll.
5. QUIT (4) wakes the worker at shutdown. The UI waits up to 500 ms.

A request for album B can arrive while A is still decoding. Main has
already removed the old cover reference after the previous synchronized
GE frame. It marks A cancelled and keeps B's path. Even if A finishes
before the UI checks DONE, its tags and pixels cannot reach the screen.
Only after A relinquishes the slot can B reuse it. A library call already
in progress may delay B. The UI and audio worker can still run.

The [folder buffers](../src/files/music_folder.h) outlive all jobs. The
[queue](002-folder-playback.md#folder_queue_start) retains its selected
buffer. The browser drops its old view before offering the other buffer
for writing. No third array is required.

## Functions

### [`file_worker_start`](../src/files/file_worker.c#L149)

Create the kernel event before the thread so the new worker can sleep
immediately. The SDK copies the working directory into the thread's stack
arguments. This keeps the launch directory available for the demo and
the relative MUSIC fallback.

<details>
<summary>Read the full function</summary>

```c
int file_worker_start(void) {
    /* Main checks DONE while the worker waits for WORK on the same flag. */
    events = sceKernelCreateEventFlag("psplayer_files", PSP_EVENT_WAITMULTIPLE, 0, NULL);
    if (events < 0) return 0;
    /* Priority 48 yields to UI (32) and audio (24). Allow 64 KiB for
     * library calls including the existing JPEG and PNG loader. */
    thread = sceKernelCreateThread("psplayer_files", file_thread, 48,
                                   64 * 1024, PSP_THREAD_ATTR_USER, NULL);
    char cwd[MUSIC_PATH_SIZE];
    SceSize bytes = getcwd(cwd, sizeof(cwd)) ? strlen(cwd) + 1 : 0;
    if (thread >= 0 && sceKernelStartThread(thread, bytes, bytes ? cwd : NULL) >= 0) return 1;
    /* A failed start can leave a dormant thread with a valid ID. */
    if (thread >= 0) sceKernelDeleteThread(thread);
    thread = -1;
    sceKernelDeleteEventFlag(events);
    return 0;
}
```

</details>

### [`file_worker_scan`](../src/files/file_worker.c#L182)

Record the path on the UI side. Even when two requests target the same
buffer, the newer request cannot overwrite the active worker's input.

<details>
<summary>Read the full function</summary>

```c
int file_worker_scan(MusicFolder *target, const char *path) {
    file_worker_cancel_scan();
    if (thread < 0 || strlen(path) >= sizeof(scan_path)) return 0;
    /* On rapid Back presses the next destination may equal the current
     * one. Only the UI's waiting path is safe to change at this point. */
    pending_folder = target;
    strcpy(scan_path, path);
    return 1;
}
```

</details>

### [`file_worker_cancel_scan`](../src/files/file_worker.c#L170)

Back can discard a waiting directory and interrupt enumeration at its
next read boundary. An outstanding tag request belongs to the playing song
and survives leaving Files.

<details>
<summary>Read the full function</summary>

```c
void file_worker_cancel_scan(void) {
    /* A track result belongs to the selection even after leaving Files. */
    pending_folder = NULL;
    if (active == FILE_SCAN) atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
}
```

</details>

### [`file_worker_track`](../src/files/file_worker.c#L196)

Replace only the waiting song. Check the slash and both path capacities
before the worker derives the folder name. The queue supplies a temporary
path, so copy its contents before returning.

<details>
<summary>Read the full function</summary>

```c
void file_worker_track(const char *path) {
    /* A rejected path must also prevent stale tags from reappearing. */
    if (active == FILE_TRACK) atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    track_path[0] = 0;
    const char *slash = strrchr(path, '/');
    if (thread < 0 || !slash || slash - path >= (int)MUSIC_PATH_SIZE ||
        strlen(path) >= sizeof(track_path)) return;
    strcpy(track_path, path);
}
```

</details>

### [`file_worker_poll`](../src/files/file_worker.c#L210)

The active job transfers ownership through the event flag. The separate
atomic word conveys only cancellation. A job that finishes between two
buttons still needs the UI's acceptance. A scan has priority when both
kinds are queued. The other path remains pending.

<details>
<summary>Read the full function</summary>

```c
const FileResult *file_worker_poll(void) {
    if (thread < 0) return NULL;
    if (active != FILE_IDLE) {
        /* Never read a partially written result. Even a job completed
         * before this frame can be superseded by this frame's input. */
        if (sceKernelPollEventFlag(events, FILE_DONE,
                PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, NULL) < 0) return NULL;
        active = FILE_IDLE;
        if (!atomic_load_explicit(&cancelled, memory_order_relaxed)) return &result;
    }

    /* Prefer a waiting directory so navigation stays responsive. The
     * independent track slot survives until a later poll can serve it. */
    if (pending_folder) {
        active = FILE_SCAN;
        result.folder = pending_folder;
        pending_folder = NULL;
        strcpy(active_path, scan_path);
    } else if (track_path[0]) {
        active = FILE_TRACK;
        result.folder = NULL;
        strcpy(active_path, track_path);
        track_path[0] = 0;
    } else {
        /* No pending work means no kernel call while idle. */
        return NULL;
    }
    atomic_store_explicit(&cancelled, 0, memory_order_relaxed);
    sceKernelSetEventFlag(events, FILE_WORK);
    return NULL;
}
```

</details>

### [`file_thread`](../src/files/file_worker.c#L117)

The wait clears the wake bits it matched. A directory result points to
an unpinned listing. A track result carries text and a borrowed texture
region. Every job returns the slot, even if its result will be discarded.

<details>
<summary>Read the full function</summary>

```c
static int file_thread(SceSize args, void *argp) {
    /* PSP threads start without a working directory. Restore the launch
     * directory for demo and MUSIC. Device paths also work without it. */
    if (args) sceIoChdir(argp);
    for (;;) {
        /* Clearing just the requested bits leaves DONE for main. Shutdown
         * wins if a request and exit arrived before our next time slice. */
        u32 bits;
        if (sceKernelWaitEventFlag(events, FILE_WORK | FILE_QUIT,
                PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, &bits, NULL) < 0) return -1;
        if (bits & FILE_QUIT) return 0;

        if (result.folder) {
            scan_folder(result.folder);
        } else {
            /* A track request always ends in /filename. Copy the prefix
             * to local storage so the full path stays intact for fopen. */
            char folder[MUSIC_PATH_SIZE];
            size_t length = strrchr(active_path, '/') - active_path;
            memcpy(folder, active_path, length);
            folder[length] = 0;
            result.opened = track_info_load(&result.track, folder, active_path);
        }
        /* Even a cancelled job returns ownership before another starts. */
        sceKernelSetEventFlag(events, FILE_DONE);
    }
}
```

</details>

### [`scan_folder`](../src/files/file_worker.c#L58)

The 128-row limit counts both directories and songs. A 129th matching
entry sets the plus sign. Filter dot entries and unsupported files before
testing the cap. A directory read error preserves the usable prefix.
Cancellation closes the handle and skips unneeded sorting.

<details>
<summary>Read the full function</summary>

```c
static void scan_folder(MusicFolder *folder) {
    /* Reset only the header. Old names beyond count are never exposed. */
    folder->count = folder->directories = folder->truncated = 0;
    folder->notice = NULL;
    strcpy(folder->path, active_path);

    /* Only the device root may fall back to the app's MUSIC folder.
     * Save the path that worked so later opens and Circle use that root. */
    int dir = sceIoDopen(folder->path);
    if (dir < 0 && !strcmp(folder->path, "ms0:/MUSIC")) {
        dir = sceIoDopen("MUSIC");
        if (dir >= 0) strcpy(folder->path, "MUSIC");
    }
    if (dir < 0) {
        folder->notice = "Cannot open this folder.";
        return;
    }

    /* Stop between reads, including while skipping unrelated files.
     * A negative read retains the partial list and reports a warning. */
    SceIoDirent item = {0};
    while (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
        int read = sceIoDread(dir, &item);
        if (read < 0) folder->notice = "Folder read failed.";
        if (read <= 0) break;
        /* Ignore dot entries. Terminate the reusable SDK name before
         * searching for the last extension. A directory needs no suffix. */
        item.d_name[sizeof(item.d_name) - 1] = 0;
        if (item.d_name[0] == '.') continue;
        int directory = FIO_S_ISDIR(item.d_stat.st_mode) || FIO_SO_ISDIR(item.d_stat.st_attr);
        const char *ext = strrchr(item.d_name, '.');
        if (!directory && (!ext || strcasecmp(ext, ".mp3"))) continue;

        /* The first additional match sets the plus sign without a write
         * past row 127. Count directories now to avoid a second pass. */
        if (folder->count == FOLDER_CAPACITY) {
            folder->truncated = 1;
            break;
        }
        MusicEntry *entry = &folder->entries[folder->count++];
        entry->folder = directory;
        folder->directories += directory;
        memcpy(entry->name, item.d_name, sizeof(entry->name));
        entry->name[sizeof(entry->name) - 1] = 0;
    }
    /* Always close, even on cancellation. Sorting a discarded list
     * would delay the replacement without changing anything on screen. */
    sceIoDclose(dir);
    if (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
        qsort(folder->entries, folder->count, sizeof(MusicEntry), compare_entries);
    }
}
```

</details>

### [`compare_entries`](../src/files/file_worker.c#L46)

The two groups sort by directory flag first, then by case-insensitive
name. Counting the directories during the scan gives the first playable
row after sorting, even when the list is empty or all folders.

<details>
<summary>Read the full function</summary>

```c
static int compare_entries(const void *a, const void *b) {
    /* Convert the generic sort pointers back to rows. Subtracting in
     * reverse order puts a directory (1) before a track (0). */
    const MusicEntry *left = a, *right = b;
    if (left->folder != right->folder) return right->folder - left->folder;
    return strcasecmp(left->name, right->name);
}
```

</details>

### [`file_worker_shutdown`](../src/files/file_worker.c#L245)

Wake the worker or let an active operation finish. Delete the event only
after the thread exits. A device that exceeds the deadline retains its
resources until process teardown.

<details>
<summary>Read the full function</summary>

```c
void file_worker_shutdown(void) {
    if (thread < 0) return;
    /* Interrupt enumeration at the next row or wake the sleeping worker.
     * An in-progress library call may need to finish before observing QUIT. */
    atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    sceKernelSetEventFlag(events, FILE_QUIT);
    /* A stalled device must not prevent exit indefinitely. Leave resources
     * still in use to process teardown after the half-second deadline. */
    SceUInt timeout = 500000;
    if (sceKernelWaitThreadEnd(thread, &timeout) < 0) return;
    sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
    thread = -1;
}
```

</details>
