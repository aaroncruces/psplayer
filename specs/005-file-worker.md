# File worker and folder ownership

[Function index](functions/README.md) · [Measurements](004-mvp-alignment.md#step-5-evidence)

Open an album and immediately press Circle. The screen should go back
even if the PSP is still reading names from the Memory Stick. To make
that possible, a separate thread does the slow file work. We call it
the file worker. The [main loop](003-now-playing.md#main) can keep
checking buttons while it waits for an answer.

A folder, a saved list or a song tag can be the first place that shows
Japanese text. The worker [prepares the font](japanese.md#music_font_prepare)
while reading those names. Main accepts the completed tables on DONE, even
if a later selection superseded the row. The tables can serve any song
until exit. A bad pack leaves the audio request intact.

## How a request moves

1. Main remembers the last folder the listener asked to see and the
   last song they selected. These can be in different folders.
2. [file_worker_poll](#file_worker_poll) chooses one request and sends
   WORK (1). Folder names go first, then playback metadata, confirmed
   edits and the [highlighted song's details](song-information.md). The
   badge groups and visible miniature requests follow those jobs.
   At startup the [library job](library-refresh.md) reads the last good
   list and checks up to 64 directory entries per turn. After publication
   and any cache save, free turns go to [album pictures](006-artwork.md#cover_step). A decoder opening a
   track gets first use of memory.
3. [file_thread](#file_thread) wakes up, reads the requested information
   and sends DONE (2). Even a cancelled job sends DONE. It means the
   worker has stopped writing and main can safely look at the answer.
4. Main checks for DONE once on each turn. It ignores an answer the
   listener no longer wants. Otherwise it uses the answer before the next
   call to file_worker_poll() can give the same space to another job.
   A detail read has its own answer. Main checks the pending path before
   making it visible. A new path means another selection superseded this one.
5. At exit, QUIT (4) wakes a sleeping worker. Main gives it up to half
   a second to close.

A new song or folder interrupts the startup reader. It can resume the
walk later from that same folder. An art_only reply contains just a
cover address. Main can receive it while playing and keep the title,
elapsed time and highlighted row. A tile_only reply refreshes [Playlist](playlist.md)
without changing the playing song. After the walk the worker sleeps
until a list, song or miniature needs it.

### Why an old cover cannot replace a new one

Imagine a switch from album A to B. The graphics chip has already finished
drawing A. Main clears the address of the old cover, saves B's path and
marks A's request as cancelled. The [picture readers](006-artwork.md)
check for cancellation between rows. Even if A finishes before the next
check, main discards the unwanted answer. Only after DONE can the worker
start putting B's colors in the same memory.

For two songs in A, a shared folder cover can stay on screen throughout the
change. [The queue](002-folder-playback.md#play_track) keeps the address
and [the reader](006-artwork.md#cover_load) recognizes the same path and
returns before it writes a single pixel. If A was still loading, the
screen has no address to keep yet.

Two songs in the same album can also have separate embedded images.
The worker reads the next saved picture into temporary memory. At DONE,
[cover_publish](006-artwork.md#cover_publish) copies a verified picture
between frames or discards a cancelled one. This keeps the old picture
visible with its own title until the next track is ready.

The PSP gives sound first choice of processor time, then main, then the
file worker. Their priority numbers are 24, 32 and 48. A smaller number
gets to run first. A slow image read can delay the next cover without
making the controller wait for that read.

Only main updates the [shared screen values](functions/startup.md#shared-application-state).
The [queue](002-folder-playback.md#folder_queue_start) keeps the
[folder list](../src/files/music_folder.h) that supplies the playing
songs. Files can let the worker replace the other list.

## Functions

### [`file_worker_start`](../src/files/file_worker.c#L682)

Set up a place for the WORK, DONE and QUIT signals before running the new
thread. Then give it the directory where YAPMP started. Otherwise a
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
    if (thread >= 0 && sceKernelStartThread(thread, bytes, bytes ? cwd : NULL) >= 0) {
        /* Only a running thread can eventually clear the scan indicator. */
        indexing = 1;
        return 1;
    }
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

### [`file_worker_scan`](../src/files/file_worker.c#L746)

Press Back twice quickly and two directories might be requested before the
first read finishes. Only the latest directory needs to reach the screen.
Replace the waiting name, but leave the name the worker is currently reading
alone.

<details>
<summary>Read the full function</summary>

```c
int file_worker_scan(MusicFolder *target, const char *path, FolderKind kind) {
    /* Forget work from the tab being replaced. The other tab still
     * owns its rows and may need more labels when we come back. */
    if (deferred && (deferred->kind == BROWSE_FOLDER) == (kind == BROWSE_FOLDER))
        deferred = NULL;
    /* Save the first unread group only when changing tabs. The worker
     * reads next_badge until DONE, so do not change that number here. */
    if (badge_folder && next_badge < badge_folder->count &&
        (badge_folder->kind == BROWSE_FOLDER) != (kind == BROWSE_FOLDER)) {
        deferred = badge_folder;
        deferred_row = next_badge;
    }
    /* Back may already have released the other tab's rows. When the
     * queue lends us that exact slot, its old badge position is obsolete. */
    if (deferred == target) deferred = NULL;
    file_worker_cancel_scan();
    /* A missing worker or a path without room for its terminator cannot
     * produce a complete listing. */
    if (!target || thread < 0 || strlen(path) >= sizeof(scan_path)) return 0;
    /* On rapid Back presses the next destination may equal the current
     * one. Only the main thread's waiting path is safe to change at this point. */
    /* Let a checksum yield after a block or a slow image after a row. */
    if (active == FILE_ART || active == FILE_THEME || active == FILE_LIBRARY || active == FILE_VERIFY) atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    pending_folder = target;
    pending_kind = kind;
    strcpy(scan_path, path);
    /* This confirms that a request is waiting. Only a later poll can
     * confirm whether the directory opened. */
    return 1;
}
```

</details>

### [`file_worker_cancel_scan`](../src/files/file_worker.c#L723)

Leave an album while its rates are loading. Main drops any remaining
groups and asks the worker to stop after its current file. The next scan
waits for DONE. A request for the playing song's title can continue.

<details>
<summary>Read the full function</summary>

```c
void file_worker_cancel_scan(void) {
    /* Stop scheduling headers for the old list. An active reader
     * still owns its separate result.folder pointer until DONE. */
    pending_folder = badge_folder = NULL;
    /* Cancel both phases of a listing. A selected song still needs
     * its cover and title even when the listener browses elsewhere. */
    if (active == FILE_SCAN || active == FILE_BADGES)
        atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
}
```

</details>

### [`file_worker_track`](../src/files/file_worker.c#L788)

Suppose a slow cover for the previous song arrives just after a skip. Cancel
that job even if the new path is invalid. Otherwise the previous artist
could appear beside the new filename. Only the newest valid path should be
left waiting.

For `demo/track.mp3`, subtracting the beginning of the path from the
address of the slash gives 4. Save that count with the path. A bare
`track.mp3` has no slash, so the check returns zero before subtracting.

A return of 1 means the path has a place in line. The worker cannot
start that job until main calls [file_worker_poll](#file_worker_poll).
That gives the queue time to release the old picture on a folder change.
If the request returns zero, the queue immediately shows the new filename
because no later reply can replace the old title.

<details>
<summary>Read the full function</summary>

```c
int file_worker_track(const char *path) {
    /* Replace stale tags and let the new title go ahead of optional
     * header reads. A checksum restarts at the interrupted file. */
    if (active == FILE_TRACK || active == FILE_BADGES || active == FILE_ART || active == FILE_THEME || active == FILE_LIBRARY || active == FILE_VERIFY)
        atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    track_path[0] = 0;
    const char *slash = strrchr(path, '/');
    /* C checks these conditions from left to right. A missing slash
     * stops the test before we subtract the two addresses. Both arrays
     * need one byte for a final zero. A rejected request leaves
     * track_path empty so the worker cannot use an old length. */
    if (thread < 0 || !slash || slash - path >= (int)MUSIC_PATH_SIZE ||
        strlen(path) >= sizeof(track_path)) return 0;
    /* The distance in bytes stays valid when we copy the path. A
     * pointer to the slash would still refer to the caller's string. */
    pending_folder_bytes = slash - path;
    strcpy(track_path, path);
    /* Only the path is ready. Even an unreadable song will produce a
     * reply with its filename once the worker tries to open it. */
    return 1;
}
```

</details>

### [`file_worker_poll`](../src/files/file_worker.c#L951)

When the group is ready, main copies MONO with the matching rate and
format. If the listener left the folder during the read, discard that
group so no pending badge lands on another album.

A [playlist edit](playlist-menu.md#write_playlist) always delivers its own answer.
A song change can make a picture obsolete, but the card may already
contain the new list. Return its success or failure before testing cancellation.

The first reply for an album lets Browse choose a row. Later replies
marked `badges_only` just need a redraw. If you moved to song six in the
meantime, accepting the whole list again would send you back to song one.

When starting a song, leave its details queued while the decoder opens.
If you skip from `demo/a.ogg` to `Live/Paris/b.ogg` during that time,
the next poll can send the newer name with its own folder length of 10.
If the first request had already started, its copy of 4 stays valid
until DONE. Each slot already has a path. Adding one four-byte count
to each costs eight bytes in total on the PSP.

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
        /* Save which job ended before releasing the single reply slot.
         * A cancelled group may be incomplete. Skip the entire answer
         * and schedule the newer request below in that case. */
        enum file_job finished = active;
        active = FILE_IDLE;
        /* Let a finished font accompany the first matching row. Even
         * a cancelled selection may have prepared useful shared letters. */
        music_font_publish();
        /* A second MP3 in the same folder can have a different picture.
         * Accept its colors only after the GPU has finished the prior frame. */
        if (finished == FILE_TRACK) cover_publish(!atomic_load_explicit(&cancelled, memory_order_relaxed));
        /* The worker has released its temporary name. Report only the
         * first file to fix. A cancelled page will get another turn. */
        if (finished == FILE_VERIFY || finished == FILE_THEME) {
            /* An urgent song can interrupt the PNG reader. It does not
             * establish that the image is bad. A check always finishes. */
            if (!warning[0] && problem[0] && (finished == FILE_VERIFY || !atomic_load(&cancelled)))
                strcpy(warning, problem);
            /* The verification reply carries no track or image data. */
            if (finished == FILE_VERIFY) return NULL;
        }
        /* The switch is one indivisible reply. Main uploads it before
         * another poll can start converting the new folder's PNGs. */
        if (finished == FILE_DESIGN) {
            /* Only a complete set changes the visible and saved row. */
            if (result.design > 0) {
                settings_theme = requested_design;
                next_sheet = THEME_BUTTONS;
                /* Retire only a previous theme warning. Other installation
                 * issues still need their own repair or full recheck. */
                if (!strncmp(warning, "themes/", 7)) warning[0] = 0;
            }
            requested_design = -1;
            return &result; /* Main ends the guard on both paths. */
        }
        /* A theme reply owns one whole sheet. Give main a turn to
         * install it between frames before another job can reuse result. */
        if (finished == FILE_THEME) {
            /* A hit gives main no new pixels. Never treat this result as
             * track metadata or let a subsequent request reuse its pointer. */
            return result.theme_data ? &result : NULL;
        }
        /* A rebuild starts with a private reset, before the first new walk. */
        if (finished == FILE_REBUILD) {
            /* The old walk has closed. No job owns album numbers now.
             * Reset the eight visible tile assignments before scanning. */
            warning[0] = 0; /* A repaired file deserves a fresh check. */
            cover_rebuild();
            indexing = 1;
            return NULL;
        }
        /* A library handoff must wait for any menu borrowing its names. */
        if (finished == FILE_LIBRARY) {
            indexing = library == LIBRARY_SCAN || library == LIBRARY_CACHED;
            return NULL;
        }
        /* A queued replacement makes this answer stale. In both cases
         * keep it out of the playback reply path. Only the menu reads it. */
        if (finished == FILE_INFO) {
            details_ready = !details_path[0];
            return NULL;
        }
        /* A completed write hands the destination back to the menu. */
        if (finished == FILE_EDIT) {
            /* A name change can have restarted an unfinished walk. */
            indexing = library == LIBRARY_SCAN || library == LIBRARY_CACHED;
            edit = (PlaylistRequest){0};
            return &result;
        }
        /* A walk step may finish without producing any screen update. */
        if (finished == FILE_TILE) {
            /* The last frame is finished. It is safe to replace one square. */
            cover_accept_tile();
            return &result;
        } else if (finished == FILE_ART) {
            /* Time only a memory shortage. Ordinary steps can continue now. */
            if (progress == COVER_WAIT) waited_at = sceKernelGetSystemTimeLow();
            /* A failed save ends the walk too. Never retry the entire
             * library on every frame or carry the override into startup. */
            if (progress == COVER_DONE || progress == COVER_PARTIAL) {
                /* Only a manual pass changes the Settings message. */
                if (force_cache) {
                    cache_status = warning[0] || cache_failed || progress == COVER_PARTIAL ?
                                   CACHE_INCOMPLETE : CACHE_COMPLETE;
                    force_cache = 0;
                }
                progress = COVER_DONE;
            }
            /* An unreadable song or a pending selection cannot inherit
             * an earlier song's image. Free rejected colors here too. */
            int accept = result.opened && !track_path[0];
            cover_publish(accept);
            /* Only a complete, current picture changes Now Playing. */
            if (result.track.cover && accept) return &result;
        } else if (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
            /* Main owns all visible rows again. Copy the small answers
             * only now so a frame cannot see half a label. */
            if (finished == FILE_BADGES) {
                /* Advance one song per slot. A short final group ends
                 * at count, before any unused slot could be copied. */
                for (int i = 0; i < BADGE_GROUP && next_badge < badge_folder->count; ++i) {
                    MusicEntry *entry = &badge_folder->entries[next_badge++];
                    entry->format = badges[i].format;
                    entry->rate = badges[i].rate;
                    entry->mono = badges[i].mono; /* Publish with the matching codec. */
                }
            } else if (finished == FILE_SCAN) {
                /* Publish the names in album or playlist order. Subfolders
                 * come first and never need an audio header. */
                badge_folder = result.folder;
                next_badge = badge_folder->directories;
            }
            /* A badge reply updates existing rows. Main must keep the
             * highlight and scroll position where the listener put them. */
            result.badges_only = finished == FILE_BADGES;
            return &result;
        }
    }

    /* Only resume the other tab once a fresh scan and all its badge
     * groups have finished. The old cursor remains in its own screen. */
    if (deferred && !pending_folder && (!badge_folder || next_badge >= badge_folder->count)) {
        badge_folder = deferred;
        next_badge = deferred_row;
        deferred = NULL;
    }
    /* When both requests are waiting, show the folder first so the
     * listener can browse. Leave track_path alone. We will still find
     * that song request here after the folder is ready. */
    if (pending_folder) {
        active = FILE_SCAN;
        result.folder = pending_folder;
        result.folder->kind = pending_kind;
        pending_folder = NULL;
        strcpy(active_path, scan_path);
    } else if (track_path[0]) {
        /* Give a new decoder the first turn. In PPSSPP, starting the
         * Vorbis module while the file thread split the song path
         * caused invalid memory accesses. Leave the request intact
         * until playback starts, fails or stops. Main keeps reading
         * buttons and a newer selection can still replace this one. */
        if (mp3_state() == PLAYBACK_LOADING) return NULL;
        /* Consume the path once. Clearing its first byte after copying
         * tells the next poll that no song is waiting. */
        active = FILE_TRACK;
        result.folder = NULL;
        /* Publish both parts of this song before sending WORK. They
         * remain together until DONE, even if another song is queued. */
        active_folder_bytes = pending_folder_bytes;
        strcpy(active_path, track_path);
        track_path[0] = 0;
    } else if (edit.path) {
        /* Finish confirmed edits before optional badges and artwork. */
        active = FILE_EDIT;
        result.folder = NULL;
    } else if (details_path[0]) {
        /* Main validated the last slash when accepting the request.
         * Copy before clearing so a second selection can wait separately. */
        active = FILE_INFO;
        result.folder = NULL;
        strcpy(active_path, details_path);
        active_folder_bytes = strrchr(active_path, '/') - active_path;
        details_path[0] = 0;
    } else if (requested_design >= 0 && mp3_state() != PLAYBACK_LOADING) {
        /* Let a song open first. Once it has its decoder the file
         * worker can borrow enough memory for the replacement set. */
        active = FILE_DESIGN;
        result.folder = NULL;
    } else if (rebuild_pending && mp3_state() != PLAYBACK_LOADING) {
        /* Song requests, playlist edits and inspection all go first.
         * Hand off just once, after receiving the previous job's DONE. */
        rebuild_pending = 0;
        active = FILE_REBUILD;
        result.folder = NULL;
    /* Wait during decoder startup. Once names are visible, let the
     * current folder finish its badges before another library step. */
    } else if ((library == LIBRARY_SCAN || library == LIBRARY_SAVE) &&
               mp3_state() != PLAYBACK_LOADING && (!collections_ready() || !badge_folder ||
                                                   next_badge >= badge_folder->count)) {
        /* Show the cached library promptly on startup. Once it is visible,
         * finish a newly opened folder's badge requests between scan steps. */
        active = FILE_LIBRARY;
        result.folder = NULL;
    } else if (badge_folder && next_badge < badge_folder->count) {
        /* A selected track and a new directory both take priority.
         * Borrow this list for reading until the next DONE. */
        active = FILE_BADGES;
        result.folder = badge_folder;
    } else if (cover_request_tile()) {
        /* Give visible art priority over converting the next album. */
        active = FILE_TILE;
        result.folder = NULL;
    } else if (library == LIBRARY_DONE && checking < CHECK_DONE && mp3_state() != PLAYBACK_LOADING) {
        /* A folder, track or visible tile always gets its turn first. */
        active = FILE_VERIFY;
        result.folder = NULL;
    } else if (library == LIBRARY_DONE && next_sheet < THEME_COUNT && mp3_state() != PLAYBACK_LOADING) {
        /* Check one sheet between other jobs. Finish the small PNG
         * converter before considering the album reader's larger heap. */
        active = FILE_THEME;
        result.folder = NULL;
    } else if (library == LIBRARY_DONE && progress != COVER_DONE && mp3_state() != PLAYBACK_LOADING) {
        /* Give sound first use of memory. A shortage costs one check per
         * second. Unsigned subtraction works across a clock wrap too. */
        if (progress == COVER_WAIT && sceKernelGetSystemTimeLow() - waited_at < 1000000u)
            return NULL;
        active = FILE_ART;
        result.folder = NULL;
    } else {
        /* There is no file to read. Let the reader stay asleep. */
        return NULL;
    }
    /* A picture arriving later must never replace the playing title. */
    result.design = 0; /* Old page pointers no longer belong to this job. */
    result.theme_data = NULL; /* Main consumed any previous page before polling again. */
    result.edit = 0; /* Never repeat the previous write on a song reply. */
    result.tile_only = active == FILE_TILE;
    result.art_only = active == FILE_ART;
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

### [`file_thread`](../src/files/file_worker.c#L466)

Both jobs share the validated path. Inspection fills its own SongDetails. A slow file can finish after the panel closes without giving the playback screen a new title.

The worker uses the checked length to copy just the folder name. In a
PPSSPP run switching to 48 kHz, the second slash search returned zero
even though the path still contained slashes. Subtracting the start
address led to an invalid copy. Reusing the validated count prevents
that copy. Waiting for the decoder to finish opening also avoided
invalid reads during the module start in the repeat test.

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
                PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, &bits, NULL) < 0) {
            collections_discard();
            cover_scan_close();
            return -1;
        }
        /* Exit wins over waiting jobs. Release even a paused directory
         * walk before main deletes this thread. */
        if (bits & FILE_QUIT) {
            collections_discard();
            cover_scan_close();
            return 0;
        }

        /* Each job owns different fields of the reply until DONE.
         * Artwork preparation never needs a writable Browse list. */
        if (active == FILE_EDIT) {
            /* This job touches a single playlist file. It never opens a
             * referenced song. Main keeps the path alive until DONE. */
            result.edit = write_playlist();
            /* A new filename or deletion invalidates a partial directory
             * walk. Appending a track leaves the indexed paths unchanged. */
            if (result.edit == 1 && (edit.kind == PLAYLIST_CREATE || edit.kind == PLAYLIST_COPY ||
                                     edit.kind == PLAYLIST_DELETE)) {
                /* Main will apply the edit before it sends the next WORK. */
                if (library == LIBRARY_DONE || library == LIBRARY_SAVE) library = LIBRARY_SAVE;
                else {
                    /* Discard even a completed walk waiting on the menu.
                     * A later publication must never undo this edit. */
                    collections_discard();
                    library = LIBRARY_SCAN;
                    edited_names = 1;
                }
            }
        } else if (active == FILE_REBUILD) {
            /* A previous scan can still own directory handles. Close
             * them here so Settings never waits on the Memory Stick. */
            collections_discard();
            cover_scan_close();
            checking = CHECK_EN; /* Recheck even resources already in memory. */
            next_sheet = THEME_BUTTONS;
            force_cache = 1;
            cache_failed = 0;
            library = LIBRARY_SCAN;
            progress = COVER_MORE;
        } else if (active == FILE_LIBRARY) {
            /* A save is a separate idle job. Playback can start between
             * accepting a new list and writing its cache. */
            if (library == LIBRARY_SAVE) {
                /* A full card leaves the RAM library available. Keep going
                 * so one failure cannot prevent other repairs. */
                if (!collections_save()) cache_failed = 1;
                library = LIBRARY_DONE;
                edited_names = 0;
            } else {
                /* A matching scan can finish without a swap. If an earlier
                 * edit changed RAM, the old disk copy still needs updating. */
                library = collections_scan(&cancelled, force_cache);
                /* A complete forced walk always requests a save. A missing
                 * root or truncated walk must keep the old index intact. */
                if (force_cache && library == LIBRARY_DONE) cache_failed = 1;
                /* An edit still needs saving after the restarted walk. */
                if (library == LIBRARY_DONE && edited_names && !force_cache) library = LIBRARY_SAVE;
            }
        } else if (active == FILE_VERIFY) {
            /* Keep going after each error. Only an invalid theme definition
             * prevents packing, since those conversion rules are ambiguous. */
            const char *bad = NULL;
            /* Each case reads one resource or the small settings group.
             * Break hands its result back to the common copy below. */
            switch (checking) {
            case CHECK_EN:
            case CHECK_ES:
                /* Both must fit, even when the listener uses only English. */
                if (!language_check(checking == CHECK_ES))
                    bad = checking == CHECK_ES ? "language/dictionary/es.ini" : "language/dictionary/en.ini";
                break;
            case CHECK_CONTROLS:
                /* An invalid group still has working default buttons. */
                if (!controls_check()) bad = "store/controls.ini";
                break;
            case CHECK_SETTINGS:
                bad = settings_check(NULL); /* Inspect disk without applying it. */
                break;
            case CHECK_FONT:
                /* Keep Japanese tables off the heap for Latin-only titles. */
                if (!music_font_check(force_cache)) bad = "language/fonts/shinonome14.bin";
                break;
            case CHECK_THEME:
                bad = settings_check(settings_themes[settings_theme]);
                /* Preserve the last good sheets if the INI cannot be trusted. */
                if (bad) next_sheet = THEME_COUNT;
                package_row = 0; /* Begin a new installation pass, including on rebuild. */
                break;
            case CHECK_PACKAGE:
                /* Another turn is needed after a large read or cancellation.
                 * Keep the current stage until the last row has finished. */
                if (package_step(&package_row, force_cache, &cancelled, &bad)) checking = CHECK_DONE;
                break;
            case CHECK_DONE:
                break; /* No resource beyond the last check. */
            }
            strcpy(problem, bad ? bad : "");
            /* The package can take many turns. Earlier checks take one each. */
            if (checking < CHECK_PACKAGE) ++checking;
        } else if (active == FILE_DESIGN) {
            /* No other image initialization runs on this worker at the
             * same time. Keep its guard through main's final upload. */
            psp_status_guard(0, GUARD_ART);
            result.design = theme_cache_stage(settings_themes[requested_design], result.pages) ? 1 : -1;
        } else if (active == FILE_THEME) {
            /* A whole sheet is the unit stored in the cache. A cancelled
             * conversion has no valid pixels and gets another turn later. */
            result.sheet = next_sheet;
            int saved = theme_cache_step(next_sheet, force_cache, &cancelled, &result.theme_data, problem);
            /* Skip failures as well as successes to avoid a retry loop. */
            if (saved >= 0) ++next_sheet;
            /* Keep going after an invalid PNG but warn at the end. */
            if (!saved) cache_failed = 1;
        } else if (active == FILE_TILE) {
            /* Copy only a requested miniature into private reply storage. */
            cover_read_tile();
        } else if (active == FILE_ART) {
            /* Only the picture field can change on this turn. */
            progress = cover_step(&cancelled, &result.track.cover);
        } else if (active == FILE_BADGES) {
            /* The list itself stays available for navigation. */
            read_badges(result.folder, next_badge);
        } else if (result.folder) {
            /* Only a fresh directory request owns a writable list. */
            scan_folder(result.folder, active_path);
            /* THE BOOK 3 uses Latin letters but some of its tracks use
             * kana. Check the rows we actually kept, including mix entries.
             * A cancelled job need not inspect any further names. */
            for (int i = 0; i < result.folder->count && !atomic_load(&cancelled); ++i) {
                /* One attempt serves all remaining rows for this run. */
                if (music_font_prepare(result.folder->entries[i].name)) break;
            }
        } else {
            /* For demo/track.mp3, main already checked that the slash
             * is at byte 4. Copy "demo" and add a zero for the cover
             * search. Leave the full path intact for the song itself.
             * Searching again and subtracting a missing slash from a
             * pointer could give memcpy a huge, invalid byte count. */
            char folder[MUSIC_PATH_SIZE];
            memcpy(folder, active_path, active_folder_bytes);
            folder[active_folder_bytes] = 0;
            /* Inspection owns no artwork. Only a playback job can replace
             * the title and picture that main reads through result. */
            if (active == FILE_INFO) {
                details.opened = track_info_load(&details.track, folder, active_path,
                                                 &cancelled, &details.properties);
            } else {
                /* A normal song request still looks up its album cover. */
                result.opened = track_info_load(&result.track, folder, active_path, &cancelled, NULL);
            }
        }
        /* Even a cancelled job returns ownership before another starts. */
        sceKernelSetEventFlag(events, FILE_DONE);
    }
}
```

</details>

### [`scan_folder`](../src/files/file_worker.c#L200)

Reuse a row where Aisai used to show MONO. Clear the mono bit
when the next name arrives. Its folder bit still tells the sorter
whether to put this row before the songs.

If opening `ms0:/MUSIC` fails, try `ms0:/PSP/MUSIC` and then the local
`MUSIC`. The first successful open gives us a directory handle and the
path to keep. Use both together so the names we show lead to the same
files on Cross. A missing album never starts another search for a root.

Read one name at a time. A folder becomes a row you can open. Each
candidate song gets a [header check](playback-review.md#audio_probe)
in a later job, after Browse has received the list.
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

If opening the directory fails, the worker returns FOLDER_OPEN_ERROR.
The main thread decides how to say that in the current language.
The worker never reads text while the main thread replaces it.

<details>
<summary>Read the full function</summary>

```c
static void scan_folder(MusicFolder *folder, const char *path) {
    /* The chained assignment sets all three numbers to zero. That hides
     * the previous names at once. We overwrite just the rows needed for
     * this folder. */
    /* The queue handed us an unused slot. Release the old mix's parents
     * one by one before losing its count. free(NULL) is safe on album rows. */
    for (int i = 0; i < folder->count; ++i) {
        free(folder->parents[i]);
        folder->parents[i] = NULL;
    }
    folder->count = folder->directories = folder->truncated = 0;
    folder->notice = FOLDER_OK;
    /* Ordinary scans receive a copied path. A group already owns its
     * source path, which must stay separate from the destination. */
    if (path) strcpy(folder->path, path);
    /* Saved mixes and private session rows both preserve line order. */
    if (folder->kind == CUSTOM_LIST || folder->kind == RAM_QUEUE) {
        collections_read_mix(folder, &cancelled);
        return;
    }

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
     * with an error code that Browse can translate. Skip the close because there is no valid handle. */
    if (dir < 0) {
        folder->notice = FOLDER_OPEN_ERROR;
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
        if (read < 0) folder->notice = FOLDER_READ_ERROR;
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
        /* Browse keeps subfolders. Playlist shows only this album's
         * own songs. Both views skip unsupported filenames. */
        if (directory ? folder->kind == ALBUM_FOLDER : format == AUDIO_UNKNOWN) continue;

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
         * The folder and mono bits share one byte beside the format and rate. */
        entry->format = directory ? AUDIO_UNKNOWN : format;
        entry->rate = 0;
        entry->mono = 0; /* No header yet, even if this row used to be mono. */
        /* Publish the names first. Opening even one song here would
         * delay the whole list on a slow Memory Stick. */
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

### [`read_badges`](../src/files/file_worker.c#L329)

On the ninth song the worker reuses slot zero. Reset its mono flag
before opening the file. If the open fails, the ninth song cannot
inherit MONO from the first. An Opus header can identify one channel
even if the original recording rate is unknown.

Choose song ten while the reader is checking song three. The main
thread can already start playback. It asks the file worker to finish
the current header, read the chosen song's details, then retry the
interrupted group. Leaving the folder drops unfinished groups entirely.

Compare the last two Opus test rows. Shinkai and Kotonoha need the same
decoder, but [their recorded rates](opus-playback.md#audio_badge_rate)
choose different pictures. Check the full number before copying it into
the two-byte row field. A value such as 96,000 would overflow that field.

The reader borrows names without modifying the visible list. It writes
up to eight small answers in 32 bytes. Only main copies those answers
to the rows after DONE. An unreadable file keeps a zero rate, even if
the previous group had a good song at the same position.

```mermaid
sequenceDiagram
    participant B as Browse
    participant W as File worker
    B->>W: List Album
    W->>B: Sorted names
    B->>B: Show the list and accept buttons
    B->>W: Read headers for songs 1 to 8
    W->>B: Rates and formats
    B->>B: Update the labels and keep the cursor
```

<details>
<summary>Read the full function</summary>

```c
static void read_badges(const MusicFolder *folder, int start) {
    /* Each slot belongs to the next song. Stop at the group boundary
     * or the last real row, whichever comes first. */
    for (int i = 0; i < BADGE_GROUP && start + i < folder->count; ++i) {
        /* The caller discards an interrupted group. Return before
         * opening another file so a new request can use this thread. */
        if (atomic_load_explicit(&cancelled, memory_order_relaxed)) return;
        const MusicEntry *entry = &folder->entries[start + i];
        /* A missing or damaged song keeps its suffix and no speed.
         * Clear the last group's answer even if this open fails. */
        badges[i].format = entry->format;
        badges[i].rate = 0;
        badges[i].mono = 0; /* Failure must clear the last group's MONO label. */
        char song[MP3_PATH_SIZE];
        /* A custom row can point at a different album than its neighbor. */
        const char *parent = folder->parents[start + i];
        int length = snprintf(song, sizeof(song), "%s/%s", parent ? parent : folder->path, entry->name);
        /* Skip an incomplete path rather than probe a different song. */
        if (length <= 0 || length >= (int)sizeof(song)) continue;
        FILE *file = fopen(song, "rb");
        /* A missing file cannot tell us its rate. Try the next name. */
        if (!file) continue;
        /* An OMA suffix alone cannot distinguish AT3 from AT3+.
         * Inspect its header and close our own stream after the probe.
         * The audio thread keeps its independent playback position. */
        AtracLayout layout;
        int atrac = entry->format == AUDIO_AT3 || entry->format == AUDIO_AT1;
        AudioHeader header = atrac ? audio_atrac(file, &layout) :
                                     audio_probe(file, entry->format);
        /* Use the recording's rate even before playback. For an Opus
         * song this can be 44,100 while its decoder runs at 48,000. */
        unsigned int hz = audio_badge_rate(header);
        fclose(file);
        /* Only a successful ATRAC probe supplied a usable layout. */
        if (hz && atrac) badges[i].format = layout.format;
        /* Two songs with identical .ogg endings can use different
         * decoders. Copy only a verified Opus or Vorbis choice. */
        if (header.codec) badges[i].format = header.codec;
        /* An Opus song can have a known channel count with no recorded
         * source rate. Keep MONO independent of the two speed pictures. */
        badges[i].mono = header.mono;
        /* Classic has speed symbols for these two rates. */
        if (hz == 44100 || hz == 48000) badges[i].rate = hz;
    }
}
```

</details>

### [`compare_entries`](../src/files/file_worker.c#L170)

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

### [`file_worker_shutdown`](../src/files/file_worker.c#L1246)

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
    /* A track could have finished just before QUIT with nobody left
     * to display it. The stopped worker cannot touch those rows now. */
    cover_publish(0);
    /* A finished but unclaimed theme reply still belongs to the worker.
     * Once main accepts a page, active no longer names FILE_THEME. */
    if (active == FILE_THEME) free(result.theme_data);
    /* A switch can finish just as Exit closes the player. Only
     * complete, unclaimed sets still own all eight allocations. */
    if (active == FILE_DESIGN && result.design > 0) {
        /* Free each page once after the worker has stopped writing. */
        for (int i = 0; i < THEME_COUNT; ++i) free(result.pages[i]);
    }
    sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
    thread = -1;
}
```

</details>

### [`file_worker_prepare_sleep`](../src/files/file_worker.c#L1214)

Imagine pressing POWER while the reader is checking a song title.
Main gives that job 250 ms to finish. Reading DONE without clearing
it lets the normal poll deliver the title after wake. If the job
takes longer, the worker still owns its memory and main must skip
its own suspend request. Between library batches we can also have
a directory open. Discard that unfinished walk and start again
from the root after wake. The albums already on screen stay visible.

<details>
<summary>Read the full function</summary>

```c
int file_worker_prepare_sleep(void) {
    /* A failed startup has no files or worker signals to wait for. */
    if (thread < 0) return 1;
    SceUInt timeout = 250000; /* A quarter second after the audio wait. */
    /* Only a submitted job owes DONE. Never take its reply on timeout
     * or clear the bit that file_worker_poll() needs after wake. */
    if (active != FILE_IDLE &&
        sceKernelWaitEventFlag(events, FILE_DONE, PSP_EVENT_WAITOR, NULL, &timeout) < 0)
        return 0;
    /* A cached list awaiting publication also has a root directory open.
     * The visible list and any queued edits remain owned by main. */
    if (library == LIBRARY_SCAN || library == LIBRARY_CACHED) {
        collections_discard();
        library = LIBRARY_SCAN;
    }
    /* The MP3 fallback can have a directory open between songs. Release
     * it now. A remaining artwork job starts a fresh walk after wake. */
    cover_scan_close();
    /* No more reads start until main resumes calling file_worker_poll(). */
    return 1;
}
```

</details>
