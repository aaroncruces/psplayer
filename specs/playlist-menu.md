# START in Now Playing, Playlist, Browse and Settings

[Exit](controls.md#leaving-yapmp) comes last in each top-level menu. When there is no song or folder to act on, START can still offer Exit. A second press confirms and Back restores the first menu.

Press **R** from Now Playing. Leave an album highlighted and press **START**.
Choose **Create playlist** with Cross to open the [PSP keyboard](https://github.com/pspdev/pspsdk/blob/master/src/utility/psputility_osk.h).
The PSP accepts initial text but exposes no way to select that text for
replacement. The prompt shows the default and the input starts empty.
Press START to finish with the default or type Jazz and finish to save
`Jazz.m3u8` directly. Only Jazz appears in the list. Cancelling the
system dialog leaves the card alone.

## Shuffle and loop

Press **START** on Now Playing or on its shortcut at the top of Playlist.
Both menus control the same queue. Choose **Shuffle** once to change
the order. Choose **Repeat** to open a picker on the current mode. Move
with Up and Down. Circle goes back to Repeat without applying a change.
Cross confirms the highlighted mode and closes the panel.

| Mode | What happens when song 2 in A, B, C finishes | Symbol beside the count and the Playlist heading |
| --- | --- | --- |
| Off | C plays next, then the queue clears | None |
| Repeat playlist | C plays next, followed by A | Two arrows |
| Repeat song | B starts again from zero | Arrows with a 1 |

Press Right during B with Repeat song enabled. C starts immediately.
C now repeats until you change the mode, skip or stop. A failed decoder
never triggers automatic replay. See the [queue decision](002-folder-playback.md#folder_queue_skip)
and [the player count](003-now-playing.md#now_playing_render).

Try pausing C at 01:58 in A, B, C, D. After Shuffle you might see C, D, A, B.
C stays paused at 01:58. If it was playing, its clock keeps advancing.
[folder_queue_shuffle](#folder_queue_shuffle) moves the chosen occurrence
to array index zero, which the screen calls song 1. Each draw fills the last
available place from the remaining songs. Repeated songs retain separate
places. With two songs, only one can follow the current song. With just
one song, Shuffle explains why it cannot proceed, but both repeat modes still work.

```mermaid
flowchart TD
    A[START then Shuffle] --> B{Selected item}
    B -->|Now Playing| C[Put current song first in RAM]
    C --> D[Mix only the remaining songs]
    D --> E[Keep the decoder and playback time]
    B -->|Saved M3U or M3U8| F{Confirm the filename?}
    F -->|Cancel| G[Leave the file unchanged]
    F -->|Shuffle| H[Mix all playable entries in a temporary file]
    H --> I[Replace the saved list after a successful write]
```

On a **saved playlist** the filename and **Cancel** appear first.
Confirming Shuffle changes that file on disk, even if a copy is playing.
[shuffle_mix](#shuffle_mix) moves each playable path with its attached
`#EXTINF` title. [copy_range](#copy_range) copies the original bytes so
comments, missing entries and the file's line endings survive. Cancel
leaves the old file intact. An album folder never offers this command.

Repeat belongs to the queue. A normal exit saves `loop=1` for Repeat
playlist or `loop=one` for Repeat song. Off omits the key. Restoring that
queue restores its mode. **Open without a playlist** skips the bookmark.
A different queue starts with repeat off.

Edit `shuffle`, `repeat`, `loop_on`, `loop_one`, `loop_off`, `shuffle_list`,
`shuffle_note` and `shuffle_short` in [English](../src/languages/en.ini)
and [Spanish](../src/languages/es.ini). Classic uses
[loop.png](../src/themes/classic/icons/loop.png) and
[loop_one.png](../src/themes/classic/icons/loop_one.png), the shared
[menu backgrounds](theme-design.md#context-menu-backgrounds) and the text
colors from [theme.ini](../src/themes/classic/theme.ini).

## Read a song's information

Press START on a song, then choose [Song information](song-information.md).
In a folder the second command opens details. In a saved mix or the playback
queue it is the third, after Remove. Back returns to the same command and
START closes both levels. Cross inside the details cannot start a song.

## Add a song

Highlight a song in Browse, an album, a saved playlist or the Now Playing
shortcut. **START** opens actions. **×** on **Add to playlist** opens a
flat list of destinations. The selected song stays behind the menu.
Move with Up or Down and confirm one addition with Cross. Circle or
Left returns to the actions. START closes both levels. The final
destination, **Create playlist**, names a new M3U8 containing the song.

## Editing a whole group

Use the same action on a Browse folder, an album or a saved playlist.
A folder contributes only its direct songs in Browse order. A mix
contributes its playable rows in file order, including repeats. Empty
groups leave the destination unchanged. With 127 songs, adding two
fails before any new row becomes visible. The limit is 128.
The Now Playing shortcut has its own save actions.

| Open view | What Remove from playlist changes |
| --- | --- |
| Browse or album | No Remove command |
| Saved M3U or M3U8 | One occurrence in that file, including an immediately preceding EXTINF line |
| Now Playing shortcut | One occurrence in memory. Removing the current song starts its successor or ends the queue if there is none |

Try A, B, A while B plays. Remove the first A in the shortcut. B keeps
playing at position 1 of 2. Remove B now and the second A starts. The
saved mix still contains all three. See [how the positions move](#folder_queue_remove).

```mermaid
flowchart TD
    A[Choose Add to playlist] --> B[Pick a destination]
    B --> C[Worker reads direct songs into temporary rows]
    C --> D{Where will the songs go?}
    D -->|Now Playing| E[Main transfers all rows if they fit]
    D -->|Saved mix| F[Worker copies old bytes and appends relative paths]
    D -->|New name| G[Worker writes a header and relative paths]
    F --> H[Close scratch file before renaming]
    G --> H
    E --> I[Release temporary rows]
    H --> I
```

## Now Playing is independent

Start Lazy Cat in tst.m3u8. Highlight Touhikou and choose START → Add to playlist.

* **Now Playing** adds Touhikou to this listening session. Next can reach
  it. Neither tst.m3u8 nor the album folder changes.
* **tst.m3u8** appends to the saved file. Opening tst again reads the new
  rows. The Now Playing shortcut continues to show its own order.
* **Create playlist** asks for a name and starts the new file with
  Touhikou. Repeated additions always count as separate entries.

Press START on the **Now Playing shortcut** at the top of Playlist.
Choose **Save as new playlist** to name a copy with the PSP keyboard.
Choose **Save to existing M3U8** to replace an existing file with the
whole current order. The filename appears with **Cancel** selected.
Only **Replace** discards the old text, including comments. M3U files
are excluded from replacement. Neither save establishes a link.

```mermaid
flowchart TD
    A[START then Add to playlist] --> B{Destination}
    B -->|Now Playing| C[Copy the original order on first edit]
    C --> D[Append in RAM and keep the current track]
    B -->|Saved name| E[Worker appends to that file only]
    D --> F[Normal exit saves numbered paths in session.ini]
    D --> G[START on the queue shortcut]
    G --> H[Save under a new name]
    G --> I[Confirm replacement of one M3U8]
```

Ordinary folders keep their familiar two-key bookmark until edited.
Saved mixes and edited queues store one line per song and the selected
occurrence on normal exit. Reopening is silent. For A, B, A the saved
position 3 selects the second A. Missing files are skipped, so a different
occurrence of the same path can be used when the position no longer matches.

For a song at `MUSIC/Eve/B.mp3`, a playlist in MUSIC gets `Eve/B.mp3`.
One in MUSIC/Mixes gets `../Eve/B.mp3`. This keeps the mix usable when
the music tree moves together. When appending, existing comments and entries keep their
original bytes. A missing final newline gets a separator before the song.
The reader skips missing files and comments. Once 128 playable rows are
present, the menu reports a full playlist and leaves it alone. A card
error during a write can leave an incomplete last line in an existing mix.

### Keyboard handoff

The white keys use a solid dark background. [Main](003-now-playing.md#render_current_screen)
clears the visible 480 × 272 area, leaving the two strips of icons in
the hidden margin alone. While the keyboard is visible, the player
keeps audio and file jobs moving. Only the system reads buttons.
Wait for the firmware to report that it has finished closing, consume
the first reading back in the player and save only a confirmed name.
In PSPLink, close the keyboard before exiting the player or resetting.

### What changes on the card

* With no numbered lists, start at `Playlist 01.m3u8`. With 01 and 03,
  propose 04. Both M3U and M3U8 count. A custom name may contain up to
  30 printable ASCII characters. The player adds the M3U8 extension.
* After finishing, names containing `/ \ : * ? " < > |` trigger a warning
  listing the [reserved characters](https://learn.microsoft.com/en-us/windows/win32/fileio/naming-a-file).
  A separate warning explains a leading or trailing dot or space.
  Dismiss the warning and choose Create again. No file was written.
* A playlist created at the root starts with `#EXTM3U` and a newline. It opens with **No songs in this playlist**.
  A matching filename stops creation before writing. A failed save leaves the original rows in place.
* On a saved M3U or M3U8 row, START also offers **Delete playlist**.
  Check the filename. Cross on **Cancel** keeps the file. Down then Cross
  removes that list only. Album rows offer Add and Create. The shortcut also offers Save. The current playing order already has its own copy of the songs.
* Circle or Left goes back. START closes the player menu. While typing, the
  system keyboard owns the buttons. Wait for a confirmed file change
  to finish before navigating again.

### Where the timer runs

Highlight an album for six seconds with the default delay. It stays put.
Open the same album while a song plays. After five quiet seconds the
player fades back to Now Playing. A folder in Browse, an open custom
playlist and the open queue follow the same rule. The two roots, a menu,
a pending scan and a paused song cannot count toward the wait.
See [the location check](#file_browser_idle_allowed) and
[the clock](003-now-playing.md#app_state_idle).

```mermaid
flowchart TD
    A[Press START at Playlist root] --> B{Saved mix?}
    B -->|Yes| C[Add, Create, Shuffle or Delete]
    B -->|Album| D[Create or Add]
    C -->|Create| D
    C -->|Delete or Shuffle| E[Show filename with Cancel selected]
    E -->|Choose Shuffle| S[Worker saves the shuffled mix]
    S --> I
    D -->|Create| F[Open the system keyboard]
    F -->|Cancel| Z[Return to the same list]
    F -->|Finish| V{Valid name or blank?}
    V -->|Yes| G[File worker creates an empty M3U8]
    V -->|No| K
    E -->|Choose Delete| H[File worker removes one playlist]
    H --> I{Card operation succeeded?}
    G --> I
    I -->|Yes| J[Update only the mix names and highlight]
    I -->|No| K[Keep the list and show the error]
```

## Verification

### Repeat picker checks

* The desktop queue test replayed the same occurrence at zero with no
  extra metadata request. Left and Right could still select different rows.
  Both dictionaries passed all 148 label checks. Their files and Classic's
  eight runtime assets matched across the standalone and listening packages.
* PPSSPP passed all three launches of `--shuffle`. The last launch checked
  the Spanish picker and numbered arrows against captured pixels. Cancelling
  Off kept Repeat song. After two natural endings the selected row was still 2.
* In the muted PSPLink run, Kaizin started at 00:51. After 14 seconds
  row 1 showed 00:06. The shortcut showed Repetir canción and the numbered
  arrows. Cancelling a different selection and exiting saved `loop=one`.
  On restart Right reached Lazy Cat and the English picker showed Repeat song.
  Choosing Repeat playlist on the shortcut saved `loop=1`. Starting the end of
  Lazy Cat wrapped back to Kaizin. Off removed the symbol and the saved key.
* The empty test cache missed a cover. With the normal cache, a skip after a
  PSPLink capture stalled on Loading. The same change in a fresh session with
  captures deferred until pause showed Lazy Cat at 00:05 with the correct cover.
  These observations do not establish a cause. Standalone launch is unverified.
* During the first listening test, switching songs left the player frozen.
  The screen showed an opening error for Lazy Cat and no thumbnails.
  All four cache entries were still on disk. PSPLink reported a breakpoint
  on the callback thread with a wake notification, a stalled main thread
  and no remaining audio worker. This does not establish which failed first.
  After reset, the muted player opened tracks 1 and 2 of Kaizin, switched
  to Under Blue and displayed Lazy Cat at 00:06 with cover and thumbnails.
  Linux recorded a disconnect at 21:41:29 and a reconnect at 21:54:35.
  This launch used host0:/add/listen for its artwork cache. A cover read
  from that directory needs USB even when the song itself lives on ms0:.
  The missing connection cannot alone establish why the player froze.
  The listener confirmed playback on the fresh run and requested v0.1.
  The small numbered icon has no separate listener verdict yet.

### Shuffle and loop checks

* Desktop queue and control checks passed. Both dictionaries passed the 146-label check.
  Both language files and all eight Classic files matched byte for byte
  between the PSPLink listening build and the standalone package.
  The Spanish wording was checked against the font and available space.
  A separate Spanish LCD check for these new labels is pending.
* PPSSPP passed [the shuffle check](#checkshuffle) across two launches.
  The 440 Hz tone continued when song 2 became 1 of 4. The queue and
  loop mark returned after exit. The last clip wrapped to the first tone.
  Turning loop off removed the saved key. The playlist regression also passed.
* On the PSP-3000, a paused Lazy Cat showed 1 of 4 at 00:09 after Shuffle.
  The bookmark held that position and `loop=1`. The icon returned after
  relaunch. Letting Kaizin finish started Lazy Cat with the correct cover.
  Turning loop off hid the icon. After enabling it again, opening another
  mix for playback cleared it. Cancel preserved the original bytes. Both
  temporary M3U and M3U8 lists shuffled successfully and were removed.
  The listener's existing M3U8 matched its original bytes.
* Two PSPLink runs with debugger captures stalled on Loading. Clean runs
  with no captures before playback succeeded. The cause remains open.
  The standalone package built, but a launch from the PSP menu is pending.
* The listener approved shuffle and loop on the regular PSPLink build
  and asked to keep the labels and artwork editable for every feature.

### Adding songs

* **PPSSPP** verified the destination picker, cancellation, two copies of
  the first song, reopening and adding from the mix itself. A separate
  disposable card test covered a full list, scrolling to choice seven,
  a missing final newline, nested M3U8, M3U and creating with a first song.
  Another fresh card started without playlists. Creating the first one,
  playing the saved tone and adding a repeat left the output channel open.
  The full playlist sequence passed with more time for debugger reads and
  PPSSPP limited to two host cores after screenshot timeouts.
* **PSPLink** on the PSP-3000 confirmed Cancel, a repeated Kaikai Kitan,
  copying from that mix to an existing M3U without a final newline, and
  adding Touhikou from the Under Blue album. Both files matched the expected
  bytes. On relaunch a fourth addition during muted playback left the
  current queue at three songs. At 00:11 the paused player still showed
  1 of 3. Reopening the saved mix showed all four rows. Both temporary
  playlists were removed. USB buttons cannot type in the Sony keyboard.
* **Listener report** — The initial build saved Touhikou after Lazy Cat
  in tst.m3u8, but the running player still displayed 1/1. A PSPLink
  screenshot and the two saved entries confirmed the mismatch.
* **Earlier linked prototype** — PPSSPP and PSPLink showed 1/2 after
  adding to the active file. A PSPLink track change stalled on Loading
  after screenshots. A fresh muted run reached 2/2 at 00:06. The listener
  then chose independent queues with explicit saves.
* **Independent queue** — The host test checks folder and mix isolation.
  PPSSPP kept the album at three rows and restored the repeated song at
  4/4. Cancel preserved Walk.M3U8. Replace wrote four relative paths and
  left Work.m3u unchanged.
* **PSPLink, independent queue** — Started from a one-song M3U8, added
  Kaikai Kitan twice in RAM, then exited normally. Reopening selected
  the second copy at 3/3 and 00:03. Cancel kept the original bytes.
  Replace wrote three entries. Appending a fourth to the saved file
  left the shortcut at 3/3. Removed the test file and compared tst.m3u8
  byte for byte with its original. One subsequent start stayed on Loading
  during a session with debugger captures. A fresh run played Kaizin,
  paused at 00:04 and showed 14 album songs and 15 queue entries after
  adding a repeat. The cause of the stall remains unconfirmed.
* **Listener, independent queue** — Requested flatter menus and a separate
  destination list. Typing a new queue copy name was not separately confirmed.

### Two-step actions and group edits

* **Listener on the previous build** — The redundant filename and indented
  destinations made it hard to tell actions from playlists. Requested a
  separate action menu, group additions and removal inside open lists.
* **Host** — Removing an earlier or later row kept the playback request
  count unchanged. Removing the playing row started the next file once.
* **PPSSPP** — Both menu levels, Back, single additions, album and folder
  additions, adding a whole mix to the queue, saving, removing a saved
  occurrence and starting the successor passed. A second disposable card
  preserved the UTF-8 marker and comments, removed a repeated song with
  its EXTINF, rejected a group at 127 rows, skipped subfolders and created
  a new mix from a folder.

* **PSPLink** — Verified both menu levels and Back. Removing the second
  Lazy Cat kept the other occurrence, UTF-8 marker and CRLF lines. Added
  the remaining two-song mix and Kaizin twice, by album and folder.
  The resulting 30 paths matched. Adding that file to a two-song queue
  and removing the playing song advanced to Touhikou at 1/31. Removing
  a later row kept 00:04. Both saved files and the listener’s own mix
  remained byte-identical after the RAM edits. Removed the two test files
  and relaunched. The queue still opened silently on Touhikou at 1/30
  and 00:04.

* **Listener** — Confirmed the revised actions worked and requested
  [independent menu artwork](theme-design.md#context-menu-backgrounds).

* **Spanish confirmation** — The font cannot draw the inverted question
  mark. The title now reads **Reemplazar lista**. PPSSPP and PSPLink both
  showed Cancelar selected. Circle returned to the list. All 140 labels
  in each packaged dictionary passed the width and character checks.

### Root menu and idle timer

* **PPSSPP** — [Playlist checks](playlist.md#checkplaylists) cover the menu on an album and a saved list, blocked shoulder presses, the eight-byte header, an empty mix, numbering, Cancel and deletion. [Tab checks](003-playback-tests.md#checktabs) compare both roots beyond the delay and verify the open queue fades. An extra temporary card exercise removed an M3U and checked that a duplicate filename kept its original bytes. The first keyboard run exposed an unwanted digit from the opening Cross. Waiting for release restored the blank suggestion and allowed a typed name to replace it.
* **PSPLink** — On the PSP-3000, Playlist 01 survived Cancel and a relaunch. Removing it left Shuffle 01.m3u and Shuffle 02.m3u8 as well as the four albums. The original empty view gave folder advice, so it was changed to the message above. The Sony keyboard opened with an empty field and the suggestion in the prompt. The USB test controller only supplies input to the player. It cannot type directly into the firmware dialog.
* **Timing on the PSP** — The first automated MP3 run stayed on Opening. Another run stopped advancing around a screenshot. Neither establishes the cause. A fresh muted run reached 00:11 on Browse after a wait at the root. The paused album stayed open. A separate run reached 00:24 after waiting at Playlist, opening START and letting Shuffle 01 return to Now Playing. Resetting PSPLink with the system keyboard open left the shell unresponsive. The listener reported a hard freeze requiring a restart and white keys over the white list. The order of the freeze and reset is uncertain. The revised version gives the keyboard its own solid background and skips the player's blocking input read until shutdown. A further check reached 00:31 with the selected mix retained. The listener created Playlist 01 and exited normally, then requested direct entry and specific warnings.
* **Direct keyboard entry** — In PPSSPP two blank answers created Playlist 01 and Playlist 02. A typed name replaced the suggestion entirely. A space triggered the edge warning. A separate host check exercised the actual validation function with all nine forbidden characters, seven invalid edges, cancellation, blank and typed names. The [emulated keyboard](https://github.com/hrydgard/ppsspp/blob/master/Core/Dialog/PSPOskDialog.cpp) treats Circle as backspace, so native Cancel requires a physical check.
* **Final PSPLink check** — Cross on Create went straight to the dark
  keyboard with Playlist 02 in its prompt. The listener confirmed typing
  and removed the saved playlists. The folder listing still contained all
  four original albums. The [loading stall](#loading-after-deleting-the-lists)
  was reproduced in the muted session. The warning for punctuation and
  cancellation inside Sony's keyboard were not separately confirmed on the LCD.
* **Listener** — The listener reported success on the regular player
  with physical controls and the real volume meter. A normal exit saved
  a song from THE BOOK 3 at 00:08 in the private test store. The player
  unloaded and the bridge closed. The standalone package is built.
  Launching it directly from the PSP menu remains unverified.

### Loading after deleting the lists

The screen showed Loading on 3 of 14 and still displayed the previous
title. The file worker was idle. The audio thread waited on
`SceMediaEngineRpcWait` with the same run clock and release count of 87
across two inspections. The third song still existed. The keyboard was
closed before resetting this session.

With the same build and no saved playlists, starting Kaikai Kitan,
skipping to Yoruwahonoka and waiting before pausing reached 00:09.
This time the first capture followed the pause. A successful retry
does not establish what stopped the earlier firmware call. Track this
alongside the [earlier MP3 waits](003-playback-tests.md#kaizin-startup-wait).
Never reset a test session while Sony's keyboard owns the screen.

## Function review

### [`suggest_name`](../src/screens/playlist_menu.c#L106)

Playlist 03 can sort before Playlist 2. Compare the numbers themselves so the proposed filename is still 04.

<details>
<summary>Read the full function</summary>

```c
static void suggest_name(void) {
    unsigned int next = 1; /* Empty libraries start with two digits, 01. */
    /* Visit just the saved mixes. Album names cannot claim a number. */
    for (int i = 0; i < collections.mixes; ++i) {
        const char *file = strrchr(collections_path(i), '/') + 1;
        /* Playlist is the filename convention on disk in either language.
         * Require a digit before parsing so a sign never claims a number. */
        if (strncasecmp(file, "Playlist ", 9) || file[9] < '0' || file[9] > '9') continue;
        char *suffix;
        unsigned long value = strtoul(file + 9, &suffix, 10);
        /* Only a whole number followed immediately by the extension
         * counts. Keep the increment representable on the 32-bit PSP. */
        if (suffix == strrchr(file, '.') && value >= next && value < 4294967295UL)
            next = value + 1;
    }
    snprintf(suggestion, sizeof(suggestion), "Playlist %02u", next);
}
```

</details>

### [`open_keyboard`](../src/screens/playlist_menu.c#L132)

Opening the keyboard can span several frames. Start its POWER guard
before making the request. On failure start the last 500 ms immediately.

The keyboard reads its prompt and text field over many frames. The prompt holds Playlist 04 while the editable text starts empty. Release Cross first. Otherwise the same press that opened the keyboard could type its first key.

<details>
<summary>Read the full function</summary>

```c
static void open_keyboard(void) {
    char hint[64]; /* 24 hint cells, a space, 30 name cells and a terminator fit. */
    snprintf(hint, sizeof(hint), "%s %s", ui.list_default, suggestion);
    /* Widen each ASCII prompt character for the PSP, including its final
     * zero. Unsupported custom prompt glyphs get a visible question mark. */
    for (size_t i = 0; i <= strlen(hint); ++i)
        prompt[i] = (unsigned char)hint[i] < 128 ? hint[i] : '?';
    typed[0] = 0; /* An unchanged field must not reuse the previous result. */
    field = (SceUtilityOskData){
        .language = PSP_UTILITY_OSK_LANGUAGE_ENGLISH,
        .inputtype = PSP_UTILITY_OSK_INPUTTYPE_LATIN_DIGIT | PSP_UTILITY_OSK_INPUTTYPE_LATIN_SYMBOL |
                     PSP_UTILITY_OSK_INPUTTYPE_LATIN_LOWERCASE | PSP_UTILITY_OSK_INPUTTYPE_LATIN_UPPERCASE,
        .lines = 1, .desc = prompt, .intext = blank, .outtext = typed,
        .outtextlength = NAME_LIMIT + 1, .outtextlimit = NAME_LIMIT
    };
    /* Use the SDK sample's four utility thread priorities. Only this
     * dialog gets them. Keep Cross as the player's confirmation key. */
    keyboard = (SceUtilityOskParams){
        .base = {.size = sizeof(keyboard), .buttonSwap = PSP_UTILITY_ACCEPT_CROSS,
                 .graphicsThread = 17, .accessThread = 19, .fontThread = 18, .soundThread = 16},
        .datacount = 1, .data = &field
    };
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &keyboard.base.language);
    /* Sony prepares its own threads. Leave other startup timers alone. */
    psp_status_guard(0, GUARD_KEYBOARD);
    /* A failed start has no dialog to poll and must never create a file. */
    if (sceUtilityOskInitStart(&keyboard) < 0) {
        psp_status_guard(0, GUARD_KEYBOARD_READY);
        page = ERROR_MESSAGE;
        message = ui.list_failed;
        return;
    }
    /* Successful submission still leaves setup work for later frames. */
    starting_keyboard = 1;
    page = TYPING;
}
```

</details>

### [`accept_name`](../src/screens/playlist_menu.c#L231)

Try Jazz.m3u. The player supplies its own suffix, so the resulting name is Jazz.m3u8. A slash would choose a different directory and is rejected.

<details>
<summary>Read the full function</summary>

```c
static void accept_name(void) {
    /* A failed or cancelled dialog can still contain partial text. */
    if (keyboard.base.result != 0 || field.result == PSP_UTILITY_OSK_RESULT_CANCELLED) {
        page = CLOSED;
        return;
    }
    char candidate[NAME_LIMIT + 1]; /* One byte per supported character plus zero. */
    int n = 0; /* Count the letters already checked and copied. */
    /* The PSP supplies 16-bit characters. Stop at the first zero or
     * the maximum width, and reject a bad character before narrowing. */
    while (n < NAME_LIMIT && typed[n]) {
        unsigned int c = typed[n];
        /* Explain the card's punctuation rules separately from our
         * current limit to printable ASCII characters. */
        if (c < 32 || c > 126 || strchr("/\\:*\"?<>|", c)) {
            message = c < 32 || c > 126 ? ui.list_name_error : ui.list_forbidden;
            page = ERROR_MESSAGE;
            return;
        }
        candidate[n++] = (char)c;
    }
    candidate[n] = 0;
    /* Only a truly empty answer takes the suggestion. A string of
     * spaces should produce a warning instead of an unexpected file. */
    if (!n) {
        submit_edit(export_new ? PLAYLIST_COPY : PLAYLIST_CREATE, suggestion);
        return;
    }
    char *dot = strrchr(candidate, '.');
    /* Remove a familiar extension once so Jazz.m3u becomes Jazz.m3u8.
     * The difference between the pointers counts the remaining letters. */
    if (dot && (!strcasecmp(dot, ".m3u8") || !strcasecmp(dot, ".m3u"))) {
        n = dot - candidate;
        candidate[n] = 0;
    }
    /* Check zero first. A bare extension has no last letter to read.
     * A leading dot hides a file from discovery, and spaces or dots
     * at the edges make names ambiguous on a shared card. */
    if (!n || candidate[0] == '.' || candidate[0] == ' ' ||
        candidate[n - 1] == '.' || candidate[n - 1] == ' ') {
        message = ui.list_edges;
        page = ERROR_MESSAGE;
        return;
    }
    submit_edit(export_new ? PLAYLIST_COPY : PLAYLIST_CREATE, candidate);
}
```

</details>

### [`playlist_menu_overlay`](../src/screens/playlist_menu.c#L285)

The first status past initialization starts the last 500 ms of
protection. Clearing the pending flag keeps later frames from restarting
the timer while you type.

The keyboard gets the GPU after the list has finished drawing. Wait for the system to release the field before reading its characters.

<details>
<summary>Read the full function</summary>

```c
void playlist_menu_overlay(void) {
    /* Ordinary screens never call the system dialog service. */
    if (page != TYPING) return;
    int status = sceUtilityOskGetStatus();
    /* Start grace once when the keyboard is visible. An early close
     * must also release protection if no visible frame ever arrived. */
    if (starting_keyboard && status != PSP_UTILITY_DIALOG_INIT) {
        psp_status_guard(0, GUARD_KEYBOARD_READY);
        starting_keyboard = 0;
    }
    /* During initialization and shutdown just keep swapping frames. */
    if (status == PSP_UTILITY_DIALOG_VISIBLE) sceUtilityOskUpdate(1);
    /* The firmware asks us to start closing after acceptance or cancel. */
    else if (status == PSP_UTILITY_DIALOG_QUIT) sceUtilityOskShutdownStart();
    /* NONE releases the borrowed buffers. Main can inspect the name next frame. */
    else if (status == PSP_UTILITY_DIALOG_NONE) keyboard_done = 1;
}
```

</details>

### [`playlist_menu_active`](../src/screens/playlist_menu.c#L345)

An error message has no choices but still owns the buttons. This check keeps Cross from starting the row underneath.

<details>
<summary>Read the full function</summary>

```c
int playlist_menu_active(void) {
    return page != CLOSED;
}
```

</details>

### [`playlist_menu_update`](../src/screens/playlist_menu.c#L684)

Up on the first command selects Exit in one step. The one-choice
confirmation has nowhere to move. Song information uses the same
calculation for the first line in the panel. For 15 fields, Down from
9–15 returns to 1–7 instead of leaving blank space at the bottom.

In a saved mix, choice 2 opens the details. After scrolling ten lines, Back must return to choice 2. Restoring the scroll offset as the menu choice would leave no command selected.

From Now Playing open Repeat and move the cursor from row 0 to row 2.
The cursor alone changes. Cross copies 2 into the queue's repeat mode.
Circle instead returns to the parent without changing that mode. If the
queue finished in the meantime, Cross simply closes the menu.

Start on Add in a saved mix. Press Down twice for Shuffle or three times for Delete. Cross brings up Cancel. The next Down and Cross confirm the chosen edit.

<details>
<summary>Read the full function</summary>

```c
int playlist_menu_update(unsigned int actions, int row, int active) {
    /* The PSP keyboard reads the physical buttons itself. Give it a
     * quiet first frame so the Cross that chose Create cannot also
     * type a digit. A held key has no new action but is still active. */
    if (page == WAIT_RELEASE) {
        /* Keep showing the selected command until the controller settles. */
        if (active) return 0;
        open_keyboard();
        return 1;
    }
    /* Main resumes input only after the firmware releases the field.
     * A finishing key must never also open a song on the list underneath. */
    if (page == TYPING && keyboard_done) {
        keyboard_done = 0;
        accept_name();
        return 1;
    }
    /* Information is read-only. Back works even while the file is
     * opening. START dismisses both levels. Neither action edits a list. */
    if (page == READING_INFO || page == SONG_INFO) {
        /* Return to the same item command after scrolling any distance. */
        if (actions & (ACTION_BACK | ACTION_CONTEXT)) {
            page = actions & ACTION_CONTEXT ? CLOSED : ITEM_OPTIONS;
            choice = 1 + (opened_list >= -1);
            return 1;
        }
        /* Check on quiet frames too. The listener need not press a key
         * to replace Loading with the finished page or a read error. */
        if (page == READING_INFO) {
            const SongDetails *answer = file_worker_information();
            /* Until DONE the worker may still be writing these fields. */
            if (!answer) return 0;
            /* Never present a failed open as the previous file's tags. */
            if (!answer->opened) {
                page = ERROR_MESSAGE;
                message = ui.info_error;
            } else {
                /* The first visible line is the Music heading. */
                prepare_info(answer);
                page = SONG_INFO;
                choice = 0;
            }
            return 1;
        }
        int before = choice;
        /* A panel with 17 lines and 7 visible has 11 possible starting
         * lines. Wrap between 0 and 10 to avoid a half-empty last page. */
        choice = controls_list_row(actions, choice, 0, line_count - INFO_VISIBLE + 1);
        return before != choice;
    }
    /* No action can release a borrowed filename early. */
    if (page == WRITING || !actions) return 0;
    /* Capture the actual saved row once. The shortcut and every album
     * deliberately use -1, so neither can ever reach the remove call. */
    if (page == CLOSED) {
        song[0] = 0; /* A root creation must never reuse the previous song. */
        root_item = row >= 0 && row < collections.count ? row : -1;
        target = root_item >= 0 && row < collections.mixes ? row : -1;
        export_new = 0;
        /* A shortcut has its own save actions. Keep ordinary creation
         * available even when no destination file exists yet. */
        /* An empty player has no playlist commands. An empty Playlist
         * tab still permits Create even if its cursor is also -1. */
        if (row == MENU_NO_ITEM || (app_state.active_screen == AUDIO_PLAYER && !folder_queue_current()))
            page = EXIT_ONLY;
        else {
            /* A queue can be opened from the player or its shortcut. */
            page = row == -1 && folder_queue_current() ? QUEUE_OPTIONS : OPTIONS;
        }
        /* Count once so each direction has a stable last choice. */
        if (page == QUEUE_OPTIONS && app_state.active_screen == PLAYLIST)
            destinations = destination_index(-1);
        choice = 0;
        return 1;
    }
    /* START dismisses the whole menu. Back goes up one level from
     * a destination picker, with the original action still highlighted. */
    if (actions & (ACTION_BACK | ACTION_CONTEXT)) {
        /* Only a fresh Back should return to an action, never execute it. */
        if ((actions & ACTION_BACK) && page == CONFIRM_EXIT) {
            page = exit_parent;
            choice = exit_choice;
        } else if ((actions & ACTION_BACK) && page == PICK) {
            /* Go back to Add on the original folder or song. */
            page = root_item >= 0 ? OPTIONS : ITEM_OPTIONS;
            choice = 0;
        } else if ((actions & ACTION_BACK) && page == REPEAT_OPTIONS) {
            /* The highlighted mode was only a preview. Return to Repeat
             * in the same menu, even when opened through Playlist. */
            page = QUEUE_OPTIONS;
            choice = LOOP_ROW;
        } else if ((actions & ACTION_BACK) && page == DESTINATION) {
            /* Return to the same command below Shuffle, Loop and Save As. */
            page = QUEUE_OPTIONS;
            choice = REPLACE_ROW;
        } else {
            /* A confirmation or an ordinary menu closes without a write. */
            page = CLOSED;
        }
        return 1;
    }
    /* Keep just six pointers on this turn's stack. On deeper pages
     * context_rows returns zero and their own input rules take over. */
    const char *commands[6];
    int count = context_rows(commands);
    /* Move within the rows on this page only. A simultaneous Cross
     * cannot also approve the action under the new highlight. */
    if (actions & (ACTION_UP | ACTION_DOWN)) {
        int before = choice;
        int last = 0; /* Single action or message. Choices count from zero. */
        /* The first page always ends with Exit. */
        if (count) last = count - 1;
        /* A queue adds a first choice before the files and Create. */
        else if (page == PICK) last = collections.mixes + queue_row;
        /* This picker lists existing M3U8 files only. */
        else if (page == DESTINATION) last = destinations - 1;
        /* The three cursor rows use the exact order in RepeatMode. */
        else if (page == REPEAT_OPTIONS) last = REPEAT_ONE;
        /* Every destructive operation offers Cancel and one action. */
        else if (page == REPLACE_LIST || page == DELETE_LIST || page == SHUFFLE_LIST) last = 1;
        /* The helper takes an exclusive end. A lone confirmation has
         * last equal to zero, so holding either arrow leaves it alone. */
        choice = controls_list_row(actions, choice, 0, last + 1);
        return choice != before;
    }
    /* Shoulders, transport keys and Right cannot confirm an edit. */
    if (actions != ACTION_CONFIRM) return 0;
    /* controls_read reports a new press only after release. Holding
     * Cross on the first Exit cannot also accept this confirmation. */
    if (page == CONFIRM_EXIT) {
        psp_request_exit();
        return 1; /* Main will leave its loop before drawing again. */
    }
    /* Handle Exit before any shorter menu interprets this index as
     * Remove, Delete or another command that happens to be absent. */
    if (count && choice == count - 1) {
        playlist_menu_exit();
        return 1;
    }
    /* Acknowledge an error without issuing the failed operation again. */
    if (page == ERROR_MESSAGE) {
        page = CLOSED;
        return 1;
    }
    /* Add comes first, then Remove only in editable lists. Information
     * precedes Exit on a song and is never offered for a whole directory. */
    if (page == ITEM_OPTIONS && !picked.folder && choice == 1 + (opened_list >= -1)) {
        page = file_worker_inspect(song) ? READING_INFO : ERROR_MESSAGE;
        message = ui.info_error;
        return 1;
    }
    /* Remove acts on this open list alone. In particular a shortcut
     * named Walk never writes to the saved file Walk.m3u8. */
    if (page == ITEM_OPTIONS && choice == 1) {
        /* A saved list must be reread by occurrence before replacement. */
        if (opened_list >= 0) {
            target = opened_list;
            submit_edit(PLAYLIST_REMOVE, NULL);
            return 1;
        }
        int result = folder_queue_remove(occurrence);
        /* A finished queue or low RAM leaves no safe change to make. */
        if (!result) {
            message = ui.list_failed;
            page = ERROR_MESSAGE;
            return 1;
        }
        /* No successor remains. Match the natural end of a queue. */
        if (result == 2) {
            mp3_stop();
            folder_queue_clear();
            file_browser_queue_ended();
        } else {
            /* The cursor must fit even if the last visible row vanished. */
            file_browser_sync_queue();
        }
        session_remember();
        page = CLOSED;
        return 1;
    }
    /* The first press chooses Add. A second deliberate press will
     * choose a destination. Freeze the optional queue row only now. */
    if (page == ITEM_OPTIONS || (page == OPTIONS && root_item >= 0 && !choice)) {
        /* A catalog row uses its published path. Browse already copied
         * the selected item when the listener opened its action menu. */
        if (page == OPTIONS) {
            strcpy(song, collections_path(root_item));
            source_kind = target >= 0 ? CUSTOM_LIST : ALBUM_FOLDER;
        }
        queue_row = folder_queue_current() != NULL;
        page = PICK;
        return 1;
    }
    /* Both entrances refer to the live queue. Keep the same guard on
     * the Repeat picker because the last song may end while it is open. */
    if (page == QUEUE_OPTIONS || page == REPEAT_OPTIONS) {
        /* A natural ending may have cleared the queue behind this panel.
         * Never pass a stale choice to an empty player or a keyboard. */
        if (!folder_queue_current()) {
            page = CLOSED;
            return 1;
        }
        /* No decoder command is needed. A repeat changes only the next
         * natural ending. A shuffle moves the current song to row one. */
        if (page == REPEAT_OPTIONS || choice <= LOOP_ROW) {
            /* Both menus start the cursor on the active mode. This press
             * opens the picker, so it must not also apply the selection. */
            if (page == QUEUE_OPTIONS && choice == LOOP_ROW) {
                page = REPEAT_OPTIONS;
                choice = app_state.repeat;
                return 1;
            }
            /* Cursor bounds above restrict the conversion to the three
             * modes. The current decoder keeps running through the edit. */
            if (page == REPEAT_OPTIONS) {
                app_state.repeat = (RepeatMode)choice;
            } else if (app_state.queue.count < 2 || !folder_queue_shuffle(sceKernelGetSystemTimeLow())) {
                /* A missing private copy leaves the old order in use. */
                message = app_state.queue.count < 2 ? ui.shuffle_short : ui.list_failed;
                page = ERROR_MESSAGE;
                return 1;
            } else {
                /* A shortcut open behind Now Playing must follow the new row. */
                file_browser_sync_queue();
            }
            /* Remember this edit even when the restored song is silent.
             * Only a normal application exit writes its bookmark. */
            session_remember();
            page = CLOSED;
            return 1;
        }
        /* Keep selection and destructive confirmation on separate presses. */
        if (destinations && choice == REPLACE_ROW) {
            choice = 0;
            page = DESTINATION;
            return 1;
        }
        export_new = choice == SAVE_ROW;
        suggest_name();
        page = WAIT_RELEASE;
        return 0;
    }
    /* Remember the exact file before resetting the highlight to Cancel. */
    if (page == DESTINATION) {
        target = destination_index(choice);
        choice = 0;
        page = REPLACE_LIST;
        return 1;
    }
    /* Cancel returns to the list without opening any file. */
    if (page == REPLACE_LIST || page == SHUFFLE_LIST) {
        /* Only moving off Cancel allows a write. Shuffle reads the named
         * file itself. Replace takes a copy of the independent queue. */
        if (choice) submit_edit(page == SHUFFLE_LIST ? PLAYLIST_SHUFFLE : PLAYLIST_REPLACE, NULL);
        else {
            /* Cancel closes the panel without reserving a name. */
            page = CLOSED;
        }
        return 1;
    }
    /* This choice always edits the playing copy, even if the songs
     * originally came from one of the saved files shown just below. */
    if (page == PICK && queue_row && !choice) {
        /* The worker must first collect a group's songs. A single song
         * already has everything needed for the immediate RAM edit. */
        if (source_kind != BROWSE_FOLDER) {
            submit_edit(PLAYLIST_EXTEND, NULL);
            return 1;
        }
        int result = folder_queue_add_local(song, &picked);
        /* Remember the edited order even on a silent startup. The
         * session will write only when the listener exits normally. */
        if (result == 1) {
            file_browser_sync_queue();
            session_remember();
            page = CLOSED;
        } else {
            /* The queue may have ended or run out of room. */
            message = result == -3 ? ui.list_full : ui.list_failed;
            page = ERROR_MESSAGE;
        }
        return 1;
    }
    /* Subtracting the optional shortcut maps display row 1 back to
     * mix zero. Only the last row falls through to the keyboard. */
    if (page == PICK && choice - queue_row < collections.mixes) {
        target = choice - queue_row;
        submit_edit(PLAYLIST_APPEND, NULL);
        return 1;
    }
    /* The last destination creates a populated mix. A root Create
     * always starts empty, even after backing out of a group picker. */
    if (page == OPTIONS || page == PICK) {
        /* Only saved files have a third or fourth action. Clear any
         * previous Add source and start the confirmation on Cancel. */
        if (page == OPTIONS && target >= 0 && choice >= 2) {
            song[0] = 0;
            page = choice == 2 ? SHUFFLE_LIST : DELETE_LIST;
            choice = 0;
            return 1;
        }
        /* Clear a previous source for empty creation. Otherwise retain
         * its name, but release the old destination index. */
        if (page == OPTIONS) song[0] = 0;
        target = -1;
        suggest_name();
        page = WAIT_RELEASE;
        return 0;
    }
    /* A second Cross on Cancel does nothing to the card. Only a
     * deliberate move to Delete allows us to submit the captured row. */
    if (page == DELETE_LIST && choice) submit_edit(PLAYLIST_DELETE, NULL);
    else {
        /* This also releases the input lock on an ordinary cancellation. */
        page = CLOSED;
    }
    return 1;
}
```

</details>

### [`playlist_menu_finish`](../src/screens/playlist_menu.c#L1014)

The worker can reject a duplicate. Only the proposed name is released on that path. The original playlist and highlight survive.

<details>
<summary>Read the full function</summary>

```c
int playlist_menu_finish(int result, int row) {
    /* The worker has released the group. A successful RAM addition
     * takes ownership only of the transferred parent strings. */
    if (operation == PLAYLIST_EXTEND && result == 1) {
        result = folder_queue_extend(group);
        /* Remember only a complete transfer, never a half-filled queue. */
        if (result == 1) {
            file_browser_sync_queue();
            session_remember();
        }
    }
    /* Release temporary rows after both successful and failed scans. */
    if (group) {
        /* Every owned directory is freed once. Transferred slots are NULL. */
        for (int i = 0; i < group->count; ++i) free(group->parents[i]);
        free(group);
        group = NULL;
    }
    /* No catalog name changed when the destination was Now Playing. */
    if (operation == PLAYLIST_EXTEND && result == 1) {
        page = CLOSED;
        return row;
    }
    /* The worker closed the file before handing the path back to us. */
    if (result == 1) {
        /* Reopen only a matching saved list. Its scan uses a different
         * slot if the original rows still supply Now Playing. */
        if (operation == PLAYLIST_APPEND || operation == PLAYLIST_REPLACE ||
            operation == PLAYLIST_REMOVE || operation == PLAYLIST_SHUFFLE) {
            file_browser_refresh_mix(collections_path(target));
        } else {
            /* Creation or deletion moves names. Inserting at 0 moves
             * album 2 to 3. Preserve the shortcut's special index -1. */
            int changed = collections_commit(reserved, target);
            row = song[0] ? row + (changed <= row) : changed;
        }
        page = CLOSED;
    } else {
        /* A collision deserves a more useful message than a card failure. */
        free(reserved);
        message = result == -5 ? ui.shuffle_short : result == -4 ? ui.empty_folder : result == -3 ? ui.list_full :
                  result == -2 ? ui.list_duplicate : ui.list_failed;
        page = ERROR_MESSAGE;
    }
    reserved = NULL;
    return row;
}
```

</details>

### [`playlist_menu_render`](../src/screens/playlist_menu.c#L1075)

Seven detail lines and six action slots share the same panel. The detail branch advances y and skips the action drawing code. Without that skip, the seventh line would read past the six pointers.

The Repeat picker uses the same three row numbers as the queue.
Index 2 draws Repeat song in both menus. It points to Repetir canción
when the Spanish dictionary is active.

Count the choices on an album and on a saved mix. Shuffle and Delete add two rows of 24 pixels. Centering the taller panel moves its top up by 24.

<details>
<summary>Read the full function</summary>

```c
void playlist_menu_render(void) {
    /* The native keyboard supplies its own foreground. */
    if (page == CLOSED || page == TYPING) return;
    unsigned int ink = theme_colors[COLOR_BROWSE_INK];
    unsigned int muted = theme_colors[COLOR_BROWSE_MUTED];
    unsigned int blue = theme_colors[COLOR_BROWSE_ACCENT];
    unsigned int paper = theme_colors[COLOR_PLAYER_EMPTY];
    unsigned int selected = theme_colors[COLOR_BROWSE_SELECTED];
    const char *title = page == ERROR_MESSAGE && message == ui.info_error ? ui.song_info : ui.options;
    enum { VISIBLE = 6 }; /* 56 + 6 x 24 = 200 of 272 pixels. */
    const char *rows[VISIBLE] = {ui.create_list, ui.delete_list};
    char labels[VISIBLE][41]; /* 40 cells x 7 pixels fit the 288-pixel text area. */
    int first = 0; /* Absolute index of the first visible choice. */
    int count = target < 0 ? 1 : 2;
    char caption[44] = ""; /* 43 seven-pixel cells fit inside the 328-pixel panel. */
    const char *note = NULL;
    /* Use exactly the choices that the cursor can reach. Even an
     * empty player can open a one-line menu without a queue. */
    int commands = context_rows(rows);
    /* A positive count identifies a first-level menu. */
    if (commands) {
        count = commands;
        /* Use the title of the screen that supplied these commands. */
        if (page == ITEM_OPTIONS && !picked.folder) title = ui.song_options;
        /* Both queue shortcuts use the Now Playing title. */
        else if (page == QUEUE_OPTIONS) title = ui.now_playing;
        /* Exit alone needs a title that also works in Settings. */
        else if (page == EXIT_ONLY) title = ui.menu;
    } else if (page == CONFIRM_EXIT) {
        /* The footer already shows Back. Only Exit needs a row. */
        title = ui.exit_question;
        rows[0] = ui.exit;
        count = 1;
    } else if (page == REPEAT_OPTIONS) {
        /* Using the mode as the row index keeps the two menus identical.
         * For example, the third line at index 2 always repeats one song. */
        title = ui.repeat;
        rows[REPEAT_OFF] = ui.loop_off;
        rows[REPEAT_PLAYLIST] = ui.loop_on;
        rows[REPEAT_ONE] = ui.loop_one;
        count = REPEAT_ONE + 1;
    } else if (page == PICK || page == DESTINATION) {
        /* Both pickers share the scrolling panel, but only one adds a song. */
        title = page == PICK ? ui.add_to_list : ui.save_existing;
        count = page == PICK ? queue_row + collections.mixes + 1 : destinations;
        /* The last visible choice has offset five. Choice six needs first one. */
        if (count > VISIBLE) count = VISIBLE;
        /* Only scroll once the selection would fall below the last slot. */
        if (choice >= VISIBLE) first = choice - VISIBLE + 1;
        /* Borrow only the names visible in this frame. No reads from the card. */
        for (int i = 0; i < count; ++i) {
            int index = page == PICK ? first + i - queue_row : destination_index(first + i);
            /* A negative index is the single shortcut above all names. */
            if (index < 0) {
                rows[i] = ui.now_playing;
                continue;
            }
            /* Create has no path to look up in the catalog. */
            if (index == collections.mixes) {
                rows[i] = ui.create_list;
                continue;
            }
            const char *file = strrchr(collections_path(index), '/') + 1;
            size_t length = strlen(file);
            /* Keep the suffix even when a long stem needs shortening. */
            if (length > 40) snprintf(labels[i], sizeof(labels[i]), "%.18s...%s", file, file + length - 19);
            else {
                /* The full name and the final zero fit this row. */
                strcpy(labels[i], file);
            }
            rows[i] = labels[i];
        }
    } else if (page == DELETE_LIST || page == REPLACE_LIST || page == SHUFFLE_LIST) {
        /* Show the real suffix so Mix.m3u and Mix.m3u8 remain distinct. */
        title = page == REPLACE_LIST ? ui.replace_list : ui.delete_list;
        const char *file = strrchr(collections_path(target), '/') + 1;
        size_t length = strlen(file);
        /* Preserve both ends when a long filename exceeds the panel. */
        if (length > 43) snprintf(caption, sizeof(caption), "%.20s...%s", file, file + length - 20);
        else {
            /* The length check above also leaves room for the terminator. */
            strcpy(caption, file);
        }
        rows[0] = ui.cancel;
        rows[1] = page == REPLACE_LIST ? ui.replace_action : ui.delete_file;
        note = page == REPLACE_LIST ? ui.replace_note : ui.list_safe;
        /* A saved shuffle is permanent. Show the file and state that
         * the current playback order stays independent. */
        if (page == SHUFFLE_LIST) {
            title = ui.shuffle_list;
            rows[1] = ui.shuffle;
            note = ui.shuffle_note;
        }
    } else if (page == SONG_INFO || page == READING_INFO) {
        /* The information body has its own rows, independent of the six
         * choice pointers above. Loading uses one ordinary message strip. */
        title = ui.song_info;
        count = line_count < INFO_VISIBLE ? line_count : INFO_VISIBLE;
        /* A pending answer has no visible fields yet. */
        if (page == READING_INFO) {
            /* Never show stale lines while the worker is still busy. */
            count = 0;
            note = ui.loading;
        }
    } else if (page == ERROR_MESSAGE || page == WRITING) {
        /* There are no selectable rows while the worker owns the path. */
        count = 0;
        note = page == WRITING ? ui.list_busy : message;
    }
    /* Center at (240,136). The title uses 28 pixels, each optional
     * detail 24, each choice 24 and the key legend another 28.
     *
     *   x 76           90                       388        404
     *     +------------------------------------------------+
     *     | title                                          |
     *     | optional filename, then a separate note if any |
     *     | up to six choices or seven information lines                     |
     *     |   Cross choose              Circle back        |
     *     +------------------------------------------------+
     */
    int height = 56 + (caption[0] ? 24 : 0) + (note ? 24 : 0) + 24 * count;
    int top = (272 - height) / 2;
    /* The whole tab dims first. The smaller shadow starts two pixels
     * to the right and three below the panel. Each theme supplies both
     * the color and opacity for these two layers in its palette. */
    framebuffer_fill_rect(0, 0, 480, 272, theme_colors[COLOR_MENU_DIM]);
    framebuffer_fill_rect(78, top + 3, 328, height, theme_colors[COLOR_MENU_SHADOW]);
    /* The 328-pixel strips meet edge to edge. Only a missing menu
     * sheet needs a solid panel under the labels and a two-pixel rule. */
    int themed = framebuffer_background(BACKGROUND_MENU_HEADER, 76, top);
    if (!themed) {
        /* Keep the menu readable even with a missing or truncated sheet. */
        framebuffer_fill_rect(76, top, 328, height, paper);
        framebuffer_fill_rect(76, top, 328, 2, blue);
    }
    framebuffer_text(90, top + 11, title, ink);
    /* The range at the right tells the listener when more text follows. */
    if (page == SONG_INFO) {
        char range[24];
        snprintf(range, sizeof(range), "%d-%d/%d", choice + 1, choice + count, line_count);
        framebuffer_text(390 - 7 * (int)strlen(range), top + 11, range, muted);
    }
    int y = top + 28;
    /* Each optional line moves the next element down one line. */
    if (caption[0]) {
        /* Detail lines share a strip but keep their own text colors. */
        if (themed) framebuffer_background(BACKGROUND_MENU_DETAIL, 76, y);
        framebuffer_text(90, y + 5, caption, ink);
        y += 24;
    }
    /* This line reassures the listener about songs or reports an error. */
    if (note) {
        /* Detail lines share a strip but keep their own text colors. */
        if (themed) framebuffer_background(BACKGROUND_MENU_DETAIL, 76, y);
        framebuffer_text(90, y + 5, note, muted);
        y += 24;
    }
    /* Each choice occupies the same width. Highlight only the row
     * that a fresh Cross would activate on this page. */
    for (int i = 0; i < count; ++i) {
        /* A heading borrows the theme's detail strip. Each ordinary
         * line has a muted label and an ink value, with no highlight. */
        if (page == SONG_INFO) {
            int index = choice + i;
            int heading = !lines[index].value[0];
            /* With no theme sheet, keep the panel's paper underneath. */
            if (themed) framebuffer_background(heading ? BACKGROUND_MENU_DETAIL : BACKGROUND_MENU_NORMAL, 76, y);
            /* A wrapped value has its label only on the first line. */
            if (lines[index].label) framebuffer_text(90, y + 8, lines[index].label, heading ? blue : muted);
            framebuffer_music(209, y + 8, lines[index].value, INFO_WIDTH, ink, 0);
            y += 24;
            /* Do not index the six choice slots with the seventh line. */
            continue;
        }
        /* The normal and selected images can differ in every pixel. */
        if (themed) {
            ThemeBackground row = choice == first + i ? BACKGROUND_MENU_SELECTED : BACKGROUND_MENU_NORMAL;
            framebuffer_background(row, 76, y);
        } else if (choice == first + i) {
            /* The fallback panel already supplies all the unselected white rows. */
            framebuffer_fill_rect(84, y, 312, 24, blue);
        }
        framebuffer_text(90, y + 8, rows[i], choice == first + i ? selected : ink);
        y += 24;
    }
    /* The last 28 pixels sit behind the buttons even while saving. */
    if (themed) framebuffer_background(BACKGROUND_MENU_FOOTER, 76, y);
    /* Only advertise actions that can be taken immediately. */
    if (page == SONG_INFO) {
        framebuffer_button(NAV_UP, 100, y + 14);
        framebuffer_button(NAV_DOWN, 120, y + 14);
        framebuffer_text(137, y + 10, ui.info_scroll, muted);
    } else if (count) {
        /* Other pages offer Confirm when they have a choice. */
        framebuffer_button(NAV_CONFIRM, 102, y + 14);
        framebuffer_text(117, y + 10, ui.list_choose, muted);
    }
    /* The pending file operation cannot be cancelled halfway through. */
    if (page != WRITING) {
        framebuffer_button(NAV_BACK, 286, y + 14);
        framebuffer_text(301, y + 10, ui.back, muted);
    }
}
```

</details>

### [`collections_path`](../src/files/collections.c#L576)

With two mixes, row 2 maps to album slot 0. The first mix occupies slot 1022. Both groups reuse the same array.

<details>
<summary>Read the full function</summary>

```c
const char *collections_path(int row) {
    int first = COLLECTION_LIMIT - collections.mixes;
    return collections.paths[row < collections.mixes ? first + row : row - collections.mixes];
}
```

</details>

### [`collections_reserve`](../src/files/collections.c#L591)

Set aside the filename before asking for a write. A full catalog therefore cannot create an invisible file.

<details>
<summary>Read the full function</summary>

```c
char *collections_reserve(const char *name) {
    /* Without a scanned root there is no known destination. An existing
     * mix may use the final slot or the remaining path budget. */
    if (!collections.root || collections.count == COLLECTION_LIMIT ||
        !*name || name[0] == '.' || strpbrk(name, "/\\:*?\"<>|")) return NULL;
    /* sizeof includes the final zero. One slash joins root and stem. */
    size_t bytes = strlen(collections.root) + strlen(name) + sizeof("/.m3u8");
    /* Reject a long name intact, never cut it to match a different file. */
    if (bytes > MUSIC_PATH_SIZE || bytes > PATH_BUDGET - used) return NULL;
    char *path = malloc(bytes);
    /* Only the successful edit below charges this allocation to the catalog. */
    if (path) snprintf(path, bytes, "%s/%s.m3u8", collections.root, name);
    return path;
}
```

</details>

### [`collections_commit`](../src/files/collections.c#L617)

Insert B between A and C. Only A slides left. The artwork worker can still use every original album slot.

<details>
<summary>Read the full function</summary>

```c
int collections_commit(char *path, int row) {
    const char **mixes = collections.paths + COLLECTION_LIMIT - collections.mixes;
    /* A new file belongs in name order, even if the menu opened on an album. */
    if (path) {
        const char *name = path;
        row = 0;
        /* Count the existing names that sort before this file. The
         * first larger name and every later pointer stay where they are. */
        while (row < collections.mixes && compare_collection(&mixes[row], &name) < 0)
            ++row;
        /* The free slot just before the old group becomes its new
         * start. At row zero nothing moves and we fill that slot. */
        const char **first = mixes - 1;
        memmove(first, mixes, row * sizeof(*mixes));
        first[row] = path;
        used += strlen(path) + 1;
        ++collections.mixes;
        ++collections.count;
        return row;
    }
    /* Only the saved list owned this name. Any active queue already
     * copied its filename and song paths before the menu opened. */
    used -= strlen(mixes[row]) + 1;
    free((void *)mixes[row]);
    memmove(mixes + 1, mixes, row * sizeof(*mixes));
    --collections.mixes;
    --collections.count;
    /* Prefer the successor, or step back when the last row went away. */
    return row < collections.count ? row : collections.count - 1;
}
```

</details>

### [`write_playlist`](../src/files/file_worker.c#L389)

A new file gets eight bytes including the newline. A short write closes the file and removes the incomplete creation.

<details>
<summary>Read the full function</summary>

```c
static int write_playlist(void) {
    /* The menu accepts only discovered mix paths for deletion. A folder
     * or the Now Playing shortcut can never provide this request. */
    if (edit.kind == PLAYLIST_DELETE) return sceIoRemove(edit.path) == 0 ? 1 : -1;
    /* A whole folder or mix gets its own short-lived scan. Read it
     * completely before opening the destination, even for A into A. */
    if (edit.group) {
        scan_folder(edit.group, NULL);
        /* Reject read errors and partial albums instead of saving a prefix. */
        if (edit.group->notice != FOLDER_OK) return -1;
        /* The 129th song would disappear after saving. Reject the group. */
        if (edit.group->truncated) return -3;
        /* No playable files means no insertion and no empty creation. */
        if (!edit.group->count) return -4;
        /* Existing files keep their bytes before the new entries. A
         * fresh name gets a header. Neither case touches playback. */
        if (edit.kind != PLAYLIST_EXTEND) {
            return collections_export(edit);
        }
        /* A private queue has no later browser scan. Read its labels
         * in groups of eight without advancing either tab's cursor. */
        for (int start = 0; start < edit.group->count; start += BADGE_GROUP) {
            read_badges(edit.group, start);
            /* Copy only slots filled by this pass, including a short tail. */
            for (int i = 0; i < BADGE_GROUP && start + i < edit.group->count; ++i) {
                MusicEntry *entry = &edit.group->entries[start + i];
                entry->format = badges[i].format;
                entry->mono = badges[i].mono;
                entry->rate = badges[i].rate;
            }
        }
        /* Main owns the actual queue and can now accept or reject the group. */
        return 1;
    }
    /* Finish an append here, away from the cleanup for new files below. */
    if (edit.kind == PLAYLIST_APPEND) return collections_append(edit.path, edit.song);
    /* Export builds a separate replacement before touching an old file. */
    if (edit.kind == PLAYLIST_COPY || edit.kind == PLAYLIST_REPLACE ||
        edit.kind == PLAYLIST_REMOVE || edit.kind == PLAYLIST_SHUFFLE)
        return collections_export(edit);
    SceIoStat info = {0};
    /* Some emulators do not enforce exclusive creation. Never truncate
     * an existing file, including a name missing from a full index. */
    if (sceIoGetstat(edit.path, &info) >= 0) return -2;
    /* EXCL asks the driver to reject a competing creation. No TRUNC
     * flag is used. The new file accepts only this one header write. */
    int fd = sceIoOpen(edit.path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_EXCL, 0666);
    /* No file belongs to this request on an open failure. */
    if (fd < 0) return -1;
    static const char header[] = "#EXTM3U\n";
    int bytes = sizeof(header) - 1; /* Leave the C terminator out of the file. */
    int written = sceIoWrite(fd, header, bytes);
    /* Close even after a short write. Only our newly created file may
     * need removing when the Memory Stick runs out of space. The final
     * check runs only if the header is safely closed and a first song
     * was requested. A failed first entry must not leave an empty mix. */
    if (sceIoClose(fd) < 0 || written != bytes ||
        (edit.song && collections_append(edit.path, edit.song) != 1)) {
        sceIoRemove(edit.path);
        return -1;
    }
    return 1;
}
```

</details>

### [`file_worker_edit`](../src/files/file_worker.c#L652)

The path stays alive until the worker replies. A second operation cannot take its place while the card is busy.

<details>
<summary>Read the full function</summary>

```c
int file_worker_edit(PlaylistRequest request) {
    /* Never replace a command already promised to the listener. */
    if (thread < 0 || edit.path || !request.path) return 0;
    PlaylistEdit kind = request.kind;
    /* A single removal must identify a song, even with a valid filename. */
    if (kind == PLAYLIST_REMOVE && (!request.song || request.row < 0)) return 0;
    /* Appending an empty request could otherwise create a blank line. */
    if (kind == PLAYLIST_APPEND && !request.song && !request.group) return 0;
    /* A RAM addition needs scratch space. Other commands must not
     * accidentally treat that scratch space as a list to export. */
    if ((!request.group && kind == PLAYLIST_EXTEND) ||
        (request.group && kind != PLAYLIST_EXTEND && kind != PLAYLIST_CREATE && kind != PLAYLIST_APPEND)) return 0;
    /* The last song could have ended while the keyboard was open. */
    if ((kind == PLAYLIST_COPY || kind == PLAYLIST_REPLACE) && !request.queue) return 0;
    edit = request;
    /* A long checksum or image read can resume after the playlist edit. */
    if (active == FILE_ART || active == FILE_THEME || active == FILE_LIBRARY || active == FILE_VERIFY) atomic_store(&cancelled, 1);
    return 1;
}
```

</details>

### [`file_browser_edit_done`](../src/screens/file_browser_screen.c#L970)

Deleting the last mix may remove both headings. Fit the highlight using the new line numbers before drawing again.

<details>
<summary>Read the full function</summary>

```c
void file_browser_edit_done(int result) {
    collection_row = playlist_menu_finish(result, collection_row);
    /* Recompute from the top only after the set of rows changed. */
    if (result == 1) {
        collection_first = 0;
        update_collections(0);
    }
}
```

</details>

### [`file_browser_idle_allowed`](../src/screens/file_browser_screen.c#L242)

Leave an album open in Browse, then switch to the Playlist root. Only the visible tab can say whether the listener is inside a list.

<details>
<summary>Read the full function</summary>

```c
int file_browser_idle_allowed(void) {
    /* A saved mix may live directly under MUSIC. The inside flag tells
     * us whether the listener actually opened it, regardless of path. */
    if (app_state.active_screen == PLAYLIST)
        return inside && songs.listing && songs.notice == FOLDER_OK;
    /* Check each supported music location. A relative path is possible
     * in development. A scan in progress or a warning needs to stay put. */
    return app_state.active_screen == FILE_BROWSER && browser.listing &&
           browser.notice == FOLDER_OK && strcmp(folder, MUSIC_ROOT) &&
           strcmp(folder, PSP_MUSIC_ROOT) && strcmp(folder, "MUSIC");
}
```

</details>

### [`playlist_menu_typing`](../src/screens/playlist_menu.c#L358)

The PSP draws white keys over the frame. Give it a dark surface every turn, even when no keys are pressed. After shutdown the next player reading belongs to the menu.

<details>
<summary>Read the full function</summary>

```c
int playlist_menu_typing(void) {
    return page == TYPING && !keyboard_done;
}
```

</details>

### [`submit_edit`](../src/screens/playlist_menu.c#L181)

Jazz must have a catalog slot before the worker creates a file. Delete uses an existing slot, so the menu lends its path until the worker replies.

<details>
<summary>Read the full function</summary>

```c
static void submit_edit(PlaylistEdit edit, const char *name) {
    operation = edit;
    /* An existing mix uses the exact saved path. The new name, if any, is
     * copied before the temporary keyboard answer goes out of scope. */
    reserved = name ? collections_reserve(name) : NULL;
    /* An addition to Now Playing has a source but no destination file. */
    const char *path = name ? reserved : edit == PLAYLIST_EXTEND ? song : collections_path(target);
    int bulk = song[0] && source_kind != BROWSE_FOLDER;
    /* Defer allocation until the destination is confirmed. Even a
     * cancelled keyboard therefore costs no 128-song list. */
    if (bulk) {
        group = calloc(1, sizeof(*group));
        /* Keep this source independent of the destination filename. */
        if (group) {
            group->kind = source_kind;
            strcpy(group->path, song);
        }
    }
    /* If allocation failed or the worker is unavailable, nobody else
     * owns the new path. free(NULL) also handles the deletion case. */
    const MusicFolder *queue = edit == PLAYLIST_COPY || edit == PLAYLIST_REPLACE
                               ? folder_queue_current() : NULL;
    /* No list can be reused while this modal waits for the reply. */
    const char *single = song[0] && !bulk ? song : NULL;
    PlaylistRequest request = {.kind = edit, .path = path, .song = single,
                               .queue = queue, .group = group, .row = occurrence};
    /* Use the confirmation time for a fresh draw. No other worker
     * shares this seed, even if the user later shuffles the RAM queue. */
    if (edit == PLAYLIST_SHUFFLE) request.seed = sceKernelGetSystemTimeLow();
    /* A rejected command has no worker to release its storage. */
    if (!path || (bulk && !group) || !file_worker_edit(request)) {
        free(group); /* An unsubmitted group has no allocated parent paths. */
        group = NULL;
        free(reserved);
        reserved = NULL;
        message = ui.list_failed;
        page = ERROR_MESSAGE;
        return;
    }
    page = WRITING;
}
```

</details>

### [`next_mix_song`](../src/files/collections.c#L718)

Count the same songs that the screen can open. A missing file can take a line in the text but takes no numbered row.

<details>
<summary>Read the full function</summary>

```c
static AudioFormat next_mix_song(FILE *file, const char *mix, char *path,
                                 const atomic_uint *cancelled, int *separator, long *offset) {
    char line[MP3_PATH_SIZE + 12]; /* Include item001=, CRLF and the final zero. */
    long metadata = -1; /* Only the preceding EXTINF belongs to a removed path. */
    /* fgets consumes a line or fills the buffer. Stop on EOF or cancellation. */
    while (!atomic_load_explicit(cancelled, memory_order_relaxed) && fgets(line, sizeof(line), file)) {
        /* Discard the tail of an oversized line so it cannot become another song. */
        if (!strchr(line, '\n') && !feof(file)) {
            metadata = -1; /* Never associate the previous tag with a later song. */
            int ch;
            /* Consume through the next newline or the end of the file. */
            do { ch = fgetc(file); } while (ch != '\n' && ch != EOF && !atomic_load(cancelled));
            *separator = ch != '\n';
            continue;
        }
        /* Removal and shuffle need byte positions. Keep a UTF-8 marker
         * at the beginning of the file even when deleting row one. */
        if (offset) {
            long end = ftell(file);
            /* A non-seekable input cannot safely be rewritten. */
            if (end < 0) return 0;
            long begin = end - (long)strlen(line);
            int bom = !strncmp(line, "\xef\xbb\xbf", 3) ? 3 : 0;
            *offset = metadata >= 0 ? metadata : begin + bom;
            metadata = !strncmp(line + bom, "#EXTINF:", 8) ? begin + bom : -1;
        }
        /* Before stripping line endings, remember if the next entry needs
         * a separator. This includes a final comment or missing song. */
        *separator = strchr(line, '\n') == NULL;
        line[strcspn(line, "\r\n")] = 0;
        /* UTF-8 writers can mark their first line with three extra bytes. */
        char *song = line + (!strncmp(line, "\xef\xbb\xbf", 3) ? 3 : 0);
        /* A saved session stores absolute local names under item001,
         * item002 and so on. Ignore every other key, including path=. */
        if (!mix) {
            /* Skip malformed keys and paths outside the music directory. */
            if (strncmp(song, "item", 4) || strspn(song + 4, "0123456789") != 3 ||
                song[7] != '=' || !session_music_path(song + 8)) continue;
            strcpy(path, song + 8);
        } else {
            /* Skip empty lines, #EXTINF metadata and unsupported locations. */
            if (!*song || *song == '#' || !resolve_song(path, mix, song)) continue;
        }
        char *name = strrchr(path, '/') + 1;
        AudioFormat format = audio_format(name);
        SceIoStat stat = {0};
        /* Only a real file with a supported suffix can advance the queue. */
        if (!format || strlen(name) >= TRACK_NAME_SIZE || sceIoGetstat(path, &stat) < 0 ||
            FIO_S_ISDIR(stat.st_mode) || FIO_SO_ISDIR(stat.st_attr)) continue;
        /* Leave the slash intact so the caller can split the full path. */
        return format;
    }
    /* Callers inspect ferror separately before treating this as a clean end. */
    return 0;
}
```

</details>

### [`collections_append`](../src/files/collections.c#L826)

Save Eve/B.mp3 into Mixes/Walk.m3u. One slash in Mixes/Walk.m3u contributes one parent step, so the player writes ../Eve/B.mp3. A second save adds a second line.

<details>
<summary>Read the full function</summary>

```c
int collections_append(const char *mix, const char *song) {
    FILE *file = fopen(mix, "r+b");
    /* A missing destination must stay missing until explicitly recreated. */
    if (!file) return -1;
    /* Reuse the path scratch space after counting. The two spare bytes
     * outside the usual path budget hold the optional and final newlines.
     *
     * [optional LF][../ ... /filename][LF]   bytes written = end
     * 0                                       end is the first unused byte
     */
    char line[MUSIC_PATH_SIZE + 2];
    int separator = 0, count = 0; /* An empty mix needs no leading newline. */
    atomic_uint keep_reading = 0; /* A confirmed save must finish even on a skip. */
    int result = -1; /* Every unsuccessful path closes the file below. */
    /* Stop as soon as the visible queue is full, or after its final line. */
    while (count < FOLDER_CAPACITY && next_mix_song(file, mix, line, &keep_reading, &separator, NULL))
        ++count;
    /* Do not write a line the listener cannot reach in the reopened list. */
    if (count == FOLDER_CAPACITY) {
        result = -3;
        goto close_file;
    }
    /* Switching from reads to writes requires positioning the stream.
     * An unreadable tail is never permission to overwrite it. */
    if (ferror(file) || fseek(file, 0, SEEK_END) != 0) goto close_file;
    int bytes = format_mix_line(line, mix, song, separator);
    /* A formatted line already includes any required separator. A
     * short write cannot count as a complete new song. */
    if (bytes > 0 && fwrite(line, 1, bytes, file) == (size_t)bytes) result = 1;
close_file:
    /* Buffered writes may first report an error on close. Keep the old
     * playlist even on a short write, which can leave an incomplete tail. */
    return fclose(file) == 0 ? result : -1;
}
```

</details>

### [`playlist_menu_song`](../src/screens/playlist_menu.c#L314)

Highlight B.mp3 from a mix while A.mp3 plays. The menu copies B’s full path immediately. Even if A ends while you decide, Cross still saves B.

<details>
<summary>Read the full function</summary>

```c
int playlist_menu_song(const MusicFolder *listing, int row, int source) {
    const MusicEntry *entry = &listing->entries[row];
    /* During startup the worker may still
     * be moving the names that will become the destination choices. */
    if (!collections_ready()) return 0;
    const char *parent = listing->parents[row] ? listing->parents[row] : listing->path;
    int bytes = snprintf(song, sizeof(song), "%s/%s", parent, entry->name);
    /* Never let a shortened path add a different file. */
    if (bytes < 0 || (size_t)bytes >= sizeof(song)) {
        message = ui.list_failed;
        page = ERROR_MESSAGE;
        return 1;
    }
    opened_list = source;
    occurrence = row - listing->directories; /* A shortcut may hide directory rows. */
    root_item = -1; /* A Browse folder has no catalog actions. */
    source_kind = entry->folder ? ALBUM_FOLDER : BROWSE_FOLDER;
    export_new = 0;
    picked = *entry; /* A queue can finish while the menu is open. */
    choice = 0;
    target = -1;
    page = ITEM_OPTIONS;
    return 1;
}
```

</details>

### [`private_order`](../src/audio/folder_queue.c#L461)

Start with a directory and two songs. The first edit copies only the two songs into separate storage. The second edit can use it directly.

<details>
<summary>Read the full function</summary>

```c
static int private_order(void) {
    /* The last song may have ended while the destination menu was open. */
    if (!order) return 0;
    /* A second edit already has the correct private order. */
    if (order == personal) return 1;
    /* A restored snapshot may still be receiving badge reads. Copy
     * from its visible rows instead of changing a worker's list size. */
    if (!personal) personal = calloc(1, sizeof(*personal));
    /* A failed allocation leaves playback on the original order. */
    if (!personal) return 0;
    /* Retire each parent left by an earlier edited queue. A failed
     * copy below also leaves an exact count for this cleanup. */
    for (int i = 0; i < personal->count; ++i) free(personal->parents[i]);
    personal->count = 0;
    personal->kind = RAM_QUEUE;
    strcpy(personal->path, order->path);
    /* Each source song fills the next free slot. Skip directory rows
     * and stop before the first unused entry in the original list. */
    for (int i = order->directories; i < order->count; ++i) {
        const char *parent = order->parents[i] ? order->parents[i] : order->path;
        int row = personal->count;
        personal->parents[row] = malloc(strlen(parent) + 1);
        /* Publish nothing until every song can be replayed by full path. */
        if (!personal->parents[row]) return 0;
        strcpy(personal->parents[row], parent);
        personal->entries[row] = order->entries[i];
        ++personal->count;
    }
    /* The same position now points at the same file in private storage. */
    order = personal;
    return 1;
}
```

</details>

### [`folder_queue_add_local`](../src/audio/folder_queue.c#L504)

Starting at song 2 of 2, append a track from Live. The total becomes 3 but the current song and its elapsed time stay the same.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_add_local(const char *path, const MusicEntry *entry) {
    /* Count songs only. A folder row never uses an editable slot. */
    if (app_state.queue.count >= FOLDER_CAPACITY) return -3;
    size_t length = strrchr(path, '/') - path;
    char *parent = malloc(length + 1);
    /* Release the proposed path on any failure, including the first
     * private copy. There is no worker or card write to wait for. */
    if (!parent || !private_order()) {
        free(parent);
        return -1;
    }
    memcpy(parent, path, length);
    parent[length] = 0;
    int row = personal->count;
    personal->parents[row] = parent;
    personal->entries[row] = *entry;
    app_state.queue.count = ++personal->count;
    /* Only the upper limit changed. Neither Play nor Next has run. */
    return 1;
}
```

</details>

### [`destination_index`](../src/screens/playlist_menu.c#L371)

If A.m3u comes first, B.m3u8 is still choice zero for Replace. The returned index points to B.

<details>
<summary>Read the full function</summary>

```c
static int destination_index(int wanted) {
    int count = 0;
    /* Only real saved mixes occupy the first part of the catalog.
     * Test the actual suffix, including names in nested folders. */
    for (int i = 0; i < collections.mixes; ++i) {
        /* A legacy M3U still accepts individual songs but not replacement. */
        if (strcasecmp(strrchr(collections_path(i), '.'), ".m3u8")) continue;
        /* Count mode uses -1, so this early return is lookup only. */
        if (count == wanted) return i;
        ++count;
    }
    /* The menu uses this count to keep all later lookups in bounds. */
    return count;
}
```

</details>

### [`file_browser_sync_queue`](../src/screens/file_browser_screen.c#L1008)

Switch from Browse back to the open shortcut. It must use the new private rows even if Browse still shows the original album.

<details>
<summary>Read the full function</summary>

```c
void file_browser_sync_queue(void) {
    const MusicFolder *queue = folder_queue_current();
    /* Only the shortcut has row -1. Ordinary user selections stay put. */
    if (!inside || collection_row >= 0 || !queue) return;
    /* A new order can also arrive from choosing another folder. Reset
     * to its actual playing position, always within the visible window. */
    int index = queue->directories + app_state.queue.position - 1;
    int first = index - ROWS + 1;
    songs = (ListCursor){.listing = queue, .selected = index,
                         .first = first < queue->directories ? queue->directories : first};
}
```

</details>

### [`file_browser_refresh_mix`](../src/screens/file_browser_screen.c#L1028)

A confirmed append to Walk refreshes the saved list view. The running queue remains on its protected rows.

<details>
<summary>Read the full function</summary>

```c
void file_browser_refresh_mix(const char *path) {
    /* Another mix, an album and the root all keep their own cursors. */
    if (!inside || collection_row < 0 || !songs.listing ||
        songs.listing->kind != CUSTOM_LIST || strcmp(songs.listing->path, path)) return;
    /* The normal open command also protects the playing list during the scan. */
    update_collections(ACTION_CONFIRM);
}
```

</details>

### [`session_music_path`](../src/state/session.c#L107)

Try MUSIC2 and MUSIC/../other. The root check rejects the first and the component check rejects the second.

<details>
<summary>Read the full function</summary>

```c
int session_music_path(const char *path) {
    /* A line break could start another key the next time we save. */
    if (strpbrk(path, "\r\n")) return 0;
    /* sizeof counts the root's final zero. That extra byte compares
     * the slash in the longer string too, keeping MUSIC2 out. */
    if (strncmp(path, MUSIC_ROOT "/", sizeof(MUSIC_ROOT)) &&
        strncmp(path, PSP_MUSIC_ROOT "/", sizeof(PSP_MUSIC_ROOT)) &&
        strncmp(path, "MUSIC/", sizeof("MUSIC"))) return 0;
    /* All three roots contain a slash. The scanner skips hidden names,
     * so rejecting a dot immediately after any slash also blocks '..'.
     * Only the already checked device prefix may contain a colon. */
    if (strstr(path, "/.") || strstr(path, "//") || strchr(path, '\\') ||
        strchr(strchr(path, '/'), ':')) return 0;
    const char *slash = strrchr(path, '/');
    /* Both parts must fit their own browser fields, including the final
     * zero. A trailing slash would leave an empty track name. */
    if (slash - path >= MUSIC_PATH_SIZE || !slash[1] ||
        strlen(slash + 1) >= TRACK_NAME_SIZE) return 0;
    /* Both halves fit the queue and refer to the same local music tree. */
    return 1;
}
```

</details>

### [`format_mix_line`](../src/files/collections.c#L786)

If a folder starts with #, the added ./ prevents the whole path from being mistaken for a comment.

<details>
<summary>Read the full function</summary>

```c
static int format_mix_line(char *line, const char *mix, const char *song, int separator) {
    size_t root = strlen(collections.root);
    /* Reject a different tree or a name that could inject a second line.
     * The slash also distinguishes MUSIC from MUSIC2. */
    if (strncasecmp(song, collections.root, root) || song[root] != '/' ||
        strncasecmp(mix, collections.root, root) || mix[root] != '/' ||
        strpbrk(song, "\r\n")) return -1;
    size_t end = 0;
    /* Without this newline, an unterminated comment would swallow the song. */
    if (separator) line[end++] = '\n';
    /* Walk from the playlist directory back to the music root. Stop
     * before the reader's path limit even for a deeply nested mix. */
    for (const char *p = mix + root + 1; *p; ++p) {
        /* Only a directory boundary requires a parent step. */
        if (*p != '/') continue;
        /* Reject an overlong line in memory before writing any bytes. */
        if (end + 3 >= MUSIC_PATH_SIZE) return -1;
        memcpy(line + end, "../", 3);
        end += 3;
    }
    const char *relative = song + root + 1; /* Skip MUSIC and its slash. */
    /* A filename like #1.mp3 would otherwise look like a comment. */
    const char *prefix = *relative == '#' ? "./" : "";
    int bytes = snprintf(line + end, MUSIC_PATH_SIZE + 2 - end, "%s%s\n", prefix, relative);
    /* A successful snprintf leaves one spare byte for the final zero. */
    return bytes > 0 && (size_t)bytes < MUSIC_PATH_SIZE + 2 - end ? (int)end + bytes : -1;
}
```

</details>

### [`collections_export`](../src/files/collections.c#L1115)

A failed write affects the temporary copy. Only the closed file can replace the old playlist. A backup protects the original during the two renames.

<details>
<summary>Read the full function</summary>

```c
int collections_export(PlaylistRequest request) {
    const char *mix = request.path;
    const MusicFolder *queue = request.group ? request.group : request.queue;
    int keep = request.kind == PLAYLIST_APPEND || request.kind == PLAYLIST_REMOVE;
    int shuffle = request.kind == PLAYLIST_SHUFFLE;
    int replace = keep || shuffle || request.kind == PLAYLIST_REPLACE;
    char temporary[MUSIC_PATH_SIZE + 4], backup[MUSIC_PATH_SIZE + 4];
    snprintf(temporary, sizeof(temporary), "%s.tmp", mix);
    snprintf(backup, sizeof(backup), "%s.bak", mix);
    SceIoStat info = {0};
    int exists = sceIoGetstat(mix, &info) >= 0;
    /* The user chose either a new name or an existing file. A changed
     * card must not silently turn one operation into the other. */
    if (exists != replace) return exists ? -2 : -1;
    /* A directory or an earlier backup must stay untouched. */
    if ((exists && (FIO_S_ISDIR(info.st_mode) || FIO_SO_ISDIR(info.st_attr))) ||
        sceIoGetstat(temporary, &info) >= 0 || sceIoGetstat(backup, &info) >= 0) return -1;
    int fd = sceIoOpen(temporary, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_EXCL, 0666);
    /* Only a successful exclusive open gives us a file to clean up. */
    if (fd < 0) return -1;
    /* A new or replaced list gets one header. A group addition keeps
     * the original file, even a legacy M3U with no header at all. */
    /* Shuffle writes the complete file here. Its request carries no
     * extra songs for the append loop below. */
    int prefix = shuffle ? shuffle_mix(request, fd) : keep ? copy_prefix(request, fd)
                        : sceIoWrite(fd, "#EXTM3U\n", 8) == 8;
    int good = prefix == 1;
    /* Stream one song per pass, skipping any folder rows at the front.
     * Stop at the first failed write. Only scratch storage is affected. */
    for (int i = queue ? queue->directories : 0; good && queue && i < queue->count; ++i) {
        char path[MP3_PATH_SIZE], line[MUSIC_PATH_SIZE + 2];
        const char *parent = queue->parents[i] ? queue->parents[i] : queue->path;
        snprintf(path, sizeof(path), "%s/%s", parent, queue->entries[i].name);
        int bytes = format_mix_line(line, mix, path, 0);
        good = bytes > 0 && sceIoWrite(fd, line, bytes) == bytes;
    }
    /* Keep the original until every byte of the copy closes successfully. */
    if (sceIoClose(fd) < 0 || !good) goto discard;
    /* Moving the old file aside avoids relying on overwrite by rename. */
    if (replace && sceIoRename(mix, backup) < 0) goto discard;
    /* Only a completed rename makes the new order visible. */
    if (sceIoRename(temporary, mix) < 0) {
        /* If restoration fails, leave .bak for recovery. */
        if (replace) sceIoRename(backup, mix);
        goto discard;
    }
    /* The new list is usable even if the card preserves a backup. */
    if (replace) sceIoRemove(backup);
    return 1;
discard:
    /* Remove only the temporary file opened by this request. */
    sceIoRemove(temporary);
    return prefix < 0 ? prefix : -1;
}
```

</details>

### [`copy_prefix`](../src/files/collections.c#L922)

Try a saved mix with 120 rows. A nine-song addition fails at 129. Removing row 2 instead copies everything except its path and any immediately preceding EXTINF line.

<details>
<summary>Read the full function</summary>

```c
static int copy_prefix(PlaylistRequest request, int fd) {
    FILE *input = fopen(request.path, "rb");
    /* A missing destination cannot silently become an empty playlist. */
    if (!input) return -1;
    char block[MUSIC_PATH_SIZE]; /* First a path, then up to 1024 raw bytes. */
    int separator = 0, result = -1, count = 0;
    int remove = request.kind == PLAYLIST_REMOVE;
    long from = -1, until = -1; /* Omit bytes [from, until) only for Remove. */
    atomic_uint keep = 0; /* A confirmed edit runs through to the close. */
    /* Count only playable rows. Missing paths and comments remain in
     * the byte stream, but never push song 2 down to position 3. */
    while (next_mix_song(input, request.path, block, &keep, &separator, remove ? &from : NULL)) {
        /* Verify both occurrence and path. If the card changed while
         * the menu was open, refuse to remove a different song. */
        if (remove && count == request.row) {
            until = ftell(input);
            /* Stop on a mismatch before preparing any output. */
            if (from < 0 || until <= from || strcmp(block, request.song)) goto close_input;
            break; /* The remaining bytes will be copied verbatim. */
        }
        ++count;
        /* A group must fit in its entirety or leave the original untouched. */
        if (!remove && count + request.group->count > FOLDER_CAPACITY) {
            result = -3;
            goto close_input;
        }
    }
    /* Do not accept a vanished occurrence, a short read or a failed rewind. */
    if ((remove && until < 0) || ferror(input) || fseek(input, 0, SEEK_SET)) goto close_input;
    long position = 0; /* Byte index in the original file, before any omission. */
    /* Advance one block per pass until EOF. Stop exactly at the start
     * of a removed line even when it falls in the middle of a block. */
    for (;;) {
        size_t limit = sizeof(block);
        /* Seek once across the selected line and its own EXTINF, then
         * copy everything else, including later copies of that song. */
        if (remove && position == from) {
            /* A failed seek cannot safely be treated as end of file. */
            if (fseek(input, until, SEEK_SET)) goto close_input;
            position = until;
        }
        /* Shorten the block directly before the gap. */
        if (remove && position < from && from - position < (long)limit) limit = from - position;
        size_t bytes = fread(block, 1, limit, input);
        /* Zero ends the loop. The stream error flag distinguishes EOF. */
        if (!bytes) break;
        /* Discard the temporary file on any short write. */
        if (sceIoWrite(fd, block, bytes) != (int)bytes) goto close_input;
        position += bytes;
    }
    /* Only an append may require a separator before the new songs. */
    if (!ferror(input) && (remove || !separator || sceIoWrite(fd, "\n", 1) == 1)) result = 1;
close_input:
    /* Even a failed rewind or write releases our read handle here. */
    return fclose(input) == 0 ? result : -1;
}
```

</details>

### [`folder_queue_extend`](../src/audio/folder_queue.c#L535)

In a two-song queue, three incoming songs occupy slots 2, 3 and 4. The parent pointers move to the queue so cleaning up the scan cannot erase the album names.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_extend(MusicFolder *group) {
    /* Reject an oversized group before reserving any directory names. */
    if (group->count > FOLDER_CAPACITY - app_state.queue.count) return -3;
    /* Albums share a directory. Give each song its own copy so it
     * can move independently. Mix rows already own their parents. */
    for (int i = 0; i < group->count; ++i) {
        /* Keep the real directory for songs that came from a mix. */
        if (group->parents[i]) continue;
        size_t bytes = strlen(group->path) + 1; /* Include the final zero. */
        group->parents[i] = malloc(bytes);
        /* Caller releases earlier allocations too on failure. */
        if (!group->parents[i]) return -1;
        memcpy(group->parents[i], group->path, bytes);
    }
    /* Playback can finish while the worker reads the group. */
    if (!private_order()) return -1;
    /* All storage is ready. Each pass transfers one song in order and
     * clears the old pointer so cleanup cannot free a live directory. */
    for (int i = 0; i < group->count; ++i) {
        int row = personal->count++;
        personal->entries[row] = group->entries[i];
        personal->parents[row] = group->parents[i];
        group->parents[i] = NULL;
    }
    app_state.queue.count = personal->count;
    /* Neither the current position nor the decoder changed. */
    return 1;
}
```

</details>

### [`folder_queue_remove`](../src/audio/folder_queue.c#L574)

Play B in A, B, A. Remove the first A to keep B playing at position 1. Remove B instead to hear the last A. The caller handles the end if no successor exists.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_remove(int row) {
    int current = app_state.queue.position - 1; /* Display numbers start at one. */
    /* The player may have reached the end while the menu was open. */
    if (!order || row < 0 || row >= app_state.queue.count) return 0;
    /* Without a successor the caller stops sound and releases the order. */
    if (row == current && row + 1 == app_state.queue.count) return 2;
    /* A failed private copy must leave the full original order intact. */
    if (!private_order()) return 0;
    int tail = personal->count - row - 1; /* Rows following the chosen song. */
    int changed = row == current && strcmp(personal->parents[row], personal->parents[row + 1]);
    free(personal->parents[row]); /* Only this occurrence loses its path. */
    /* Shift each later song one slot left along with its real album.
     * Clear the unused pointer so only the new slot owns the string. */
    for (int i = row; i < row + tail; ++i) {
        personal->parents[i] = personal->parents[i + 1];
        personal->entries[i] = personal->entries[i + 1];
    }
    app_state.queue.count = --personal->count;
    personal->parents[personal->count] = NULL;
    /* Earlier removals move the same playing occurrence one row up. */
    if (row < current) --app_state.queue.position;
    /* Later removals leave the decoder alone. Only the current row
     * needs a new request, always from the start of the successor. */
    if (row == current) {
        play_track(changed ? NEW_FOLDER : SAME_FOLDER);
    }
    /* Main can now redraw using the new count and position. */
    return 1;
}
```

</details>

### [`swap_songs`](../src/audio/folder_queue.c#L613)

Suppose Eve and Live both have 01.mp3. Swap the parent pointers together with the names and badges. Otherwise the picture could still identify Eve after the song moved to Live.

<details>
<summary>Read the full function</summary>

```c
static void swap_songs(int a, int b) {
    MusicEntry entry = personal->entries[a]; /* Name and badges travel together. */
    char *parent = personal->parents[a]; /* Hold on to A before B takes its place. */
    personal->entries[a] = personal->entries[b];
    personal->parents[a] = personal->parents[b];
    personal->entries[b] = entry;
    personal->parents[b] = parent;
}
```

</details>

### [`folder_queue_shuffle`](../src/audio/folder_queue.c#L632)

With B paused in A, B, C, D, exchange rows 0 and 1 first. The next draw picks the last song from A, C and D. B remains at the front with the same decoder and clock. If the copy fails, the original list stays active.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_shuffle(unsigned int seed) {
    /* Do not touch an album or its highlight if a private copy fails. */
    if (!order || !private_order()) return 0;
    int current = app_state.queue.position - 1; /* Position 3 means row 2. */
    swap_songs(0, current);
    app_state.queue.position = 1;
    /* Each pass fixes one more tail row. A single remaining song has
     * only one possible slot. With one or two songs no draw is needed. */
    for (int i = personal->count - 1; i > 1; --i) {
        /* Remainders 0 through i-1 become rows 1 through i. */
        int other = 1 + rand_r(&seed) % i;
        swap_songs(i, other);
    }
    /* Keep the cover and the live playback or pause state intact. */
    return 1;
}
```

</details>

### [`copy_range`](../src/files/collections.c#L991)

For the range from byte 8 up to 18, copy exactly ten bytes. The next caller can start at 18 without duplicating the last byte of a song name.

<details>
<summary>Read the full function</summary>

```c
static int copy_range(FILE *input, int fd, long start, long end) {
    /* An empty gap between two songs requires no card seek. */
    if (start == end) return 1;
    /* Never continue from a stale file position after a failed seek. */
    if (start < 0 || end < start || fseek(input, start, SEEK_SET)) return 0;
    char block[1024]; /* Cap the temporary memory even for very long comments. */
    /* Each write advances toward end. Shorten the final read so no
     * bytes belonging to the following song slip into this one. */
    while (start < end) {
        int bytes = end - start > (long)sizeof(block) ? (int)sizeof(block) : (int)(end - start);
        /* Even one lost byte could turn two songs into one invalid path. */
        if (fread(block, 1, bytes, input) != (size_t)bytes || sceIoWrite(fd, block, bytes) != bytes) return 0;
        start += bytes;
    }
    /* The caller may now append the next range. */
    return 1;
}
```

</details>

### [`shuffle_mix`](../src/files/collections.c#L1022)

Try two tracks, one with a title above its path and one without a final newline. The title moves with its song. The separator stays between the two slots. If there is only one playable path, the installation stops before any rename.

<details>
<summary>Read the full function</summary>

```c
static int shuffle_mix(PlaylistRequest request, int fd) {
    FILE *input = fopen(request.path, "rb");
    /* A missing original never authorizes an empty replacement. */
    if (!input) return -1;
    /* Two byte offsets and one index per song, about 1.2 KiB on PSP.
     * The position table stays sorted. Only the small indices move. */
    struct { long start, end; } spans[FOLDER_CAPACITY];
    unsigned char order[FOLDER_CAPACITY];
    _Static_assert(FOLDER_CAPACITY <= 256, "A shuffle index occupies one byte");
    int count = 0, result = -1, no_newline = 0;
    long start; /* The parser includes an immediately preceding EXTINF. */
    char path[MP3_PATH_SIZE]; /* Reused to validate one local song at a time. */
    atomic_uint keep = 0; /* Finish a confirmed edit even after a tab change. */
    /* Each successful read finds a playable occurrence. Ignore missing
     * songs here, preserving their original bytes between those spans. */
    while (next_mix_song(input, request.path, path, &keep, &no_newline, &start)) {
        /* Reject a truncated order before writing a single byte. */
        if (count == FOLDER_CAPACITY) {
            result = -3;
            goto close_mix;
        }
        long end = ftell(input);
        /* Leave LF and any preceding CR attached to the original slot.
         * The next read must continue immediately after this line. */
        if (!no_newline && end > 1) {
            /* Seek back over LF and the preceding byte to check for CRLF. */
            if (fseek(input, end - 2, SEEK_SET)) goto close_mix;
            int cr = fgetc(input);
            /* A missing byte or failed rewind invalidates these offsets. */
            if (cr == EOF || fseek(input, end, SEEK_SET)) goto close_mix;
            end -= cr == '\r' ? 2 : 1;
        }
        /* Invalid offsets make an exact replacement impossible. */
        if (start < 0 || end <= start) goto close_mix;
        spans[count].start = start;
        spans[count].end = end;
        order[count] = count;
        ++count;
    }
    long size = ftell(input);
    /* Only a complete scan can preserve trailing comments and missing files. */
    if (!feof(input) || ferror(input) || size < 0) goto close_mix;
    /* Nothing can change in a list with fewer than two playable entries. */
    if (count < 2) {
        result = -5;
        goto close_mix;
    }
    /* Fill from the end. Include row zero because a saved mix has no
     * playing song to protect. Retry an unchanged draw so a two-song
     * mix always swaps. Each attempt consumes fresh random numbers. */
    int moved; /* A non-self swap fixes a different song in its slot. */
    /* Retry only when every slot selected itself. */
    do {
        moved = 0;
        /* Each step fixes one tail position. The last remaining index
         * automatically becomes the first song. */
        for (int i = count - 1; i > 0; --i) {
            int other = rand_r(&request.seed) % (i + 1);
            unsigned char saved = order[i];
            order[i] = order[other];
            order[other] = saved;
            moved |= other != i;
        }
        /* If every draw chose its own row, try a fresh permutation. */
    } while (!moved);
    long at = 0; /* First untouched byte following the last original row. */
    /* Fill one original slot each pass. Copy its preceding gap verbatim
     * then supply the shuffled song, including any attached title. */
    for (int i = 0; i < count; ++i) {
        int picked = order[i];
        /* A short copy anywhere discards the scratch file. */
        if (!copy_range(input, fd, at, spans[i].start) ||
            !copy_range(input, fd, spans[picked].start, spans[picked].end)) goto close_mix;
        at = spans[i].end;
    }
    /* Keep the final newline if present, along with anything after it. */
    if (copy_range(input, fd, at, size)) result = 1;
close_mix:
    /* Preserve an earlier error unless closing the original also failed. */
    return fclose(input) == 0 ? result : -1;
}
```

</details>

### [`checkShuffle`](../tests/ppsspp-navigation.mjs#L2207)

A saved list can change while its original songs play independently. The test compares exact bytes after Cancel and after each save. A second launch starts on the shuffled tone, plays the last short clip and checks for the tone again.
The third launch checks the Spanish menu, cancels an edit, skips to a
short song and waits through two endings. The bookmark must stay at row 2.

<details>
<summary>Read the full function</summary>

```js
async function checkShuffle() {
    const root = process.argv[2];
    const bookmark = root + '/store/session.ini';
    const music = root + '/.ppsspp/MUSIC/';
    const before = readFileSync(bookmark, 'utf8');
    const single = process.argv[3] === 'shuffle-one';
    const restored = single || process.argv[3] === 'shuffle-restore';
    await request('input.buttons.send', {buttons: {start: false}});
    await delay(500);
    if (single) {
        assert.match(before, /^loop=one$/m);
        await capture('repeatOnePlayer', '53ce45299bd8335bd58f10bedb492f5d06b273305f4e3584197843a470cb43b5');
        for (const key of ['start', 'down', 'cross']) await press(key);
        await capture('repeatSpanish', 'a3a49b91b24448c4e30bfd67cd29bc62f8b23e5c182da349d5af43bffa448a23');
        // Preview Off, then cancel back to the parent without applying it.
        for (const key of ['up', 'up', 'circle', 'start', 'cross', 'right']) await press(key);
        // Moving off the tone releases it once. Wait for two more clean
        // endings. With repeat disabled this would have reached row 4.
        for (let i = 0; i < 200 && releases() < 3; ++i) await delay(100);
        assert.ok(releases() >= 3, 'Repeat song failed to replay the short track');
        await press('square');
        for (const key of ['start', 'down', 'cross', 'up', 'up', 'cross']) await press(key);
        await capture('repeatOffPlayer', null);
    } else if (!restored) {
        const original = readFileSync(music + 'A.m3u8', 'utf8');
        await press('cross');
        await checkTone();
        const playing = outputs().length;
        for (const key of ['start', 'cross', 'start', 'down', 'cross', 'down', 'cross']) await press(key);
        assert.ok(outputs().length > playing && !releases(), 'Queue edits restarted playback');
        await press('cross');
        await capture('shuffledPlayer', null, 'progress');
        await press('rtrigger');
        await capture('loopHeading', null, true);
        assert.equal(readFileSync(music + 'A.m3u8', 'utf8'), original);
        for (const key of ['up', 'down', 'start', 'down', 'down', 'cross']) await press(key);
        await capture('shuffleConfirm', null);
        await press('cross');
        assert.equal(readFileSync(music + 'A.m3u8', 'utf8'), original);
        for (const file of ['A.m3u8', 'B.M3U']) {
            for (const key of ['start', 'down', 'down', 'cross', 'down', 'cross']) await press(key);
            const expected = file === 'A.m3u8'
                ? '\ufeff#EXTM3U\r\nAlbum/Test tone.mp3\r\n#keep\r\nmissing.mp3\r\n#EXTINF:1,Short\r\nSolo.mp3'
                : 'Album/Test tone.mp3\nSolo.mp3\n';
            assert.equal(readFileSync(music + file, 'utf8'), expected);
            await press('down');
        }
        assert.equal(readFileSync(bookmark, 'utf8'), before);
    } else {
        // The restored shortcut is first. Its final song lasts at most six seconds.
        await press('rtrigger');
        await capture('restoredLoop', '351190fb07b69427c086a30430cde3d580938386cbc00ac93e89c0dbe87649b1');
        for (const key of ['up', 'cross', 'down', 'down', 'down', 'cross']) await press(key);
        for (let i = 0; i < 150 && !releases(); ++i) await delay(100);
        await delay(350);
        assert.equal(releases(), 1);
        await checkTone();
        for (const key of ['circle', 'start', 'down', 'cross']) await press(key);
        await capture('repeatPicker', null, true);
        await press('down');
        await press('cross');
        await capture('repeatOneHeading', null, true);
    }
    await exitFromMenu();
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    const after = readFileSync(bookmark, 'utf8');
    assert.equal(after.match(/^loop=(.*)$/m)?.[1], single ? undefined : restored ? 'one' : '1');
    assert.ok(after.includes(single ? 'position=2\n' : 'position=1\n'));
    assert.match(after, /item001=ms0:\/MUSIC\/Album\/Test tone\.mp3/);
    const paths = text => text.split('\n').filter(line => line.startsWith('item')).map(line => line.slice(8));
    assert.deepEqual(paths(after).sort(), paths(before).sort());
    if (restored) assert.deepEqual(paths(before), paths(after));
    console.log('PASS', process.argv[3], 'queue order, playback and independent saves');
}
```

</details>

### [`context_rows`](../src/screens/playlist_menu.c#L622)

On a song in Browse count Add, Information and Exit. Inside a saved playlist count Remove too. Drawing and navigation ask the same function for these labels so their last row always agrees.

<details>
<summary>Read the full function</summary>

```c
static int context_rows(const char **rows) {
    int count = 0; /* Next free slot in the caller's temporary array. */
    if (page == ITEM_OPTIONS || page == OPTIONS) {
        /* Even an empty library still offers creation on its root. */
        if (page == ITEM_OPTIONS || root_item >= 0) rows[count++] = ui.add_to_list;
        /* Membership comes from the open list, never a library search. */
        if (page == ITEM_OPTIONS && opened_list >= -1) rows[count++] = ui.remove_song;
        /* Folders offer bulk actions only. Song information reads one file. */
        if (page == ITEM_OPTIONS && !picked.folder) rows[count++] = ui.song_info;
        /* Only the root needs a separate empty Create command. */
        if (page == OPTIONS) rows[count++] = ui.create_list;
        /* Albums never offer an operation that changes their order. */
        if (target >= 0) {
            rows[count++] = ui.shuffle;
            rows[count++] = ui.delete_list;
        }
    } else if (page == QUEUE_OPTIONS) {
        /* The special shortcut saves its independent order instead of adding itself. */
        rows[SHUFFLE_ROW] = ui.shuffle;
        rows[LOOP_ROW] = ui.repeat;
        count = SAVE_ROW; /* Two actions on the player itself. */
        /* Explicit file commands stay on the Playlist shortcut. */
        if (app_state.active_screen == PLAYLIST) {
            rows[count++] = ui.save_new;
            /* Do not offer an empty replacement picker. */
            if (destinations) rows[count++] = ui.save_existing;
            rows[count++] = ui.create_list;
        }
    } else if (page != EXIT_ONLY) {
        /* A picker or confirmation must never acquire another Exit. */
        return 0;
    }
    rows[count++] = ui.exit;
    return count; /* The last valid index is one less than this number. */
}
```

</details>

### [`playlist_menu_exit`](../src/screens/playlist_menu.c#L665)

Try Back at the second Exit. The saved parent restores the highlighted command. Opening directly from Settings records CLOSED, so Back reveals Settings without losing its cursor.

<details>
<summary>Read the full function</summary>

```c
void playlist_menu_exit(void) {
    exit_parent = page;
    exit_choice = choice;
    page = CONFIRM_EXIT;
    choice = 0; /* The only selectable row is Exit. */
}
```

</details>
