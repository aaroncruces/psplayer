# 002 · Listen to a folder

Choose an MP3 and keep listening in the [displayed order](first-release.md#playback-order).
During playback, tap left or right to play a neighboring
track. At either boundary the button does nothing. Selecting or skipping
starts playback even if the previous track was paused.

The browser gives the UI thread a snapshot of the folder path and visible
MP3 names. The audio worker still handles one track at a time. Only natural
completion advances automatically. Stop cancels playback and an unreadable
track leaves an error visible until the user acts.

Check in PPSSPP that a short recording advances into a known tone, that the
cursor stays put, and that leaving the folder preserves the playing list.
Verify skip, stop at the end, switching lists, error recovery and pause.
Use a later increment for seeking and persistent resume.

## Function review

Selecting a file builds a list once. During playback, the main loop passes
each natural end to the same function as the Right button. The queue keeps
one directory and up to 128 names, using 33 KiB for the stored names and directory, plus a 1,280-byte full path. No list
allocation or directory read is needed to advance.

### [`file_browser_open`](../src/screens/file_browser_screen.c#L79)

Opening a directory replaces the browser rows. The 128-row cap applies before sorting and counts both folders and MP3s. The plus sign on the count warns about truncation.

<details>
<summary>Read the full function</summary>

```c
void file_browser_open(void) {
    /* A new listing starts at the top and clears the previous scan's
     * notice. */
    count = selected = first = truncated = 0;
    notice = NULL;
    /* dir is a handle, with negative values for failure. Try the relative
     * fallback only at the initial root so a failed subfolder stays
     * visible. */
    int dir = sceIoDopen(folder);
    if (dir < 0 && !strcmp(folder, "ms0:/MUSIC")) {
        /* PPSSPP and host0 can also use a MUSIC folder next to the binary. */
        dir = sceIoDopen("MUSIC");
        /* Remember the path that worked for later opens and track
         * selection. */
        if (dir >= 0) strcpy(folder, "MUSIC");
    }
    /* Without a handle there is nothing to close. Keep the empty list and
     * show the notice instead of attempting to read. */
    if (dir < 0) {
        notice = "Cannot open this folder.";
        return;
    }

    /* The SDK fills one reusable record. Each positive result is an entry,
     * zero ends the scan and a negative result signals an error. */
    SceIoDirent item = {0};
    int result;
    while ((result = sceIoDread(dir, &item)) > 0) {
        /* Skip dot entries, including the parent directory. Circle handles
         * going up without adding a special row. */
        if (item.d_name[0] == '.') continue;
        /* Accept either directory indicator. Keep directories regardless of
         * extension and require a final .mp3 suffix for every file. */
        int is_folder = FIO_S_ISDIR(item.d_stat.st_mode) || FIO_SO_ISDIR(item.d_stat.st_attr);
        const char *ext = strrchr(item.d_name, '.');
        if (!is_folder && (!ext || strcasecmp(ext, ".mp3"))) continue;
        /* Apply the limit while scanning. The plus sign in the header
         * means there were more entries than this in-memory list holds. */
        if (count == FOLDER_CAPACITY) {
            truncated = 1;
            break;
        }
        /* Post-increment takes the next free slot before increasing count.
         * Force termination even when the source filled the whole field. */
        Entry *entry = &entries[count++];
        entry->folder = is_folder;
        memcpy(entry->name, item.d_name, sizeof(entry->name));
        entry->name[sizeof(entry->name) - 1] = 0;
    }
    /* Closing here covers both natural completion and the capacity break.
     * On a read error, sort the rows already obtained and show a warning. */
    sceIoDclose(dir);
    if (result < 0) notice = "Folder read failed.";
    qsort(entries, count, sizeof(Entry), compare_entries);
}
```

</details>

### [`compare_entries`](../src/screens/file_browser_screen.c#L65)

The comparison receives two row addresses from qsort. Folders sort first. Names are then compared without regard to case.

<details>
<summary>Read the full function</summary>

```c
static int compare_entries(const void *a, const void *b) {
    /* qsort passes untyped addresses. Restore the Entry type for field
     * access. A directory on the left makes the difference negative and
     * sorts first. */
    const Entry *left = a, *right = b;
    if (left->folder != right->folder) return right->folder - left->folder;
    /* Within a group, return the name comparison directly, including ties. */
    return strcasecmp(left->name, right->name);
}
```

</details>

### [`file_browser_resume`](../src/screens/file_browser_screen.c#L51)

Returning from Now Playing preserves the cursor and first visible row when entries exist. An empty list triggers another directory read.

<details>
<summary>Read the full function</summary>

```c
void file_browser_resume(void) {
    /* A nonempty list already has a valid cursor and scroll offset.
     * An empty list might mean the app started directly in the demo. */
    if (!count) file_browser_open();
}
```

</details>

### [`file_browser_screen_update`](../src/screens/file_browser_screen.c#L162)

Circle returns before the remaining input is handled. Cross either builds a child directory path or hands the selected song to play_selection.

<details>
<summary>Read the full function</summary>

```c
void file_browser_screen_update(unsigned int pressed) {
    /* Handle Back first so the user can leave even an empty or unreadable
     * directory. Both the device root and relative MUSIC lead Home. */
    if (pressed & PSP_CTRL_CIRCLE) {
        char *slash = strrchr(folder, '/');
        if (!slash || !strcmp(folder, "ms0:/MUSIC")) {
            setActiveScreen(HOME);
        } else {
            /* Replacing the last slash with a zero shortens the path in
             * place to its parent. Rebuild the rows for that parent. */
            *slash = 0;
            file_browser_open();
        }
        /* Consume this sample so a simultaneous Cross cannot reopen a
         * child. */
        return;
    }
    /* With no rows there is no valid cursor. Otherwise both moves stop at
     * the list boundaries. */
    if (!count) return;
    if ((pressed & PSP_CTRL_UP) && selected > 0) selected--;
    if ((pressed & PSP_CTRL_DOWN) && selected + 1 < count) selected++;
    /* Keep the cursor inside [first, first + ROWS). Scrolling down places
     * the selection in the last visible slot. */
    if (selected < first) first = selected;
    if (selected >= first + ROWS) first = selected - ROWS + 1;
    /* Cross acts on the row after movement. Play a file and return before
     * the directory path logic can run. */
    if (pressed & PSP_CTRL_CROSS) {
        Entry *entry = &entries[selected];
        if (!entry->folder) {
            play_selection();
            return;
        }
        /* Build a candidate separately. snprintf counts the bytes it would
         * have written, so equality with capacity already means truncation. */
        char path[sizeof(folder)];
        if (snprintf(path, sizeof(path), "%s/%s", folder, entry->name) >= (int)sizeof(path)) {
            notice = "Path too long.";
        } else {
            /* Only a complete path replaces the current one. Opening it
             * also replaces the row that entry points to. */
            strcpy(folder, path);
            file_browser_open();
        }
    }
}
```

</details>

### [`play_selection`](../src/screens/file_browser_screen.c#L140)

The row index includes folders. Count only files when calculating the track index. The temporary array holds pointers into the rows, so the queue must copy the names before the browser reads another directory.

<details>
<summary>Read the full function</summary>

```c
static void play_selection(void) {
    /* names holds borrowed pointers. tracks is the next free file slot and
     * index stays -1 until the selected MP3 is found. */
    const char *names[FOLDER_CAPACITY];
    int tracks = 0;
    int index = -1;
    /* Skip folders without consuming a slot. Record the selected index
     * before incrementing the file count. */
    for (int i = 0; i < count; ++i) {
        if (entries[i].folder) continue;
        if (i == selected) index = tracks;
        names[tracks++] = entries[i].name;
    }
    /* Clear a stale notice only if the queue accepted the selection. */
    notice = folder_queue_start(folder, names, tracks, index) ? NULL : "Path too long.";
}
```

</details>

### [`file_browser_screen_render`](../src/screens/file_browser_screen.c#L214)

The blue highlight follows the cursor. The strip uses the queue position and player filename. Selecting the next song automatically can change the strip while the highlight stays put.

<details>
<summary>Read the full function</summary>

```c
void file_browser_screen_render(void) {
    /* Reuse this scratch line after each draw. The limits below leave room
     * for labels and the terminating zero within 66 bytes. */
    char line[66];
    framebuffer_clear(WHITE);
    framebuffer_fill_rect(0, 0, 480, 30, 0xffeeeae7);
    framebuffer_text(12, 11, "Music", INK);
    snprintf(line, sizeof(line), "%.44s", folder);
    framebuffer_text(75, 11, line, MUTED);
    /* A plus sign indicates the displayed count is a lower bound. */
    snprintf(line, sizeof(line), "%d%s", count, truncated ? "+" : "");
    framebuffer_text(435, 11, line, MUTED);
    /* An empty list has no cursor. Fill its space with instructions. */
    if (!count) {
        framebuffer_text(24, 101, "No MP3s found", INK);
        framebuffer_text(24, 121, "Add MP3 files to MUSIC, then reopen this screen.", MUTED);
    }
    /* Start at the scrolled offset and stop at either the list end or the
     * window edge. Each row occupies 22 pixels below the header. */
    for (int i = first; i < count && i < first + ROWS; i++) {
        int y = 33 + (i - first) * 22;
        /* Only the selected row gets a blue background and white text. The
         * prefix distinguishes folders from playable rows. */
        if (selected == i) framebuffer_fill_rect(0, y, 480, 22, BLUE);
        snprintf(line, sizeof(line), "%s  %.58s", entries[i].folder ? "DIR" : "MP3", entries[i].name);
        framebuffer_text(12, y + 7, line, selected == i ? WHITE : INK);
    }

    /* These labels follow the numeric order of PlaybackState. Read whole
     * seconds separately for the clock in the footer. */
    PlaybackState status = mp3_state();
    const char *labels[] = {"Ready", "Opening", "Playing", "Paused", "Finished", "Cannot play"};
    unsigned int elapsed = mp3_seconds();
    framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    /* Idle shows just its label. An active or completed attempt also shows
     * the saved queue position and filename, independent of the cursor. */
    if (status == PLAYBACK_IDLE) {
        snprintf(line, sizeof(line), "%s", labels[status]);
    } else {
        snprintf(line, sizeof(line), "%s  %d/%d  %.32s", labels[status],
                 folder_queue_position(), folder_queue_count(), mp3_name());
    }
    /* A directory notice temporarily replaces the playback summary. */
    framebuffer_text(12, 226, notice ? notice : line, INK);
    /* Omit the clock when idle or in error. Division gives full minutes and
     * the remainder gives seconds within the current minute. */
    if (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR) {
        snprintf(line, sizeof(line), "%02u:%02u", elapsed / 60, elapsed % 60);
        framebuffer_text(416, 226, line, BLUE);
    }
    framebuffer_text(12, 250, "X Open/play   <> Skip   Square Pause   Triangle Stop   O Back", MUTED);
}
```

</details>

### [`folder_queue_start`](../src/audio/folder_queue.c#L83)

Validate every length before replacing anything. The arrays reserve 128 × 256 bytes for names and 1,024 bytes for the shared directory. A successful selection means playback was requested. The decoder reports errors independently.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_start(const char *folder, const char *const names[], int count, int selected) {
    /* Reject empty or oversized lists and any selection outside the
     * proposed list. No old queue data has been overwritten yet. */
    if (count > FOLDER_CAPACITY || selected < 0 || selected >= count) return 0;
    /* Check the directory once, then each filename. The strict upper bound
     * reserves a byte for the final zero in every destination. */
    if (strlen(folder) >= MUSIC_PATH_SIZE) return 0;
    for (int i = 0; i < count; ++i) {
        if (strlen(names[i]) >= TRACK_NAME_SIZE) return 0;
    }

    /* Validate every name before the first write. Copying just the
     * pointers would leave the queue referring to reused browser rows. */
    strcpy(directory, folder);
    for (int i = 0; i < count; ++i) strcpy(tracks[i], names[i]);
    /* Publish the length only after all names are ours. Success here says
     * the request was accepted, even if decoding later fails. */
    length = count;
    play_track(selected);
    return 1;
}
```

</details>

### [`play_track`](../src/audio/folder_queue.c#L66)

Build a full path for just the current song. The UI starts the audio worker, then loads display data using a separate file handle. Opening and decoding artwork can briefly delay input during selection.

<details>
<summary>Read the full function</summary>

```c
static void play_track(int index) {
    current = index;
    snprintf(path, sizeof(path), "%s/%s", directory, tracks[index]);
    folder_queue_play();
    track_info_load(directory, path);
}
```

</details>

### [`folder_queue_skip`](../src/audio/folder_queue.c#L111)

A signed index lets the first track test for a previous position of −1. A natural end uses the same next-track check as Right. When the last track ends, the selection and Finished status remain visible.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_skip(int direction) {
    /* Idle preserves the selection for replay. Only a single signed step
     * during non-idle playback may move it. */
    if (mp3_state() == PLAYBACK_IDLE || (direction != -1 && direction != 1)) return 0;
    /* A signed index can represent -1 at the start of the list. The
     * main loop also reaches this boundary check after the final song. */
    int next = current + direction;
    /* At either boundary leave the current song selected. Returning zero on
     * the last track also tells main that no redraw for a skip is due. */
    if (next < 0 || next >= length) return 0;
    play_track(next);
    return 1;
}
```

</details>

### [`folder_queue_position`](../src/audio/folder_queue.c#L129)

The array starts at index zero. Adding one turns that index into a display number and turns the initial sentinel of −1 into zero.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_position(void) {
    /* Adding one maps the no-selection sentinel -1 to display position
     * zero. */
    return current + 1;
}
```

</details>

### [`folder_queue_count`](../src/audio/folder_queue.c#L140)

The queue size includes the selected song. Stop leaves the list in memory, so the UI can return to it.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_count(void) {
    /* This count stays unchanged while the user browses another folder. */
    return length;
}
```

</details>

## Related functions

The [demo selection and replay](003-now-playing.md#startup-and-input) reuse
the same queue. The [folder test](003-playback-tests.md#folder-playback)
also exercises switching lists, a malformed tag and a short file.
