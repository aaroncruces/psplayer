# 002 · Listen to a folder

Choose an MP3, WAV or FLAC and keep listening in the [displayed order](first-release.md#playback-order).
In Now Playing, Left and Right choose a neighboring track in the current
queue. Playing continues on the new song. Ready and Pause stay silent
until ×. Choosing a playable song directly in Browse still starts playback.
A [marked unsupported row](format-battery.md) stays visible and keeps its
number. Pressing × there leaves the music alone.

## Choose a song before pressing Play

Suppose you paused song 7 at 00:35. Right moves to song 8 and shows
Ready at 00:00. The old decoder closes. Left now selects 7 again without
playing it. Cross starts 7 from the beginning. If 7 was the last song,
Right would have left the pause at 00:35 intact.

```mermaid
flowchart TD
    tap[Left or Right] --> room{Neighbor without an Unsupported label?}
    room -->|No| keep[Keep the song and its position]
    room -->|Yes| state{Current state}
    state -->|Paused| close[Stop the previous decoder]
    close --> labels[Read title and cover only]
    state -->|Ready| labels
    labels --> wait[Ready at 00:00 until Play]
    state -->|Playing| next[Play the new song and read its details]
```

The [queue](#folder_queue_skip) checks the boundary before stopping
anything. [Reading details](#request_details) copies the chosen path so
the file worker can finish after the tap. An accepted Play can reuse that
request. A failed metadata request falls back to the new filename.
[Now Playing](003-now-playing.md#now_playing_update) remembers a valid
silent step as an explicit selection. The file is written on normal exit.
This keeps the filename and the selected row of a saved mix together.
A playing skip still waits for successful playback before updating the
bookmark.

The browser and queue can share one sorted folder. Playback keeps
that folder intact while the worker scans a different one. Only natural
completion advances automatically. Stop preserves the selection for replay.

Check in PPSSPP that a short recording advances into a known tone, that the
cursor stays put, and that leaving the folder preserves the playing list.
Verify skip, stop at the end, switching lists, error recovery and pause.
See [silent restart](003-now-playing.md#return-to-the-last-song) for exit bookmarks.

### Silent selection checks

- **Host** — [The queue test](functions/app-state-test.md#main) checked
  a paused boundary, then two silent steps across album folders. The
  reader got both paths. Only Play made another audio request.
- **PPSSPP** — [The folder run](003-playback-tests.md#checkfolders) verified
  Ready on songs 3, 2 and 3 again with no additional output. Cross played
  the final song. After reopening the album, stopping song 2 and selecting
  song 1 silently, normal exit saved song 1. The Japanese playback run
  verified that audio blocks continued on the next song during playback.
- **PSPLink** — Before the change, both arrows left Ready on 7 of 10.
  The revised build selected 8 silently. One automated run still showed
  Loading when the pause command arrived. Its cause remains unknown.
  In a fresh muted run, Right during playback moved to 8. After pausing
  there at 00:06, Right selected 9 at 00:00 with Ready and Play visible.
  Normal exit saved the filename of track 9. After reopening, two
  Left selections with Play and Pause returned to 7 at 00:05.
- **Listener** — The owner confirmed the new behavior on the PSP-3000
  and liked the existing Circle shortcut from Now Playing to Browse.
  The shortcut keeps playback running and restores the Browse cursor.
- **Package** — Both players use the same queue code, dictionary prompts
  and themed buttons. No extra text, textures or modules are needed.
  This check covered the rebuilt package in the emulator and the USB
  player on hardware. Launching the updated EBOOT from the card and
  testing the physical power switch remain unverified.

## Browse tab

From Now Playing, press Circle to open Browse. [The worker](005-file-worker.md#scan_folder)
tries the Memory Stick's `MUSIC/`, then `PSP/MUSIC/`, then `MUSIC/` beside
the app. An empty directory counts as a successful open. Show one root
at a time. Left or Circle goes up one level inside an album and stays at
the music root. Both also work if a folder is empty or cannot be read.
Up and Down move the highlight. Right opens a folder. Right on a song
does nothing, including when that song is playing or paused.

Going back highlights the folder just left. Reopening it with Right
or Cross highlights the song or subfolder you left selected. The browser
keeps one path in RAM for this session. Backing out of a different branch
replaces it. A missing item falls back to the first available row.
Playback and the exit bookmark remain independent of the cursor. Show sorted names as soon as the directory
closes. [Reading rates](005-file-worker.md#read_badges) can take longer.
Keep the list usable and the selected row steady as the labels arrive.

The highlighted tab sits above the folder name and current row number.
The list fits eight rows. Folder symbols and arrows mean Right or Cross opens a
directory. Numbers beside files indicate playback order. The note marks a song.
A badge replaces the final .mp3, .flac or .wav extension, including mixed case. A folder with
one directory and two songs has three rows. Highlighting the first song
shows **2/3** above the list and **01** beside the song.

Selecting a song keeps Browse visible. Press Cross again to pause it and
once more to resume. Move down a row and the hint beside Cross changes
to Open. Square still controls the playing song wherever the cursor is. Press R twice to reach Now Playing,
then Circle to return to the same list and highlight. Stop keeps
the choice available for replay. SELECT exits. START stays free for the context menu.
[Playlist](playlist.md) shares the same song rows and controls. [Settings](functions/settings.md#return-to-now-playing) changes the idle delay.

```mermaid
flowchart TD
    right[Right in Browse] --> folder{Folder highlighted?}
    folder -->|Yes| scan
    folder -->|No| stay[Leave the song alone]
    key[Press Cross in Browse] --> dir{Folder?}
    dir -->|Yes| scan[Read that folder]
    dir -->|No| active{Playing or paused?}
    active -->|Yes| same{Same folder and filename?}
    same -->|Yes| toggle[Pause or resume the open stream]
    same -->|No| play[Start the chosen file]
    active -->|No| play
```

### Browse checks

**First PSP trial of the D-pad.** The listener reported that entering
albums felt slow. Going up was quick but always selected the first
folder. The revised emulator test adds `AAA` above `Album` while it is
open. Left highlights `Album` at row two and Right opens it again.

**PSP follow-up.** The listener reported faster opening and requested
that returning to the album should also restore the highlighted item.
They tried the revised path memory on their PSP-3000 and confirmed it
worked. This was a hands-on assessment of responsiveness. We did not
measure the time to open a folder on the device.

**Cursor regression in PPSSPP.** Stop song two, highlight song three
and leave the album. The picture on reentry matched the original
highlight on song three both before and after adding the earlier folder.
The audio test counted no extra decoder start.

**D-pad checks in PPSSPP.** The folder tests passed with music in
both `ms0:/MUSIC/` and `ms0:/PSP/MUSIC/`. Right opened the album and
left the highlighted song silent until Cross. After playback began,
Right on a song and Left to the parent folder kept the same track
playing. In Now Playing the arrows changed tracks in the original album.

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
personal review. The replacement at that time opened Browse directly.
The [four-tab player](003-now-playing.md#four-tab-navigation) opens Now Playing
and keeps Circle as the shortcut to Browse. See the
[launch checks](003-playback-tests.md#folder-playback).

## Function review

Suppose you choose a song from Piano, then open Jazz while it plays.
In Browse, Right on a Jazz track leaves Piano playing. Switch to Now Playing and Right advances within Piano. The
player keeps [up to three lists](../src/files/music_folder.h). It leaves the
Piano list alone and lets the [file worker](005-file-worker.md) put
Jazz into another slot. Playlist can use the third. Only choosing a song in Jazz changes which
list Next will use.

The [shared state](functions/startup.md#shared-application-state) holds
the song number and the total. The blue highlight in Files has its own
row number. You can move one without changing the other.

### [`file_browser_open`](../src/screens/file_browser_screen.c#L130)

Forget the old rows before the background thread can reuse their memory. Set
both the highlight and the top of the window to row zero. If we cannot even
request a scan, save a message so there is still something to draw.

<details>
<summary>Read the full function</summary>

```c
void file_browser_open(void) {
    /* While the scan is running listing is NULL and notice is FOLDER_OK. The
     * question mark below chooses what to show if the request itself
     * failed. A saved error code allows file_browser_ready() to return
     * true right away. */
    /* A new scan supersedes an unfinished request on the other tab.
     * If no songs arrived yet, return that tab to its highlighted album. */
    if (inside && !songs.listing) inside = 0;
    browser.listing = NULL;
    browser.selected = browser.first = 0;
    browser.notice = file_worker_scan(folder_queue_scan_target(songs.listing), folder, BROWSE_FOLDER)
        ? FOLDER_OK : FOLDER_OPEN_ERROR;
}
```

</details>

### [`remembered_row`](../src/screens/file_browser_screen.c#L154)

Start at `MUSIC/Jazz/Live` and highlight `Dawn.mp3`. Go up twice, then
open both folders again. One remembered path supplies all three answers.

| List on screen | Part of the path used to find the row |
| --- | --- |
| MUSIC | Jazz |
| MUSIC/Jazz | Live |
| MUSIC/Jazz/Live | Dawn.mp3 |

The slash after Jazz matters. JazzLive is another album. If Dawn.mp3
has been removed, the function returns -1 so the caller can use its
default row. The 1,280-byte path lasts in RAM only. No card writes are
needed when browsing.

<details>
<summary>Read the full function</summary>

```c
static int remembered_row(const MusicFolder *rows) {
    /* Count the bytes in the directory, excluding its final zero. */
    size_t prefix = strlen(rows->path);
    /* A slash must follow the entire directory name. The first test
     * rejects a shorter path, including the empty one at startup,
     * before the second test can look beyond its end. */
    if (strncmp(last_item, rows->path, prefix) || last_item[prefix] != '/') return -1;

    /* Skip the slash. strcspn counts bytes to the next slash or the
     * end of the string, so Jazz/Dawn.mp3 gives four bytes for Jazz. */
    const char *name = last_item + prefix + 1;
    size_t length = strcspn(name, "/");
    /* Try the current names in order. A new album may have pushed
     * Jazz down a row since the listener last saw the parent. */
    for (int i = 0; i < rows->count; ++i) {
        const char *candidate = rows->entries[i].name;
        /* Equal lengths rule out JazzLive. An exact match is enough
         * to restore the cursor without selecting anything for playback. */
        if (strlen(candidate) == length && !memcmp(candidate, name, length)) return i;
    }
    /* A removed item or an empty directory has no row to restore. */
    return -1;
}
```

</details>

### [`file_browser_accept`](../src/screens/file_browser_screen.c#L192)

The saved path can supply row zero, so testing for a positive number
would miss the first item. Use any nonnegative result. At launch the
path is empty and the caller's saved song row still wins.

Suppose the worker found Jazz under `ms0:/PSP/MUSIC`. Copy its actual
parent path here. Otherwise the next press on Jazz would ask for
`ms0:/MUSIC/Jazz`, which may never have existed.

<details>
<summary>Read the full function</summary>

```c
void file_browser_accept(const MusicFolder *result, int row) {
    /* A reply belongs to the tab that requested it, even after a shoulder
     * press. Ignore a list closed with Circle while the scan was running. */
    if (result->kind != BROWSE_FOLDER) {
        /* An earlier scan can finish after Back and a visit to Now
         * Playing. Only a tab still waiting needs those rows. */
        if (inside && !songs.listing) songs = (ListCursor){.listing = result, .notice = result->notice};
        return;
    }
    int match = remembered_row(result);
    /* Zero is a real match on the first row. Only -1 means no match. */
    if (match >= 0) row = match;
    /* Put a restored row back inside the eight visible slots. Row 9
     * needs rows 2 through 9. Empty lists keep both indices at zero. */
    browser.selected = row;
    browser.first = row < ROWS ? 0 : row - ROWS + 1;
    browser.listing = result;
    strcpy(folder, browser.listing->path);
    browser.notice = browser.listing->notice;
}
```

</details>

### [`file_browser_ready`](../src/screens/file_browser_screen.c#L222)

An empty directory has a real list with a count of zero. A scan still
running has no list at all. We also want to show a message if the scan could
not start. That explains why either a list or a notice is enough.

<details>
<summary>Read the full function</summary>

```c
int file_browser_ready(void) {
    /* Delay the idle timer until the listener can actually use this list. */
    if (app_state.active_screen == PLAYLIST)
        return collections_ready() && (!inside || songs.listing || songs.notice);
    /* Either a completed list or a message is enough. The double vertical
     * bar means "or". With neither one ready, the previous picture stays
     * on the LCD. */
    return browser.listing != NULL || browser.notice != FOLDER_OK;
}
```

</details>

### [`file_browser_resume`](../src/screens/file_browser_screen.c#L116)

Normally the previous rows are still here, so doing nothing also preserves
the highlight. Starting directly on the demo is different. There may never
have been a list. Ask for one in that case and refresh an empty list in case
files were added.

<details>
<summary>Read the full function</summary>

```c
void file_browser_resume(void) {
    /* The demo can enter Now Playing before the first directory scan. */
    if (!browser.listing || !browser.listing->count) file_browser_open();
}
```

</details>

### [`can_toggle_selected`](../src/screens/file_browser_screen.c#L266)

Pause a song and move down a row. The hint switches to Open because the row changed. Move back and Resume returns. A stopped song must open its decoder again.

<details>
<summary>Read the full function</summary>

```c
static int can_toggle_selected(const MusicFolder *listing, int selected, PlaybackState status) {
    /* A stopped song still has a name, but its decoder has closed.
     * Only compare the highlighted file when sound can pause or resume. */
    return (status == PLAYBACK_PLAYING || status == PLAYBACK_PAUSED) &&
           folder_queue_matches(listing, selected);
}
```

</details>

### [`file_browser_screen_update`](../src/screens/file_browser_screen.c#L421)

Up on the first song of Format Battery selects row 71. With eight
visible rows the new window starts at index 63. Down returns to the
first song. A queue with hidden directories wraps to its first song
instead of showing the directories.

Try Circle at `ms0:/PSP/MUSIC`. The last slash has a parent called PSP,
but this is the top of Browse. The explicit check keeps the list in place before
the path can be shortened to `ms0:/PSP`.

Read this in the order a press takes effect. Left or Circle works while we are
waiting for rows. With a list, Up and Down move the highlight first. If it
would leave the window, move the window just enough to keep it visible.
Right can enter that folder but cannot select music. Cross can do both.
For example, press Right on track 2 while track 1 plays. The cursor and
sound stay put. Press Cross to start track 2. The [same check](#can_toggle_selected)
chooses the hint and the action. A paused track keeps the audio worker
alive. A stopped track needs a new worker even on the very same row.

Choosing a song leaves Files open. The bottom line changes to show what is
playing. With or without a song, the [input reader](functions/controls.md#controls_read)
translates L and R into a one-tab move. Main handles
that request before the browser can move its cursor.

A repeated long path is the same error in both languages. Comparing
the error code avoids comparing translated sentences or asking the
file worker to open a shortened name.

<details>
<summary>Read the full function</summary>

```c
int file_browser_screen_update(unsigned int actions) {
    int playlist = app_state.active_screen == PLAYLIST;
    /* The top level chooses a list. Its rows can never start a song. */
    if (playlist && !inside) return update_collections(actions);
    ListCursor *view = playlist ? &songs : &browser;
    /* A private queue may have replaced the original album while
     * Browse was active. Rebind its shortcut before accepting input. */
    if (playlist && collection_row < 0 && songs.listing != folder_queue_current()) file_browser_sync_queue();
    /* Leave the mix without changing Browse or the playing queue. */
    if (playlist && (actions & ACTION_BACK)) {
        inside = 0;
        songs = (ListCursor){0};
        /* Playing the first song may have inserted two lines above
         * this album. Keep its highlight in the eight visible slots. */
        update_collections(0);
        return 1;
    }
    /* Handle Back before looking at the rows. Even a slow or empty
     * folder has a path we can use to find its parent. */
    if (actions & ACTION_BACK) {
        char *slash = strrchr(folder, '/');
        /* Both Memory Stick roots contain slashes. At either root or
         * the local MUSIC directory, keep the current list and any scan
         * in flight. Otherwise we could leave the user on a blank screen. */
        if (!slash || !strcmp(folder, MUSIC_ROOT) || !strcmp(folder, PSP_MUSIC_ROOT)) {
            return 0;
        }
        /* Save the highlighted name before the worker can reuse the
         * rows. Leave an existing match alone. Going up twice from
         * Jazz/Dawn.mp3 must not shorten that memory to just Jazz. */
        if (view->listing && view->listing->count) {
            /* A different selection replaces the last path. Both names
             * fit by construction, including the slash and final zero. */
            if (remembered_row(view->listing) != view->selected) {
                snprintf(last_item, sizeof(last_item), "%s/%s",
                         folder, view->listing->entries[view->selected].name);
            }
        } else {
            /* An empty or loading list has no selected name to append. */
            size_t length = strlen(folder);
            /* Keep a deeper match during rapid Back presses. Otherwise
             * remember this folder so its parent can highlight it. */
            if (strncmp(last_item, folder, length) || last_item[length] != '/')
                strcpy(last_item, folder);
        }
        /* Replacing the final slash with zero turns MUSIC/Jazz into
         * MUSIC. Return before a simultaneous Cross can act on old rows. */
        *slash = 0;
        file_browser_open();
        return 1;
    }
    /* A missing or empty list has no row zero to select. For a real list
     * keep the old selection in previous so we can tell main if the blue
     * highlight moved. */
    if (!view->listing || !view->listing->count) return 0;
    /* The menu copies the folder or song path now. An automatic track change can
     * then release a borrowed queue without changing what we save. */
    if (actions & ACTION_CONTEXT) {
        /* A shortcut can borrow the very same rows as a saved mix.
         * Choose by the open screen, never by guessing from a filename. */
        int source = playlist && collection_row < collections.mixes ? collection_row : -2;
        return playlist_menu_song(view->listing, view->selected, source);
    }
    int count = view->listing->count;
    int previous = view->selected;
    /* Browse shows directories. A Playlist opened from its queue begins
     * at the first song and must never navigate into a directory. */
    int top = playlist ? view->listing->directories : 0;
    /* Up at song 1 jumps to the last song without starting it. Wrapping
     * down skips hidden folders in a queue borrowed from Browse. */
    view->selected = controls_list_row(actions, view->selected, top, count);
    /* Keep the cursor inside [first, first + ROWS). Scrolling down places
     * the selection in the last visible slot. */
    if (view->selected < view->first) view->first = view->selected;
    /* With first at 0, the eight visible rows are 0 through 7. Moving to
     * row 8 should make first equal to 1. The +1 is what keeps the newly
     * selected row inside the window. */
    if (view->selected >= view->first + ROWS) view->first = view->selected - ROWS + 1;
    /* Right and Cross share the path checks and scan for a folder. */
    if (actions & (ACTION_CONFIRM | ACTION_OPEN_FOLDER)) {
        const MusicEntry *entry = &view->listing->entries[view->selected];
        /* The folder field is zero for a song. The ! flips that to true,
         * so this branch handles music. Only directories reach the
         * path-building code below. */
        if (!entry->folder) {
            /* Right alone must never start, pause or replace a song. If a
             * diagonal press also moved the highlight, redraw just for that. */
            if (!(actions & ACTION_CONFIRM)) return view->selected != previous;
            /* Keep the current music and cursor intact. In particular
             * do not replace the queue before discovering there is
             * nothing to play. START above can still show this file. */
            if (entry->format == AUDIO_UNSUPPORTED) return 0;
            /* A second Cross on the same file should leave its decoder
             * and playback position intact. Stopped, finished and failed
             * selections must still be able to start normally below. */
            if (can_toggle_selected(view->listing, view->selected, mp3_state())) {
                mp3_toggle_pause();
                view->notice = FOLDER_OK;
                /* Redraw the status and key legend without reloading tags. */
                return 1;
            }
            /* Give the queue the whole list and the selected row. Success
             * clears any old message. Failure displays the browser's
             * existing warning. */
            view->notice = folder_queue_start(view->listing, view->selected) ? FOLDER_OK : FOLDER_LONG_PATH;
            /* A new selection from Browse gives the shortcut first
             * focus. Leave a separately opened Playlist album alone. */
            if (!playlist && !inside && view->notice == FOLDER_OK) {
                collection_row = -1;
                collection_first = 0;
            }
            /* Stay in Files and request a redraw of the playback summary.
             * Return here so the code below cannot mistake the song for a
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
            if (view->notice == FOLDER_LONG_PATH) return view->selected != previous;
            view->notice = FOLDER_LONG_PATH;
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
    return view->selected != previous;
}
```

</details>

### [`file_browser_screen_render`](../src/screens/file_browser_screen.c#L705)

A mono Opus filename can use 47 columns of seven pixels each.
At x = 60 this leaves the first free column at 389. The chip begins
at 390. A stereo song or a mono WAV keeps 49 characters. The stored
name stays intact when the visible part becomes shorter.

When first is 5, list row 5 should sit in the top slot, row 6 in the second
and so on. Subtracting first gives the slot number starting at zero.
Multiply by the 20-pixel row height and add 51 for the tabs and heading.
Row 5 starts at LCD line 51. Row 6 starts at 71. The top counter follows
the highlight, while the number next to each song excludes folders.

Try selecting `Live.2026.MP3`. The note and badge both switch to their
selected drawings. The title reads `Live.2026`. The last dot marks the
extension and earlier dots remain. Limit the displayed stem to 49 bytes
so the [badge group](003-now-playing.md#song_badges) can begin at x = 412. A folder called `Album.mp3` keeps its
name, folder icon and arrow. See the [song artwork](theme-design.md#song-rows-in-browse).

Use the queue's name for the bottom line. The highlighted filename may
belong to a completely different album.

Move from the first folder to the second. Browse chooses a [normal
row](theme-design.md#backgrounds-by-tab-and-region) at y = 51 and
a selected row at y = 71. The old folder switches to `folder.png`
while the second uses `folder_selected.png`. These are [separate
drawings](theme-design.md#selectable-icons). The > character and name
use the row text colors. If the background file is short, Browse draws
a white screen with a blue highlight. The folder sheet still works.

The key shapes in the footer come from the [first sheet](theme-design.md#classic-icons).
Up and Down appear beside the row count when there is a choice. The shoulder
keys appear on all four tabs. Square changes from Pause to
Resume when the song is paused.

When Up becomes Subir, the Square group moves six pixels right.
The same action takes its shorter label Seguir in this tight footer.
Folder errors use the current dictionary even after a tab change.

<details>
<summary>Read the full function</summary>

```c
void file_browser_screen_render(void) {
    /* Follow the y coordinates from the tabs to the bottom hints.
     * The list occupies the same space even when only one row is live.
     *
     *     0 ┌───────────────────────┬───────────────────────┐
     *       │ L  Now Playing  Playlist  Browse  Settings  R │
     *    27 ├───────────────────────┴───────────────────────┤
     *       │  Folder                         Up Down  6/12 │
     *    51 ├───────────────────────────────────────────────┤
     *       │  slot 0 = entries[first]                      │
     *    71 │  slot 1                 each row is 20 high   │
     *       │   ...                                         │
     *   191 │  slot 7 ends at y = 210                       │
     *   213 ├───────────────────────────────────────────────┤
     *   226 │  Current song                     Art   00:47 │
     *   255 │  Open    Up    Pause    Stop   Folders  Menu  │
     *   271 └───────────────────────────────────────────────┘
     *
     * The counter follows the highlighted row. The bottom song comes
     * from the playing list even when the two lists are different. */
    /* line is a temporary string. The drawing code reads it immediately
     * and saves the letters' positions. We can therefore reuse the same
     * storage for the next row. Allow three bytes per visible step. */
    char line[3 * 58 + 1];
    /* Use the same geometry and footer in both tabs. A root has no
     * MusicFolder. Never read its counters while the worker sorts them. */
    int playlist = app_state.active_screen == PLAYLIST;
    /* A new song chosen in Browse can have replaced the shortcut’s
     * old rows. Refresh before drawing, even before the first key. */
    if (playlist && songs.listing != folder_queue_current()) file_browser_sync_queue();
    int root = playlist && !inside;
    const ListCursor *view = playlist ? &songs : &browser;
    const MusicFolder *listing = view->listing;
    FolderNotice notice = view->notice;
    int ready = file_browser_ready();
    /* Keep published names untouched. A shortcut adds one selectable
     * item. A Browse queue can include folders before the first song,
     * so keep absolute row numbers for drawing but omit folders in 2/8. */
    CollectionLayout map = root && ready ? collection_layout() : (CollectionLayout){0};
    int extra = map.queue != NULL;
    int skip = playlist && listing ? listing->directories : 0;
    int count = root && ready ? collections.count + extra : listing ? listing->count - skip : 0;
    int truncated = root && ready ? collections.truncated : listing && listing->truncated;
    /* Before any press, -1 means start at the top even with no queue. */
    int item = !extra && collection_row < 0 ? 0 : collection_row;
    int selected = root ? item + extra : view->selected;
    int first = root ? collection_first : view->first;
    int highlight = root && count ? collection_line(map, item) : selected;
    int lines = root ? map.lines : count + skip;
    /* The three fixed regions and eight row pictures cover all 272
     * lines. When the page is missing, start with a white screen and
     * rebuild the tabs and footer. Both paths erase the previous list.
     *
     *    [0,27) tabs   [27,51) folder    [51,211) rows   [211,272) footer
     *                                      8 × 20          2 + 59
     */
    int themed = tab_bar_render();
    /* All the regions share one page, so one successful draw tells
     * us the other backgrounds are available as well. */
    if (themed) {
        framebuffer_background(BACKGROUND_BROWSE_FOLDER, 0, 27);
        framebuffer_background(BACKGROUND_BROWSE_FOOTER, 0, 211);
        /* Paint even vacant rows so a shorter album cannot leave stale
         * names. Each pass advances one slot, stopping after slot seven. */
        for (int slot = 0; slot < ROWS; ++slot) {
            /* With no entries there is no selection, even in slot zero. */
            int active = count && first + slot == highlight;
            ThemeBackground row = active ? BACKGROUND_BROWSE_SELECTION : BACKGROUND_BROWSE_NORMAL;
            framebuffer_background(row, 0, LIST_TOP + slot * ROW_HEIGHT);
        }
    } else {
        /* The common bar already cleared the screen and drew both
         * tabs. Paint only the gray area behind our playback summary. */
        framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    }

    /* Show the last folder name even on a deeply nested path. A local
     * MUSIC has no slash. Keep the full path intact for playback. */
    /* Use the mix name or album directory without disturbing Browse. */
    const char *title = !playlist ? folder : root ? ui.music :
                        listing ? listing->path : collections_path(collection_row);
    const char *slash = strrchr(title, '/');
    const char *base = slash ? slash + 1 : title;
    /* A translated header already uses SDK accents. Only real names
     * need decoding from the filesystem's character set. */
    if (root) framebuffer_text(12, 35, title, INK);
    /* A folder name must end before the Up and Down buttons. */
    else {
        music_filename(line, sizeof(line), base, strlen(base));
        framebuffer_music(12, 35, line, 49, INK, 0);
    }
    /* Up and Down only have a job when there is another row to reach. */
    if (count > 1) {
        framebuffer_button(NAV_UP, 371, 39);
        framebuffer_button(NAV_DOWN, 390, 39);
    }
    /* The listener counts from one. An empty list has no first item.
     * Leave room for 128/128+ when more entries exist than we can keep. */
    snprintf(line, sizeof(line), "%d/%d%s", count ? selected - skip + 1 : 0, count, truncated ? "+" : "");
    framebuffer_text(468 - 7 * (int)strlen(line), 35, line, MUTED);
    /* Loading can finish with songs or an empty list. Wait before suggesting files. */
    if (!ready) {
        /* A scan still in progress is different from an empty list. */
        framebuffer_text(24, 101, ui.loading, INK);
    } else if (!count && listing && listing->kind == CUSTOM_LIST) {
        /* Playlist 01 starts with just a header. Adding music to the
         * card and restarting cannot add a line to this particular mix. */
        framebuffer_text(24, 101, ui.empty_mix, INK);
    } else if (!count) {
        /* The walk completed without finding any songs. */
        framebuffer_text(24, 101, ui.empty_folder, INK);
        framebuffer_text(24, 121, ui.add_songs, MUTED);
    }
    /* Start at first. Stop when we either run out of entries or have
     * drawn eight rows. On each turn subtract first to turn a list index
     * into a screen position. */
    for (int i = first; i < lines && i < first + ROWS; i++) {
        int y = LIST_TOP + (i - first) * ROW_HEIGHT;

        /* Compare list positions, so scrolling down leaves one active row. */
        int active = highlight == i;
        /* The normal path already painted the selection. Only the
         * fallback needs a blue rectangle behind the selected name. */
        if (!themed && active) {
            framebuffer_fill_rect(0, y, 480, ROW_HEIGHT, ACCENT);
        }
        /* A collection line can be a heading and has no MusicEntry. */
        if (root) {
            draw_collection(i, y, active, map);
            continue;
        }
        const MusicEntry *entry = &listing->entries[i];
        /* A folder uses the full label area and ends in an arrow.
         * A song reserves space for its number, notes and format. */
        if (entry->folder) {
            /* At most 58 letters fit before the arrow. Preserve dots in
             * folder names, even when a folder itself ends in .mp3. */
            framebuffer_icon(active ? ICON_FOLDER_SELECTED : ICON_FOLDER, 20, y + 10);
            music_filename(line, sizeof(line), entry->name, strlen(entry->name));
            framebuffer_music(40, y + 6, line, 58, active ? SELECTED_TEXT : INK, 0);
            framebuffer_text(460, y + 6, ui.arrow, active ? SELECTED_TEXT : ACCENT);
        } else {
            /* LCD coordinates for one 20-pixel song row. The right
             * edge of each interval belongs to the gap after it.
             *
             *     [12,34)   [36,52)    [60,404)        [412,468)
             *        128       ♫       First song       ! 48k FLAC
             *     text y+6  y..y+19    49 letters      y+5..y+14
             *
             * A mono row has MONO [404,424), rate [426,446)
             * and HE-AAC2 [448,478). The last two columns stay clear.
             * Remove the folder count so the first song is always 01.
             * The same space fits the last possible song, number 128. */
            snprintf(line, sizeof(line), "%02d", i - listing->directories + 1);
            framebuffer_text(12, y + 6, line, active ? SELECTED_TEXT : MUTED);
            framebuffer_icon(active ? ICON_SONG_SELECTED : ICON_SONG, 44, y + 10);
            /* In Live.2026.FLAC only the last dot starts the suffix.
             * Keep every byte in the queue so Cross can still open it. */
            const char *dot = strrchr(entry->name, '.');
            /* With both warnings the chip starts at 390. A title of
             * 47 letters ends at 60 + 47 × 7 = 389, just clear of it.
             * Other songs keep all 49 positions up to MONO at 404. */
            int limit = entry->mono && song_uses_cpu(entry->format) ? 47 : 49;
            /* FFmpeg moves the chip to 398, or 376 with MONO.
             * At seven pixels per letter, 48 letters end at 396
             * and 45 end at 375. Shorten only the displayed name. */
            if (audio_uses_ffmpeg(entry->format)) limit = entry->mono ? 45 : 48;
            /* For a rejected song show the extension too. Spanish needs
             * 13 × 7 pixels ending at 470. A 45-letter name ends at
             * 60 + 45 × 7 = 375, four pixels before the warning. */
            if (entry->format == AUDIO_UNSUPPORTED) {
                limit = 45;
                dot = NULL;
            }
            /* On playable rows hide only the final extension. */
            size_t bytes = dot ? (size_t)(dot - entry->name) : strlen(entry->name);
            song_badges(entry->format, entry->rate, entry->mono, active, 412, y + 10);
            music_filename(line, sizeof(line), entry->name, bytes);
            framebuffer_music(60, y + 6, line, limit, active ? SELECTED_TEXT : INK, 0);
        }
    }

    /* The playback states are numbered from zero. Use that number to pick
     * the matching word in labels. Changing the order of the enum would
     * also require changing this list. */
    PlaybackState status = app_state.playback;
    const char *labels[] = {ui.ready, ui.opening, ui.playing, ui.paused, ui.finished, ui.cannot_play};
    unsigned int elapsed = app_state.elapsed;
    /* Idle shows just its label. An active or completed attempt also shows
     * the saved queue position and filename, independent of the cursor. */
    if (status == PLAYBACK_IDLE) {
        snprintf(line, sizeof(line), "%s", labels[status]);
    } else {
        /* Once playback has a state to report, use the queue's saved filename.
         * The highlighted row may belong to another folder entirely. */
        size_t used = snprintf(line, sizeof(line), "%s  %d/%d  ", labels[status],
                               app_state.queue.position, app_state.queue.count);
        /* End the filename on a complete letter. The status is already
         * translated, so only decode the bytes after the queue count. */
        if (used < sizeof(line)) {
            const char *name = mp3_name();
            music_filename(line + used, sizeof(line) - used, name, strlen(name));
            line[used + music_prefix(line + used, 32)] = 0;
        }
    }
    /* A directory notice temporarily replaces the playback summary.
     * Even the longest folder error fits in the space before Art. */
    static const char *const errors[] = {
        [FOLDER_OPEN_ERROR] = ui.folder_open_error,
        [FOLDER_READ_ERROR] = ui.folder_read_error,
        [FOLDER_LONG_PATH] = ui.long_path
    };
    /* When Art is moving, stop at 47 steps before its dots. Otherwise
     * all 56 steps up to the clock are available to the filename. */
    framebuffer_music(12, 226, notice ? errors[notice] : line, app_state.art_phase ? 47 : 56, INK, 0);
    /* An error or Ready has no useful time to show. Otherwise 94 divided
     * by 60 gives 1 minute and 94 % 60 gives 34 seconds. The 02 in %02u
     * puts a zero before a single digit, giving 01:34. */
    if (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR) {
        snprintf(line, sizeof(line), "%02u:%02u", elapsed / 60, elapsed % 60);
        framebuffer_text(416, 226, line, ACCENT);
    }
    /* The six groups share one center line at y = 255. The D-pad pair
     * and the wider START label need more room than the round buttons.
     * Confirm follows the selected row. Play/Pause always controls playback. */
    framebuffer_button(NAV_CONFIRM, 21, 255);
    /* There is no parent above the collection list. */
    if (!root) framebuffer_button(NAV_BACK, 92, 255);
    /* Subir takes five cells instead of two for Up. Move the Square
     * group six pixels into the spare space before Triangle. Its longest
     * label then ends at 173 + 6 × 7 = 215, before Triangle at 233. */
    int square_x = strlen(ui.up) > 4 ? 158 : 152;
    framebuffer_button(NAV_PLAY_PAUSE, square_x, 255);
    framebuffer_button(NAV_STOP, 233, 255);
    /* Right opens a collection. Within an album only Back applies. */
    if (!playlist || root) {
        /* Only Browse can go both up and down a directory tree. */
        if (!root) framebuffer_button(NAV_PARENT, 306, 255);
        framebuffer_button(NAV_OPEN_FOLDER, 326, 255);
        framebuffer_text(341, 251, root ? ui.open : ui.folders, MUTED);
    }
    framebuffer_binding(NAV_CONTEXT, 422, 255, MUTED);
    /* Keep the legend in step with the input rule. Resume and Seguir are six letters
     * wide, ending before the Circle key. Other rows still say Open. */
    const char *confirm = ui.open;
    if (can_toggle_selected(listing, selected, status)) {
        /* Name the action the listener can take next. */
        confirm = status == PLAYBACK_PLAYING ? ui.pause : ui.resume_short;
    }
    framebuffer_text(36, 251, confirm, MUTED);
    /* Keep the same gap as the hidden Circle drawing above. */
    if (!root) framebuffer_text(107, 251, ui.up, MUTED);
    framebuffer_text(square_x + 15, 251, status == PLAYBACK_PAUSED ? ui.resume_short : ui.pause, MUTED);
    framebuffer_text(248, 251, ui.stop, MUTED);
    framebuffer_text(442, 251, ui.menu, MUTED);
}
```

</details>

### [`folder_queue_scan_target`](../src/audio/folder_queue.c#L98)

Play Piano, browse Jazz and open a custom mix. The queue protects Piano
and the other tab protects Jazz. Only the third slot can receive the new
songs. The first slot exists from startup. Later slots come from the
existing heap as the listener needs them.

<details>
<summary>Read the full function</summary>

```c
MusicFolder *folder_queue_scan_target(const MusicFolder *other) {
    /* At most two slots are reserved. Stop at the first free address. */
    for (int i = 0; i < 3; ++i) {
        /* Allocate only on the first visit. A failed allocation gives
         * the caller NULL and leaves every existing reader untouched. */
        if (!folders[i]) folders[i] = calloc(1, sizeof(*folders[i]));
        /* Neither reader can see changes made to this list. */
        if (!folders[i] || (order != folders[i] && other != folders[i])) return folders[i];
    }
    /* Defensive failure if a later change reduces the number of slots. */
    return NULL;
}
```

</details>

### [`folder_queue_matches`](../src/audio/folder_queue.c#L249)

Try the same filename in MP3 44100 and MP3 48000. The folder decides which song is current, even after a rescan moves a row.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_matches(const MusicFolder *folder, int selected) {
    /* The queue uses one-based song numbers. Zero means no selection,
     * so subtracting one would address memory before the first song. */
    if (!order || !app_state.queue.position || !folder) return 0;
    /* Skip folders and out-of-range rows before reading a filename. */
    if (selected < folder->directories || selected >= folder->count) return 0;
    /* Two directories before song 1 put it at index 2 + 1 - 1 = 2.
     * A zero from strcmp means all the bytes match. Neither listing
     * changes ownership and the audio worker keeps its current block. */
    int current = order->directories + app_state.queue.position - 1;
    /* A repeated track in a mix still has a distinct Next song. Starting
     * the same track from Browse must also switch to album order. */
    if (folder->kind == CUSTOM_LIST || order->kind == CUSTOM_LIST ||
        folder->kind == RAM_QUEUE || order->kind == RAM_QUEUE) {
        /* Two saved orders can both put 01.mp3 first after a replacement.
         * Compare the real parent too, so a different artist starts playing. */
        const char *a = order->parents[current] ? order->parents[current] : order->path;
        const char *b = folder->parents[selected] ? folder->parents[selected] : folder->path;
        return current == selected && !strcmp(order->path, folder->path) &&
               !strcmp(a, b) && !strcmp(order->entries[current].name, folder->entries[selected].name);
    }
    return !strcmp(order->path, folder->path) &&
           !strcmp(order->entries[current].name, folder->entries[selected].name);
}
```

</details>

### [`folder_queue_select`](../src/audio/folder_queue.c#L286)

A saved filename now sits at row 9 with two folders above the songs. The song number is 9 − 2 + 1 = 8. Pin this listing without starting sound. The first Play on either row starts at zero. Pausing a live song does not reopen its file.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_select(const MusicFolder *folder, int selected) {
    /* Only our three scan slots and the private order live as long as the player. A temporary list
     * created inside another function could disappear on return. Refuse
     * to save any other address. */
    if (!folder || (folder != folders[0] && folder != folders[1] && folder != folders[2] && folder != personal)) return 0;
    /* Reject malformed counts, directory rows and positions beyond the
     * last file before changing which list supplies the music. */
    if (folder->directories < 0 || folder->count > FOLDER_CAPACITY ||
        selected < folder->directories || selected >= folder->count) return 0;

    /* Refuse a known unsupported bookmark before replacing a good
     * queue. The bounds check above must happen before reading this row. */
    if (folder->entries[selected].format == AUDIO_UNSUPPORTED) return 0;
    /* Save the list by address. The expression (QueueSelection){...}
     * builds both display numbers together. Removing the folder rows
     * gives the number of songs. Add one to the position because the
     * listener starts counting at one. */
    /* A selection inside the same order keeps its loop. Starting a
     * different album or mix must not inherit the old queue's repeat. */
    if (order != folder) app_state.repeat = REPEAT_OFF;
    order = folder;
    app_state.queue = (QueueSelection){
        .position = selected - folder->directories + 1,
        .count = folder->count - folder->directories
    };
    /* The caller chooses whether to play now or restore silently. */
    return 1;
}
```

</details>

### [`folder_queue_start`](../src/audio/folder_queue.c#L325)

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
    /* Keep the old address across selection so we can compare the two
     * album names after the new address passes the ownership checks. */
    const MusicFolder *previous = order;
    /* Save the old row before selection changes the shared position. */
    int old = previous && app_state.queue.position
              ? previous->directories + app_state.queue.position - 1 : 0;
    /* Nothing changes if the highlighted row cannot start a queue. */
    if (!folder_queue_select(folder, selected)) return 0;
    /* Reopening Piano can put the same folder in the other list. Compare
     * paths after choosing the new order. The first selection has no previous
     * list, so && skips the comparison and we start a new folder. */
    /* Compare the real album paths even when both rows came from one mix. */
    enum track_change change = previous && !strcmp(
        previous->parents[old] ? previous->parents[old] : previous->path,
        folder->parents[selected] ? folder->parents[selected] : folder->path)
        ? SAME_FOLDER : NEW_FOLDER;

    play_track(change);
    /* The request was queued. Sound starts asynchronously, so this value
     * only confirms the selection. */
    return 1;
}
```

</details>

### [`folder_queue_path`](../src/audio/folder_queue.c#L142)

Highlight a Jazz song while Piano plays. The bookmark still uses Piano. Both the decoder and the bookmark take their names from the pinned album, where two folders plus song 2 gives row 3.

<details>
<summary>Read the full function</summary>

```c
void folder_queue_path(char *path) {
    /* An empty string lets the caller skip saving a first launch. */
    if (!order || !app_state.queue.position) {
        path[0] = 0;
        return;
    }
    /* Each name already has room for a terminating zero. Joining two
     * names replaces the first zero with the slash. The size assertion
     * above guarantees room for the second zero at the end. */
    int index = order->directories + app_state.queue.position - 1;
    snprintf(path, MP3_PATH_SIZE, "%s/%s", order->parents[index] ? order->parents[index] : order->path,
             order->entries[index].name);
}
```

</details>

### [`play_track`](../src/audio/folder_queue.c#L196)

Suppose rows 0 and 1 are folders. Song 1 is row 2 and song 3 is row 4. We
add the two folders and subtract one because the display counts songs from
one. Now we can join that row's name to the saved directory.

While song 2 is playing, try Right to reach song 3. The queue number changes immediately.
The title, artist, album, duration and picture stay together until
[main](003-now-playing.md#main) accepts the new record. On a slow read
the previous labels may briefly remain beside the new track number.
The player can still respond to the next button. The picture uses the
same 128 KiB of RAM throughout.

| Action | What appears while the song opens |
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
    /* Both requests copy this temporary name before the call ends. */
    char path[MP3_PATH_SIZE];
    folder_queue_path(path);
    /* New requests always start at 00:00. Ordinary Pause keeps the live
     * worker, so resuming it never comes through this path. */
    mp3_play(path, 0);

    /* Replay needs no second read. An outstanding reply for this same
     * selection can still arrive after Stop and Cross. */
    if (change == REPLAY_TRACK) return;

    request_details(path, change);
}
```

</details>

### [`folder_queue_skip`](../src/audio/folder_queue.c#L365)

Calculate the proposed song number before changing anything. At 8 of 8,
pressing Right would give 9, so the queue stays at 8 of 8. Let song 8
finish instead. Repeat song replays 8 without rereading the tags. Repeat playlist
starts at 1 or the first row that has no Unsupported label. Otherwise
the caller clears the completed queue. Browse keeps its own highlight.

From a pause on 7, a legal step closes the old decoder. From Ready
there is nothing to close. Both paths read the new cover without
calling Play. A blocked step returns before either action.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_skip(int direction) {
    /* No current row means there is no previous path or cover to compare.
     * Accept only single steps from the D-pad or the end of a song. */
    if (!order || !app_state.queue.position || (direction != -1 && direction != 1)) return 0;
    PlaybackState state = mp3_state(); /* Keep the intent from before a possible Stop. */
    /* Calculate next locally. Assigning it straight to app_state would
     * let an invalid move put 0 or count + 1 on screen. */
    int previous = app_state.queue.position;
    int next = previous + direction;
    /* Only a clean end can loop. Never turn a decoder failure or a
     * manual skip into another attempt at the same broken song. */
    if (direction == 1 && state == PLAYBACK_FINISHED) {
        /* Replaying row 2 of A, B, B keeps the first B selected. Reuse
         * its tags and cover while restarting at 00:00. */
        if (app_state.repeat == REPEAT_ONE && previous > 0) {
            folder_queue_play();
            /* Main now has a successor and must keep the queue alive. */
            return 1;
        }
    }
    /* A skipped row still has its original song number. Try each song
     * at most once so a repeating list with no playable rows can end.
     * Use only the worker's published results. No file opens on input. */
    int wrap = state == PLAYBACK_FINISHED && direction == 1 &&
               app_state.repeat == REPEAT_PLAYLIST;
    int remaining = app_state.queue.count;
    while (remaining > 0) {
        /* Only a natural end may loop past the last unsupported row. */
        if (wrap && next > app_state.queue.count) next = 1;
        /* A manual move past either end leaves the current song alone. */
        if (next < 1 || next > app_state.queue.count) return 0;
        /* The first usable candidate wins. Add back any folder rows
         * because position 1 refers to the first song, not the first folder. */
        if (order->entries[order->directories + next - 1].format != AUDIO_UNSUPPORTED) break;
        next += direction;
        --remaining;
    }
    /* No candidate survived one complete pass. Main can clear the queue. */
    if (!remaining) return 0;

    /* Move playback without moving either tab’s highlight. */
    app_state.queue.position = next;
    /* A mix can cross into another album. Release the old texture
     * before the worker replaces its colors. A normal folder never crosses. */
    int row = order->directories + next - 1;
    /* On a wrap the old row is the final song, not row minus one.
     * Keep its real index so a mixed queue can reload the correct cover. */
    int old = order->directories + previous - 1;
    int changed = (order->kind == CUSTOM_LIST || order->kind == RAM_QUEUE) &&
                  strcmp(order->parents[row], order->parents[old]);
    enum track_change change = changed ? NEW_FOLDER : SAME_FOLDER;
    /* Ready has no sound to replace. Pause still owns the old song.
     * Stop releases it asynchronously and makes Cross start the selected
     * file at zero instead of resuming the previous recording. */
    if (state == PLAYBACK_IDLE || state == PLAYBACK_PAUSED) {
        /* Repeated taps in Ready need no further audio commands. */
        if (state == PLAYBACK_PAUSED) mp3_stop();
        char path[MP3_PATH_SIZE]; /* The file request copies this local name. */
        folder_queue_path(path);
        request_details(path, change);
    } else {
        /* Continue an active play request or advance after a natural end. */
        play_track(change);
    }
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

### [`request_details`](../src/audio/folder_queue.c#L166)

Track 8 needs a title even if Play is never pressed. Ask the file reader to copy the path now. For a different album, release the old cover pointer before the reader reuses that space. On a rejected read the new filename gives the listener a usable label.

<details>
<summary>Read the full function</summary>

```c
static void request_details(const char *path, enum track_change change) {
    /* This call only saves the path. Main will hand it to the worker
     * later in file_worker_poll(), after we have decided what to show. */
    int queued = file_worker_track(path);
    /* Release the picture before a different folder can reuse its pixels.
     * A rejected request also needs the filename now because no reply can
     * replace the old title. Otherwise keep the whole record together. */
    if (change == NEW_FOLDER || !queued) {
        /* The album is the directory containing the song. A playlist
         * file may live in another folder entirely. */
        int row = order->directories + app_state.queue.position - 1;
        track_info_defaults(&app_state.track, order->parents[row] ? order->parents[row] : order->path, path);
    }
}
```

</details>
