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

## Browse tab

Browse opens directly when there is no demo. [The worker](005-file-worker.md#scan_folder)
tries the Memory Stick's `MUSIC/`, then `PSP/MUSIC/`, then `MUSIC/` beside
the app. An empty directory counts as a successful open. Show one root
at a time. Circle goes up one level inside an album and stays at
the music root. If a child cannot open, stay there and let Circle go back.

The highlighted tab sits above the folder name and current row number.
The list fits eight rows. Folder symbols and arrows mean Cross opens a
directory. Numbers beside files indicate playback order. A folder with
one directory and two songs has three rows. Highlighting the first song
shows **2/3** above the list and **01** beside the song.

Selecting a song keeps Browse visible. Press L or R to see Now Playing,
then either shoulder to return to the same list and highlight. Stop keeps
the choice available for replay. SELECT exits. START stays free for the context menu.
Library and Settings remain future tabs.

### Browse checks

**Hands-on feedback.** The user played songs on the PSP and
reported missing artists and covers on two Eve albums. They also hit
START accidentally while navigating. The follow-up build moves Exit to
SELECT. The user confirmed SELECT exits on their PSP. A separate
check confirmed UTF-16 artist fields on both first
tracks and two 1200 × 1200 JPEG covers, one of them progressive.
After the tag reader change the user confirmed metadata appeared. They
also reported that Japanese YOASOBI titles still displayed incorrectly.
See the [Japanese text proposal](theme-design.md#japanese-song-titles).

On the first hardware test, automated navigation reached four folders
and 14 songs in the first album. The user encountered the legacy Home
screen and exited while trying to reach Browse. That build did not pass
personal review. The replacement opens Browse directly. See the
[launch checks](003-playback-tests.md#folder-playback).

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

### [`file_browser_open`](../src/screens/file_browser_screen.c#L73)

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

### [`file_browser_accept`](../src/screens/file_browser_screen.c#L93)

Suppose the worker found Jazz under `ms0:/PSP/MUSIC`. Copy its actual
parent path here. Otherwise the next press on Jazz would ask for
`ms0:/MUSIC/Jazz`, which may never have existed.

<details>
<summary>Read the full function</summary>

```c
void file_browser_accept(const MusicFolder *result) {
    /* The worker may have found the albums under a different root.
     * Circle and later requests must use that same path. */
    listing = result;
    strcpy(folder, listing->path);
    notice = listing->notice;
}
```

</details>

### [`file_browser_ready`](../src/screens/file_browser_screen.c#L110)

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

### [`file_browser_resume`](../src/screens/file_browser_screen.c#L61)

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

### [`file_browser_screen_update`](../src/screens/file_browser_screen.c#L132)

Try Circle at `ms0:/PSP/MUSIC`. The last slash has a parent called PSP,
but this is the top of Browse. The explicit check keeps the list in place before
the path can be shortened to `ms0:/PSP`.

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
        /* Both Memory Stick roots contain slashes. At either root or
         * the local MUSIC directory, keep the current list and any scan
         * in flight. Otherwise we could leave the user on a blank screen. */
        if (!slash || !strcmp(folder, MUSIC_ROOT) || !strcmp(folder, PSP_MUSIC_ROOT)) {
            return 0;
        }
        /* Cut off only the album name. For MUSIC/Jazz, replacing the slash
         * with zero leaves MUSIC. Stop here so a simultaneous Cross cannot
         * open another folder before the parent list arrives. */
        *slash = 0;
        file_browser_open();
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

### [`file_browser_screen_render`](../src/screens/file_browser_screen.c#L220)

When first is 5, list row 5 should sit in the top slot, row 6 in the second
and so on. Subtracting first gives the slot number starting at zero.
Multiply by the 20-pixel row height and add 51 for the tabs and heading.
Row 5 starts at LCD line 51. Row 6 starts at 71. The top counter follows
the highlight, while the number next to each song excludes folders.

Use the queue's name for the bottom line. The highlighted filename may
belong to a completely different album.

The key shapes in the footer come from the [first sheet](theme-design.md#classic-icons).
Up and Down appear beside the row count when there is a choice. The shoulder
keys appear only when Now Playing can open. Square changes from Pause to
Resume when the song is paused.

<details>
<summary>Read the full function</summary>

```c
void file_browser_screen_render(void) {
    /* Follow the y coordinates from the tabs to the bottom hints.
     * The list occupies the same space even when only one row is live.
     *
     *     0 ┌───────────────────────┬───────────────────────┐
     *       │      Browse           │  Now Playing    L  R  │
     *    27 ├───────────────────────┴───────────────────────┤
     *       │  Folder                         Up Down  6/12 │
     *    51 ├───────────────────────────────────────────────┤
     *       │  slot 0 = entries[first]                      │
     *    71 │  slot 1                 each row is 20 high   │
     *       │   ...                                         │
     *   191 │  slot 7 ends at y = 210                       │
     *   213 ├───────────────────────────────────────────────┤
     *   226 │  Current song                           00:47 │
     *   255 │  Open    Up    Pause    Stop    Skip    Exit  │
     *   271 └───────────────────────────────────────────────┘
     *
     * The counter follows the highlighted row. The bottom song comes
     * from the playing list even when the two lists are different. */
    /* line is a temporary string. The drawing code reads it immediately
     * and saves the letters' positions. We can therefore reuse the same
     * 66 bytes for the next row. */
    char line[66];
    /* If the worker could not start, render an empty list and the notice. */
    int count = listing ? listing->count : 0;
    int truncated = listing && listing->truncated;
    framebuffer_clear(WHITE);
    /* A blue underline marks the visible tab. The shoulder shortcut is
     * available only after a song has been selected, even after Stop. */
    framebuffer_fill_rect(0, 0, 480, 27, 0xffeeeae7);
    framebuffer_fill_rect(0, 0, 240, 27, WHITE);
    framebuffer_fill_rect(0, 25, 240, 2, BLUE);
    framebuffer_text(99, 9, "Browse", BLUE);
    framebuffer_text(321, 9, "Now Playing", app_state.queue.count ? INK : MUTED);
    /* Hide the shortcut when a shoulder press would do nothing. */
    if (app_state.queue.count) {
        framebuffer_icon(ICON_L, 431, 13);
        framebuffer_icon(ICON_R, 460, 13);
    }

    /* Show the last folder name even on a deeply nested path. A local
     * MUSIC has no slash. Keep the full path intact for playback. */
    const char *slash = strrchr(folder, '/');
    /* Keep the last 118 pixels for the two direction keys and counter. */
    snprintf(line, sizeof(line), "%.49s", slash ? slash + 1 : folder);
    framebuffer_text(12, 35, line, INK);
    /* Up and Down only have a job when there is another row to reach. */
    if (count > 1) {
        framebuffer_icon(ICON_UP, 371, 39);
        framebuffer_icon(ICON_DOWN, 390, 39);
    }
    /* The listener counts from one. An empty list has no first item.
     * Leave room for 128/128+ when more entries exist than we can keep. */
    snprintf(line, sizeof(line), "%d/%d%s", count ? selected + 1 : 0, count, truncated ? "+" : "");
    framebuffer_text(468 - 7 * (int)strlen(line), 35, line, MUTED);
    /* An empty list has no cursor. Fill its space with instructions. */
    if (!count) {
        framebuffer_text(24, 101, "No MP3s found", INK);
        framebuffer_text(24, 121, "Add MP3s to MUSIC or PSP/MUSIC, then restart.", MUTED);
    }
    /* Start at first. Stop when we either run out of entries or have
     * drawn eight rows. On each turn subtract first to turn a list index
     * into a screen position. */
    for (int i = first; i < count && i < first + ROWS; i++) {
        int y = LIST_TOP + (i - first) * ROW_HEIGHT;
        const MusicEntry *entry = &listing->entries[i];
        /* Reverse the text and folder symbol against the blue highlight. */
        if (selected == i) framebuffer_fill_rect(0, y, 480, ROW_HEIGHT, BLUE);
        if (entry->folder) {
            /* A raised tab and a body form a folder with two GPU fills.
             * The arrow at the right signals another level to open. */
            unsigned int color = selected == i ? WHITE : BLUE;
            framebuffer_fill_rect(13, y + 5, 7, 2, color);
            framebuffer_fill_rect(13, y + 7, 15, 8, color);
            framebuffer_text(460, y + 6, ">", color);
        } else {
            /* Skip the folder rows when numbering songs. For example,
             * after two folders, row index 2 is song 1 in the queue. */
            snprintf(line, sizeof(line), "%02d", i - listing->directories + 1);
            framebuffer_text(12, y + 6, line, selected == i ? WHITE : MUTED);
        }
        /* Leave a gap before the arrow. Only the label is shortened. */
        snprintf(line, sizeof(line), "%.58s", entry->name);
        framebuffer_text(40, y + 6, line, selected == i ? WHITE : INK);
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
    /* The six groups share one center line at y = 255. The D-pad pair
     * and the wider SELECT key need more room than the round buttons.
     * Keep the first icon here different from Now Playing, where Cross
     * controls the current song instead of opening a row. */
    framebuffer_icon(ICON_CROSS, 21, 255);
    framebuffer_icon(ICON_CIRCLE, 92, 255);
    framebuffer_icon(ICON_SQUARE, 152, 255);
    framebuffer_icon(ICON_TRIANGLE, 233, 255);
    framebuffer_icon(ICON_LEFT, 306, 255);
    framebuffer_icon(ICON_RIGHT, 326, 255);
    framebuffer_icon(ICON_SELECT, 422, 255);
    framebuffer_text(36, 251, "Open", MUTED);
    framebuffer_text(107, 251, "Up", MUTED);
    framebuffer_text(167, 251, status == PLAYBACK_PAUSED ? "Resume" : "Pause", MUTED);
    framebuffer_text(248, 251, "Stop", MUTED);
    framebuffer_text(341, 251, "Skip", MUTED);
    framebuffer_text(442, 251, "Exit", MUTED);
}
```

</details>

### [`folder_queue_scan_target`](../src/audio/folder_queue.c#L56)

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

### [`folder_queue_start`](../src/audio/folder_queue.c#L166)

In a list with two folders and five songs, tapping row 4 selects song 3 of
5. We keep the address of the entire list. Copying just the chosen name
would leave us without the other four songs when it is time to skip.

Open Piano again after browsing Jazz. The two lists may now both contain
Piano, so their addresses cannot tell us whether the album changed.
`strcmp` returns zero for two equal paths. That makes a second visit
to Piano a same-folder choice. When you choose Jazz instead, the queue
releases the old picture before the reader can replace its pixels.
Choosing an invalid row leaves the old selection intact.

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

    /* Reopening Piano can put the same folder in the other list. Compare
     * paths before replacing order. The first selection has no previous
     * list, so && skips the comparison and we start a new folder. */
    enum track_change change = order && strcmp(order->path, folder->path) == 0
        ? SAME_FOLDER : NEW_FOLDER;

    /* Save the list by address. The expression (QueueSelection){...}
     * builds both display numbers together. Removing the folder rows
     * gives the number of songs. Add one to the position because the
     * listener starts counting at one. */
    order = folder;
    app_state.queue = (QueueSelection){
        .position = selected - folder->directories + 1,
        .count = folder->count - folder->directories
    };
    play_track(change);
    /* The request was queued. Sound starts asynchronously, so this value
     * only confirms the selection. */
    return 1;
}
```

</details>

### [`play_track`](../src/audio/folder_queue.c#L100)

Suppose rows 0 and 1 are folders. Song 1 is row 2 and song 3 is row 4. We
add the two folders and subtract one because the display counts songs from
one. Now we can join that row's name to the saved directory.

Try Right from song 2 to song 3. The queue number changes immediately.
The title, artist, album, duration and picture stay together until
[main](003-now-playing.md#main) accepts the new record. On a slow read
the previous labels may briefly remain beside the new track number.
The player can still respond to the next button. The picture uses the
same 128 KiB of RAM throughout.

| Action | What appears while the MP3 opens |
| --- | --- |
| Replay | The existing details. No extra read is needed. |
| Skip or select within the folder | The last complete labels and cover, then the new set in one frame. |
| Select a different folder | Its filename and folder immediately, so the old picture can be replaced safely. |
| File request rejected | The new filename. Otherwise the previous title would stay forever. |

A song with no artist still shows “Unknown artist” once the reader has
checked its tags. [The regression test](functions/app-state-test.md#main)
inspects the moment before that reply.

<details>
<summary>Read the full function</summary>

```c
static void play_track(enum track_change change) {
    /* With two folders before the music, selecting the second song
     * gives index = 2 + 2 - 1 = 3. Both workers need the same name.
     *
     *   row in order      0        1        2        3        4
     *                   [Live]  [Bonus]  [A.mp3]  [B.mp3]  [C.mp3]
     *   song number                         1        2        3
     *                                                ↓
     *                                      folder/B.mp3
     *                                    ↙              ↘
     *                          audio request           file request
     *                          play samples            read tags and art
     *
     * On replay we only take the left path. Browsing another folder
     * can change the highlighted row without changing this list. */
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

    /* Replay needs no second read. An outstanding reply for this same
     * selection can still arrive after Stop and Cross. */
    if (change == REPLAY_TRACK) return;

    /* This call only saves the path. Main will hand it to the worker
     * later in file_worker_poll(), after we have decided what to show. */
    int queued = file_worker_track(path);
    /* Release the picture before a different folder can reuse its pixels.
     * A rejected request also needs the filename now because no reply can
     * replace the old title. Otherwise keep the whole record together. */
    if (change == NEW_FOLDER || !queued) {
        track_info_defaults(&app_state.track, order->path, path);
    }
}
```

</details>

### [`folder_queue_skip`](../src/audio/folder_queue.c#L209)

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

    /* A valid neighbor always shares this folder. Start the new song
     * without moving the browser cursor or clearing the display labels. */
    app_state.queue.position = next;
    play_track(SAME_FOLDER);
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
