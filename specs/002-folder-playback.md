# 002 · Listen to a folder

Choose an MP3 and keep listening in the [displayed order](first-release.md#playback-order).
During playback, tap left or right to play a neighboring
track. At either boundary the button does nothing. Selecting or skipping
starts playback even if the previous track was paused.

The browser and queue can share one sorted folder. Playback keeps
that folder intact while the worker scans a different one. Only natural
completion advances automatically. Stop preserves the selection for replay.

Check in PPSSPP that a short recording advances into a known tone, that the
cursor stays put, and that leaving the folder preserves the playing list.
Verify skip, stop at the end, switching lists, error recovery and pause.
Use a later increment for seeking and persistent resume.

## Function review

Suppose you choose a song from Piano, then open Jazz while it plays.
Pressing Right should still take you to the next song in Piano. The
player keeps [two lists](../src/files/music_folder.h). It leaves the
Piano list alone and lets the [file worker](005-file-worker.md) put
Jazz into the other list. Only choosing a song in Jazz changes which
list Next will use.

The [shared state](functions/startup.md#shared-application-state) holds
the song number and the total. The blue highlight in Files has its own
row number. You can move one without changing the other.

### [`file_browser_open`](../src/screens/file_browser_screen.c#L66)

Forget the old rows before the background thread can reuse their memory. Set
both the highlight and the top of the window to row zero. If we cannot even
request a scan, save a message so there is still something to draw.

<details>
<summary>Read the full function</summary>

```c
void file_browser_open(void) {
    /* While the scan is running both listing and notice are NULL. The
     * question mark below chooses what to show if the request itself
     * failed. A saved error message allows file_browser_ready() to return
     * true right away. */
    listing = NULL;
    selected = first = 0;
    notice = file_worker_scan(folder_queue_scan_target(), folder)
        ? NULL : "Cannot open this folder.";
}
```

</details>

### [`file_browser_accept`](../src/screens/file_browser_screen.c#L86)

The first request might have asked for ms0:/MUSIC and succeeded only in
MUSIC beside the app. Copy the path that really worked. Otherwise pressing
Cross on a file could look for it in the wrong directory.

<details>
<summary>Read the full function</summary>

```c
void file_browser_accept(const MusicFolder *result) {
    /* The worker may have selected the app-relative MUSIC fallback.
     * Circle and later requests must use that same path. */
    listing = result;
    strcpy(folder, listing->path);
    notice = listing->notice;
}
```

</details>

### [`file_browser_ready`](../src/screens/file_browser_screen.c#L103)

An empty directory has a real list with a count of zero. A scan still
running has no list at all. We also want to show a message if the scan could
not start. That explains why either a list or a notice is enough.

<details>
<summary>Read the full function</summary>

```c
int file_browser_ready(void) {
    /* Either a completed list or a message is enough. The double vertical
     * bar means "or". With neither one ready, the previous picture stays
     * on the LCD. */
    return listing != NULL || notice != NULL;
}
```

</details>

### [`file_browser_resume`](../src/screens/file_browser_screen.c#L54)

Normally the previous rows are still here, so doing nothing also preserves
the highlight. Starting directly on the demo is different. There may never
have been a list. Ask for one in that case and refresh an empty list in case
files were added.

<details>
<summary>Read the full function</summary>

```c
void file_browser_resume(void) {
    /* The demo can enter Now Playing before the first directory scan. */
    if (!listing || !listing->count) file_browser_open();
}
```

</details>

### [`file_browser_screen_update`](../src/screens/file_browser_screen.c#L125)

Read this in the order a press takes effect. Circle works even while we are
waiting for rows. With a list, Up and Down move the highlight first. If it
would leave the window, move the window just enough to keep it visible.
Cross then acts on the resulting row.

Choosing a song leaves Files open. The bottom line changes to show what is
playing. With a song selected, the [input reader](functions/controls.md#controls_read)
turns either shoulder button into a request for Now Playing. Main handles
that request before the browser can move its cursor.

<details>
<summary>Read the full function</summary>

```c
int file_browser_screen_update(unsigned int actions) {
    /* Handle Circle before looking at the rows. Even a slow or empty
     * folder has a path we can use to find its parent. */
    if (actions & ACTION_BACK) {
        char *slash = strrchr(folder, '/');
        /* The Memory Stick music root and a local path with no parent both
         * lead back to Home. Do not navigate above either root. */
        if (!slash || !strcmp(folder, "ms0:/MUSIC")) {
            /* A reply from this scan could arrive after Home opens.
             * Cancel it so it cannot later replace the list for a
             * different visit. */
            file_worker_cancel_scan();
            app_state.active_screen = HOME;
        } else {
            /* Replacing the last slash with a zero shortens the path in
             * place to its parent. Rebuild the rows for that parent. */
            *slash = 0;
            file_browser_open();
        }
        /* Return after going back. Otherwise a Cross pressed at the same
         * time could immediately open the highlighted folder again. */
        return 1;
    }
    /* A missing or empty list has no row zero to select. For a real list
     * keep the old selection in previous so we can tell main if the blue
     * highlight moved. */
    if (!listing || !listing->count) return 0;
    int count = listing->count;
    int previous = selected;
    /* At row zero there is no row above. Only subtract one when we are
     * below the top. */
    if ((actions & ACTION_UP) && selected > 0) selected--;
    /* Moving down is valid only when the next row exists. count is one past
     * the final valid index. */
    if ((actions & ACTION_DOWN) && selected + 1 < count) selected++;
    /* Keep the cursor inside [first, first + ROWS). Scrolling down places
     * the selection in the last visible slot. */
    if (selected < first) first = selected;
    /* With first at 0, the eight visible rows are 0 through 7. Moving to
     * row 8 should make first equal to 1. The +1 is what keeps the newly
     * selected row inside the window. */
    if (selected >= first + ROWS) first = selected - ROWS + 1;
    /* Cross acts on the row after movement. Play a file and return before
     * the directory path logic can run. */
    if (actions & ACTION_CONFIRM) {
        const MusicEntry *entry = &listing->entries[selected];
        /* The folder field is zero for a song. The ! flips that to true,
         * so this branch starts music. Only directories reach the
         * path-building code below. */
        if (!entry->folder) {
            /* Give the queue the whole list and the selected row. Success
             * clears any old message. Failure displays the browser's
             * existing warning. */
            notice = folder_queue_start(listing, selected) ? NULL : "Path too long.";
            /* Stay in Files and request a redraw of the playback summary.
             * Return here so the code below cannot mistake the MP3 for a
             * folder. */
            return 1;
        }
        /* Try the longer folder name in a temporary array. The original
         * name still works if the child folder's name is too long. */
        char path[sizeof(folder)];
        /* snprintf needs one more byte than its return count for the final
         * zero. Keep the old path on overflow. */
        if (snprintf(path, sizeof(path), "%s/%s", folder, entry->name) >= (int)sizeof(path)) {
            /* If the warning is already on screen, the only reason to
             * draw again is that Up or Down moved the highlight. */
            if (notice && !strcmp(notice, "Path too long.")) return selected != previous;
            notice = "Path too long.";
        } else {
            /* Only a complete path replaces the current one. Opening it
             * also replaces the row that entry points to. */
            strcpy(folder, path);
            file_browser_open();
        }
        /* A new directory or a new warning replaces visible content. */
        return 1;
    }
    /* Moving the highlight also covers any corresponding scroll. */
    return selected != previous;
}
```

</details>

### [`file_browser_screen_render`](../src/screens/file_browser_screen.c#L218)

When first is 5, list row 5 should sit in the top slot, row 6 in the second
and so on. Subtracting first gives the slot number starting at zero.
Multiply by the 22-pixel row height and add the top margin to place each
line.

Use the queue's name for the bottom line. The highlighted filename may
belong to a completely different album.

<details>
<summary>Read the full function</summary>

```c
void file_browser_screen_render(void) {
    /* line is a temporary string. The drawing code reads it immediately
     * and saves the letters' positions. We can therefore reuse the same
     * 66 bytes for the next row. */
    char line[66];
    /* If the worker could not start, render an empty list and the notice. */
    int count = listing ? listing->count : 0;
    int truncated = listing && listing->truncated;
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
    /* Start at first. Stop when we either run out of entries or have
     * drawn eight rows. On each turn subtract first to turn a list index
     * into a screen position. */
    for (int i = first; i < count && i < first + ROWS; i++) {
        int y = 33 + (i - first) * 22;
        /* Only the selected row gets a blue background and white text. The
         * prefix distinguishes folders from playable rows. */
        if (selected == i) framebuffer_fill_rect(0, y, 480, 22, BLUE);
        snprintf(line, sizeof(line), "%s  %.58s", listing->entries[i].folder ? "DIR" : "MP3", listing->entries[i].name);
        framebuffer_text(12, y + 7, line, selected == i ? WHITE : INK);
    }

    /* The playback states are numbered from zero. Use that number to pick
     * the matching word in labels. Changing the order of the enum would
     * also require changing this list. */
    PlaybackState status = app_state.playback;
    const char *labels[] = {"Ready", "Opening", "Playing", "Paused", "Finished", "Cannot play"};
    unsigned int elapsed = app_state.elapsed;
    framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    /* Idle shows just its label. An active or completed attempt also shows
     * the saved queue position and filename, independent of the cursor. */
    if (status == PLAYBACK_IDLE) {
        snprintf(line, sizeof(line), "%s", labels[status]);
    } else {
        /* Once playback has a state to report, use the queue's saved filename.
         * The highlighted row may belong to another folder entirely. */
        snprintf(line, sizeof(line), "%s  %d/%d  %.32s", labels[status],
                 app_state.queue.position, app_state.queue.count, mp3_name());
    }
    /* A directory notice temporarily replaces the playback summary. */
    framebuffer_text(12, 226, notice ? notice : line, INK);
    /* An error or Ready has no useful time to show. Otherwise 94 divided
     * by 60 gives 1 minute and 94 % 60 gives 34 seconds. The 02 in %02u
     * puts a zero before a single digit, giving 01:34. */
    if (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR) {
        snprintf(line, sizeof(line), "%02u:%02u", elapsed / 60, elapsed % 60);
        framebuffer_text(416, 226, line, BLUE);
    }
    framebuffer_text(12, 250, "X Open/play   <> Skip   Square Pause   Triangle Stop   O Back", MUTED);
}
```

</details>

### [`folder_queue_scan_target`](../src/audio/folder_queue.c#L46)

The two arrays have different addresses even when their contents look
identical. If order points at the first, return the second. In every other
case, including startup when no song is selected, we can use the first.

<details>
<summary>Read the full function</summary>

```c
MusicFolder *folder_queue_scan_target(void) {
    /* The & gives the address of the first list. The question mark asks
     * whether the player is using that address. Choose the other one if
     * it is. */
    return order == &folders[0] ? &folders[1] : &folders[0];
}
```

</details>

### [`folder_queue_start`](../src/audio/folder_queue.c#L134)

In a list with two folders and five songs, tapping row 4 selects song 3 of
5. We keep the address of the entire list. Copying just the chosen name
would leave us without the other four songs when it is time to skip.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_start(const MusicFolder *folder, int selected) {
    /* Only our two lists live as long as the player. A temporary list
     * created inside another function could disappear on return. Refuse
     * to save any other address. */
    if (folder != &folders[0] && folder != &folders[1]) return 0;
    /* Reject malformed counts, directory rows and positions beyond the
     * last file before changing which list supplies the music. */
    if (folder->directories < 0 || folder->count > FOLDER_CAPACITY ||
        selected < folder->directories || selected >= folder->count) return 0;

    /* Save the list by address. The expression (QueueSelection){...}
     * builds both display numbers together. Removing the folder rows
     * gives the number of songs. Add one to the position because the
     * listener starts counting at one. */
    order = folder;
    app_state.queue = (QueueSelection){
        .position = selected - folder->directories + 1,
        .count = folder->count - folder->directories
    };
    play_track(1);
    /* The request was queued. Sound starts asynchronously, so this value
     * only confirms the selection. */
    return 1;
}
```

</details>

### [`play_track`](../src/audio/folder_queue.c#L87)

Suppose rows 0 and 1 are folders. Song 1 is row 2 and song 3 is row 4. We
add the two folders and subtract one because the display counts songs from
one. Now we can join that row's name to the saved directory.

Changing songs starts a separate request for the labels and picture.
Replaying the same selection can keep the ones already on screen.

<details>
<summary>Read the full function</summary>

```c
static void play_track(int refresh_info) {
    /* Convert the song number to a row only here, when we need a
     * filename. The arrow reads the directories field in the list that
     * order points to. */
    int index = order->directories + app_state.queue.position - 1;
    char path[MP3_PATH_SIZE];
    /* The two %s parts insert the folder and filename on either side of a
     * slash. path disappears when this function returns, so both requests
     * must save their own copies. */
    snprintf(path, sizeof(path), "%s/%s", order->path, order->entries[index].name);
    mp3_play(path);

    /* The PSP graphics chip has finished drawing the old cover. Clear the
     * screen's address for that picture before another thread changes any
     * pixels. When refresh_info is zero the song is the same, so leave
     * its details in place. */
    if (refresh_info) {
        track_info_defaults(&app_state.track, order->path, path);
        file_worker_track(path);
    }
}
```

</details>

### [`folder_queue_skip`](../src/audio/folder_queue.c#L171)

Calculate the proposed song number before changing anything. At 8 of 8,
adding one gives 9. Rejecting 9 leaves the screen at 8 of 8 and lets
Finished stay visible. The browser can keep highlighting an unrelated row
throughout.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_skip(int direction) {
    /* Idle preserves the selection for replay. Only a single signed step
     * during non-idle playback may move it. */
    if (mp3_state() == PLAYBACK_IDLE || (direction != -1 && direction != 1)) return 0;
    /* Calculate next locally. Assigning it straight to app_state would
     * let an invalid move put 0 or count + 1 on screen. */
    int next = app_state.queue.position + direction;
    /* Track numbers run from one through count inclusive. No wrapping
     * occurs at either boundary. */
    if (next < 1 || next > app_state.queue.count) return 0;

    /* Commit only a valid neighbor. A successful skip starts playback
     * and updates the displayed track, leaving the browser cursor alone. */
    app_state.queue.position = next;
    play_track(1);
    /* Main can redraw the new position now, even if its tags are still
     * loading. */
    return 1;
}
```

</details>

## Related functions

The [demo selection and replay](003-now-playing.md#startup-and-input) reuse
the same queue. The [folder test](003-playback-tests.md#folder-playback)
also exercises switching lists, a malformed tag and a short file.
