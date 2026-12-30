# Playlist · Open an album or a local mix

Press **R** from Now Playing. With the four original Eve and YOASOBI
folders you should see four selectable albums with their own pictures.
Press **×** or **Right** on Kaizin. Its 14 songs use the same numbers,
notes and badges as Browse. Opening that list keeps the current song
playing. **×** on a song chooses its playing order. **Circle** or **Left**
takes you back to Kaizin in the album list.

## Now Playing shortcut

Press **R** from the player. Once a queue exists, the first section
of Playlist names the album or mix supplying the playing order. It stays
through Pause, Stop and a silent bookmark restore. Before any selection
there is no shortcut. Normal albums and mixes remain available below.

Press **×** or **Right** on the shortcut. The blue bar lands on the
current occurrence of the song. Sound and the clock continue as before.
**Left** or **Circle** brings back the shortcut. If you open the regular
mix instead, it starts with its first row highlighted.

Try this with Walk below. Start song 1, skip twice and pause. Songs 1
and 3 share a filename. The [current list](#folder_queue_current) and
the number 3 still identify row 3. No file lookup, copy of the list or
new decoder is needed. In a Browse queue with two directories before the
songs, the same calculation gives entry 2 + 3 − 1 = 4, counting from zero.
Playlist hides those directories. A queued album outside the catalog
limit can still open. Its row shows the folder icon.

```mermaid
flowchart TD
    A[Open Playlist] --> B{Has a queue?}
    B -->|No| C[Show the ordinary groups]
    B -->|Yes| D[Add Now Playing above the groups]
    D --> E{Which row did you open?}
    E -->|Shortcut| F[Borrow the playing order at the current song]
    E -->|Ordinary list| G[Read that list starting at its first song]
    F --> H[Wait for a separate press on a song]
    G --> H
```

## After the last song

With loop off, let track 14 of Kaizin play out. When the decoder reports a normal
end, [main](003-now-playing.md#main) asks for track 15. The queue
has only 14 songs, so [clear the selection](#folder_queue_clear).
Now Playing shows **No song selected**. Playlist loses its shortcut
and any headings that no longer have a job. The original album or mix
stays in the catalog.

If you were looking inside the shortcut, [return to the list](#file_browser_queue_ended).
If you deliberately opened Kaizin from Albums, keep those rows visible.
Pause and manual Stop both keep the shortcut. A failed open keeps its
error and lets you try again. With [Repeat playlist](playlist-menu.md#shuffle-and-loop)
enabled, two arrows appear beside the Now Playing heading. Finishing
track 14 starts track 1 and keeps the shortcut.

```mermaid
flowchart TD
    A[Song ends by itself] --> R{Repeat song?}
    R -->|Yes| S[Start this song again at zero]
    R -->|No| B{Is there another song?}
    B -->|Yes| C[Play the next song in the same queue]
    B -->|No| L{Repeat playlist?}
    L -->|Yes| M[Start song 1 in the same queue]
    L -->|No| D[Clear queue, cover and clock]
    D --> E[Remove the shortcut]
    E --> F[Forget the old bookmark in RAM]
    F --> G{Another song starts before exit?}
    G -->|Yes| H[Save that song on normal exit]
    G -->|No| I[Clear any previous bookmark on normal exit]
```

A previous [bookmark](003-now-playing.md#session_save) stays on disk
until normal exit. Then an empty `[session]` section prevents the old
track from reappearing, including on a card with an older binary save.
An installation with no previous path needs no write.

## One startup walk

[The file worker](005-file-worker.md#file_worker_poll) walks the first
available music root, up to 64 directory entries per turn. A
[saved list](library-refresh.md) lets you open an album during that walk. One supported filename directly inside
a folder qualifies that folder. An artist directory containing only albums
has no row. Artwork is optional. Loose songs in the root form a MUSIC row.
Adding an album requires a restart. Discovery writes nothing into the music tree.
[START on the top level](playlist-menu.md) lets you create an empty
M3U8 at the root or remove a saved list. Both changes appear immediately.
On a song, [START → Add to playlist opens the destination picker](playlist-menu.md#add-a-song).
Choose [Now Playing](playlist-menu.md#now-playing-is-independent) to extend
only the current order in RAM. Choose a saved filename to change only that file.

After discovery, two alphabetical groups share one scrolling window.
A single group needs no heading unless Now Playing appears above it.
With two mixes and no queue,
the first album is item 3 of 6 but appears on the fifth line.

```text
Visible line          Selected item
0     Playlists       —
1     Walk            1
2     Work            2
3     Albums          —
4     Eve - Kaizin    3
```

The index holds at most 1,024 names and 96 KiB of path strings.
An individual list retains up to 128 songs, like Browse. A plus after
the count signals overflow. The paths and up to three song lists live
only until exit. [Playback](002-folder-playback.md#folder_queue_scan_target)
protects one list while Browse and Playlist each retain their rows.

## Open a mix

A local .m3u8 or .m3u can appear anywhere in that tree. Example for
`MUSIC/Mixes/Walk.m3u8` on the emulator test card follows.

```text
#EXTM3U
../Artist/Live/Test tone.mp3
ms0:/MUSIC/Album/Test tone.mp3
../Artist/Live/Test tone.mp3
```

The worker resolves paths relative to the list, keeps both occurrences
of Live and ignores comments, missing files, URLs and attempts to leave
the chosen music root. It accepts slash or backslash, a UTF-8 BOM and
LF or CRLF. Path bytes must match what the PSP filesystem accepts.
Legacy character set conversion, remote streams and editing song order
are outside this change. A normal exit bookmarks the actual song and
time. Relaunch restores the saved queue and the selected occurrence of a repeated song.

## Where the thumbnails go

[Artwork generation](006-artwork.md#when-do-we-decode-again) starts
after the names become selectable. A cache miss calls artwork.prx once
for both sizes. A version 1 cache entry needs one rebuild. Its replacement
has the same 87,136-byte length. The numbers below are pixel coordinates,
with the right endpoint excluded.

```text
RGB565 page             x=0           168             232    256
y=0                       | cover row 0 | tile rows 0–3   | free |
y=1                       | cover row 1 | tile rows 4–7   | free |
y=2                       | cover row 2 | tile rows 8–11  | free |
y=3                       | cover row 3 | tile rows 12–15 | free |
y=4 through 167           | cover       |         free           |
```

The [startup walk](006-artwork.md#cover_step) checks the whole cached
picture once. When a visible row asks for its miniature the worker reads
the header and the first 2,048 bytes of colors. Eight 16 × 16 tiles use
4,096 bytes of system RAM plus one 512-byte reply. The graphics chip
reads their page directly. No extra VRAM texture is reserved.
The [tile lookup](#cover_tile) uses the absolute line number modulo eight.
If album 9 is at the top beside album 1 in the list, both album numbers
would claim slot 1. Lines 1 and 5 instead get slots 1 and 5. One pending
read remembers its destination so a late answer cannot replace a newer request.
Classic uses independent selected and ordinary icons for both suffixes.
The M3U8 pair occupies columns 0–47 on rows 120–127 of the 64 × 128
format atlas. M3U fits in columns 48–63 on those rows and its selected
version in columns 40–55 on rows 100–107. No existing badge moved. A missing picture uses the selected or normal folder icon.

## Verification

Run `bash scripts/ppsspp-test.sh --playlists` for the two mixed sections,
a silent drill-down and a blue → red → blue cover change across a repeat.
Run `--tabs` for the albums-only case, independent highlights and idle
return. Run `--artwork` to prepare 24 covers while playing a song.

The desktop queue and control checks, 29 host tests, a clean package
build and the documentation check passed. PPSSPP passed playlists, tabs,
artwork, settings and resume. Two debugger reads timed out during the tab
test. An isolated rerun passed with the same screen checks.

The PSP-3000 automation found four thumbnails, opened Kaizin silently
with 14 songs and returned to an identical album screen. After restart
the four cache timestamps were unchanged. Opening Under Blue showed 19
songs and Circle kept that second album highlighted. This first check used the four original albums.

The listener confirmed the albums-only view worked on their PSP-3000.
After adding two eight-song mixes the listener spotted that the original
drawing always said M3U8. They also reported that a paused song could
pull them away from their list. The new [timer rule](003-now-playing.md#idle-return)
allows automatic return only while playing.

In a separate muted PSP-3000 run, both selected and ordinary rows showed
M3U for Shuffle 01 and M3U8 for Shuffle 02. During Kororon, Playlist and
Browse each showed Paused at 00:03 with identical frames more than six
seconds apart. The delay was five seconds. Resuming returned to Now Playing.
On fresh launches, the first mix reached Hanaboshi at 00:07 and the second
went from Kororon to UNDEAD, showing the cover for THE BOOK 4 at 00:04.
The muted run used a private copy of the bookmark. It verifies navigation
and playback progress, leaving sound quality for the listener.
A screenshot run also encountered the existing intermittent Opening stall.
A fresh launch allowed playback. This check does not establish a fix for that stall.

The listener confirmed the corrected badges and idle return worked on
the PSP-3000. For these fixes the emulator checks covered Playlist and
tabs. The desktop controls test covered all silent states. The full
emulator suite was not run.

## Shortcut checks

The targeted emulator checks exercise an empty queue, active album,
paused mix with a repeated filename, stopped album and silent restoration.
The [tab test](003-playback-tests.md#checktabs) verifies that opening the
shortcut leaves the audio channel running. The [mix test](#checkplaylists)
checks that opening a paused queue produces no additional audio blocks.

PPSSPP passed `--tabs`, `--playlists` and all three launches of
`--resume` on the final package. The host queue test checked that the
original folder stays available after Stop and a failed selection.

On the PSP-3000, a muted run with a private copy of the bookmark
opened Eve - Under Blue at Kororon, row 4 of 19, without starting audio.
All seven items were reachable, including the fourth album. Opening
Shuffle 02 from the shortcut showed M3U8 and UNDEAD at 2 of 8, still
paused at 00:03. Stop left Shuffle 02 at the top. With no bookmark
the screen began at Shuffle 01, item 1 of 6. That capture run showed
Opening at 00:00 on Hanaboshi even after entering its queue.

A fresh run showed the M3U badge on Shuffle 01 while playing.
With captures deferred until pause, opening it mid-song left Hanaboshi
at 00:07 after seven seconds. The listener then tried the regular player
with the meter and approved the shortcut on their PSP-3000.

### Natural ending checks

The host queue test verified that releasing the queue leaves its original
rows intact. PPSSPP passed the album, mix, five-launch resume, manual
Stop, demo, exit and short AC-3 checks. The folder test reopens the album
after it finishes and chooses the remembered row again. Two earlier
attempts timed out reading a frame. The final run passed with the longer
virtual time allowance used for idle screens.

**PSP-3000 automation.** A private bookmark placed Avant at 03:16 of
03:24, track 14 of Kaizin. The first muted run still showed Loading
after 14 seconds. A retry lost USB. After reconnection, the test left
the decoder alone for 32 seconds after Cross. Now Playing showed
**No song selected**. Playlist showed both mixes and all four albums
without the shortcut. The test bookmark still held 196 seconds before
SELECT. After exit only `[session]` remained. Both screens matched
the earlier captures pixel for pixel on relaunch. This checks the
result of completion. The muted run cannot establish sound quality.
The USB connection remained intermittent during launches.

**Listener check on PSP-3000.** With physical controls and the volume meter,
the listener resumed Avant at 03:14 of 03:24, heard the last ten seconds
and confirmed that Now Playing cleared and the Playlist shortcut disappeared.
After normal exit the private test file contained only `[session]`. The
regular bookmark stayed at 00:14. The listener reported about ten seconds
of waiting before sound began. This run did not time the MP3 loading steps
individually.

## Function review

Start at [collections_scan](library-refresh.md#collections_scan), then follow the
discovery and drawing functions below. [The shared key handler](002-folder-playback.md#file_browser_screen_update)
and [row renderer](002-folder-playback.md#file_browser_screen_render)
also serve Browse. [Queue selection](002-folder-playback.md#folder_queue_start)
and [skip](002-folder-playback.md#folder_queue_skip) compare the actual
song folders before releasing a cover.

### [`collections_add`](../src/files/collections.c#L101)

The first song adds its parent once. Each list takes a pointer from the far end of the array, so discovering a late mix costs one copy of its own name.

<details>
<summary>Read the full function</summary>

```c
static void collections_add(const char *folder, const char *name) {
    /* Only local playlist files get a row of their own. */
    if (name) {
        const char *dot = strrchr(name, '.');
        /* Ignore songs, pictures and extensions like .m3u8.bak. */
        if (!dot || (strcasecmp(dot, ".m3u") && strcasecmp(dot, ".m3u8"))) return;
    }
    size_t bytes = strlen(folder) + 1 + (name ? strlen(name) + 1 : 0);
    /* Include the final zero and any slash. A cut name could open a
     * different file, so leave this row out and flag the count. */
    if (pending.count == COLLECTION_LIMIT || bytes > PATH_BUDGET - pending_bytes ||
        bytes > MUSIC_PATH_SIZE) {
        pending.truncated = 1;
        return;
    }
    /* Allocate only the bytes this path needs inside the existing 4 MiB
     * player heap. A static 96 KiB array would reduce space for the PRX. */
    char *path = malloc(bytes);
    /* Keep previously discovered names usable under memory pressure. */
    if (!path) {
        pending.truncated = 1;
        return;
    }
    pending_bytes += bytes;
    strcpy(path, folder);
    /* The first mix occupies the last slot. The second takes its neighbor. */
    if (name) {
        strcat(path, "/");
        strcat(path, name);
        pending.paths[COLLECTION_LIMIT - ++pending.mixes] = path;
    } else {
        /* Each preceding mix counts toward the total but occupies no album slot. */
        pending.paths[pending.count - pending.mixes] = path;
    }
    /* Check the caption on cached and newly discovered rows. A Japanese
     * album name needs drawings even before the listener opens it.
     * Song names inside unopened albums can wait for a folder request. */
    const char *slash = strrchr(path, '/');
    music_font_prepare(slash ? slash + 1 : path);
    ++pending.count;
}
```

</details>

### [`compare_collection`](../src/files/collections.c#L85)

Live sorts under L even if it sits inside Artist. When two albums are both called Live, their parent paths break the tie.

<details>
<summary>Read the full function</summary>

```c
static int compare_collection(const void *a, const void *b) {
    const char *left = *(const char *const *)a, *right = *(const char *const *)b;
    const char *l = strrchr(left, '/'), *r = strrchr(right, '/');
    /* A relative MUSIC root may itself contain songs and have no slash. */
    int order = strcasecmp(l ? l + 1 : left, r ? r + 1 : right);
    return order ? order : strcmp(left, right);
}
```

</details>

### [`collections_publish`](../src/files/collections.c#L201)

After sorting, a mix in slot 1023 puts the first album at display row 1. Remember the old selection by path before freeing the old names. [Translate the visible row](playlist-menu.md#collections_path) so the mix appears first and no album has to move during an edit.

<details>
<summary>Read the full function</summary>

```c
int collections_publish(int row) {
    int next = row;
    /* A shortcut has no path. Empty lists may still have a cursor at zero. */
    if (row >= 0 && row < collections.count) {
        const char *old = collections_path(row);
        next = -2;
        /* Only compare items of the same kind. A directory called X.m3u
         * must not inherit a deleted mix's Remove command. */
        int first = row < collections.mixes ? COLLECTION_LIMIT - pending.mixes : 0;
        int end = row < collections.mixes ? COLLECTION_LIMIT : pending.albums;
        /* Follow the occupied slots until a match or the end of this section. */
        for (int i = first; i < end; ++i) {
            /* Return display order, with saved playlists before albums. */
            if (!strcmp(old, pending.paths[i])) {
                next = row < collections.mixes ? i - first : pending.mixes + i;
                break;
            }
        }
    }
    clear_index(&collections);
    collections = pending; /* Transfer the strings themselves, copying only their pointers. */
    used = pending_bytes;
    pending = (CollectionIndex){0};
    pending_bytes = 0;
    atomic_store_explicit(&published, 1, memory_order_release);
    /* The browser can now refit its window against the new count. */
    return next;
}
```

</details>

### [`collections_ready`](../src/files/collections.c#L563)

Before publication a count of zero can still change. After publication zero means an empty library and the listener can see the empty message.

<details>
<summary>Read the full function</summary>

```c
int collections_ready(void) {
    return atomic_load_explicit(&published, memory_order_acquire);
}
```

</details>

### [`resolve_song`](../src/files/collections.c#L659)

Try ../Artist/Live/Test tone.mp3 from Mixes. The first parent removes Mixes. A second parent there would remove MUSIC, so the worker rejects that line.

<details>
<summary>Read the full function</summary>

```c
static int resolve_song(char *path, const char *mix, char *line) {
    /* Accept Windows separators. Stop at the end of this one line. */
    for (char *p = line; *p; ++p) {
        /* Treat both spellings of a parent component identically. */
        if (*p == '\\') *p = '/';
    }
    const char *root = !strncmp(mix, PSP_MUSIC_ROOT "/", sizeof(PSP_MUSIC_ROOT))
                        ? PSP_MUSIC_ROOT : mix[0] == 'm' ? MUSIC_ROOT : "MUSIC";
    size_t floor = strlen(root); /* Never pop a component below this length. */
    strcpy(path, mix);
    *strrchr(path, '/') = 0; /* Discovery always inserted a slash before the list name. */
    /* Absolute names have to point back to the root we actually scanned. */
    if (!strncasecmp(line, "ms0:/", 5) || *line == '/') {
        const char *prefix = root + (*line == '/' && root[0] == 'm' ? 4 : 0);
        size_t length = strlen(prefix);
        /* The slash boundary keeps MUSIC2 from matching MUSIC. */
        if (strncasecmp(line, prefix, length) || line[length] != '/') return 0;
        line += length + 1;
        path[floor] = 0;
    }
    /* A colon here would introduce another device or a remote URL. */
    if (strchr(line, ':')) return 0;
    char *next;
    /* Each slash ends one component. A final component has no successor. */
    for (char *part = line; part; part = next) {
        next = strchr(part, '/');
        /* Terminate this word before advancing the pointer to the next. */
        if (next) *next++ = 0;
        /* Repeated slashes and the current folder add nothing. */
        if (!*part || !strcmp(part, ".")) continue;
        /* A parent removes the most recent complete component. */
        if (!strcmp(part, "..")) {
            /* Refuse to remove the music root itself. */
            if (strlen(path) <= floor) return 0;
            *strrchr(path, '/') = 0;
        } else {
            /* Leave room for the slash, filename and terminating zero. */
            if (strlen(path) + strlen(part) + 2 > MUSIC_PATH_SIZE) return 0;
            strcat(path, "/");
            strcat(path, part);
        }
    }
    return strlen(path) > floor;
}
```

</details>

### [`collections_read_mix`](../src/files/collections.c#L870)

The first and third lines can point at the same song. Keep two rows so that starting the last one does not accidentally restart the list.

<details>
<summary>Read the full function</summary>

```c
void collections_read_mix(MusicFolder *folder, const atomic_uint *cancelled) {
    /* A private order lives beside the settings. Its display name
     * may describe an album and must never be opened as a playlist. */
    const char *mix = folder->kind == RAM_QUEUE ? NULL : folder->path;
    FILE *file = fopen(mix ? mix : SESSION_FILE, "rb");
    /* A card change can remove the file between discovery and opening. */
    if (!file) {
        folder->notice = FOLDER_OPEN_ERROR;
        return;
    }
    char path[MP3_PATH_SIZE]; /* Each match replaces the previous path. */
    int separator = 0; /* Only a writer uses the last line ending. */
    AudioFormat format;
    /* The reader consumes complete lines until no playable match remains. */
    while ((format = next_mix_song(file, mix, path, cancelled, &separator, NULL))) {
        char *name = strrchr(path, '/') + 1; /* Already checked by next_mix_song. */
        int i = folder->count;
        /* Never index slot 128 in a 128-element array. */
        if (i == FOLDER_CAPACITY) {
            folder->truncated = 1;
            break;
        }
        name[-1] = 0; /* Split the local copy into parent and filename. */
        folder->parents[i] = strdup(path);
        /* Stop at a usable prefix if this parent cannot fit on the heap. */
        if (!folder->parents[i]) {
            folder->truncated = 1;
            break;
        }
        folder->entries[i] = (MusicEntry){.format = format}; /* Badges arrive later. */
        strcpy(folder->entries[i].name, name);
        ++folder->count;
    }
    /* Retain any good rows even when a later read failed. */
    if (ferror(file)) folder->notice = FOLDER_READ_ERROR;
    fclose(file);
}
```

</details>

### [`make_album_tile`](../src/modules/graphics/artwork.c#L520)

The first ten columns become one output column. The next eleven become the second. Splitting at these rounded boundaries uses every source pixel once.

<details>
<summary>Read the full function</summary>

```c
static void make_album_tile(void) {
    /* Walk 256 destinations in reading order, from top left to bottom right. */
    for (int i = 0; i < TILE_COLORS; ++i) {
        int x = i % TILE_SIDE, y = i / TILE_SIDE;
        unsigned red = 0, green = 0, blue = 0, samples = 0;
        /* Round both edges down. The next box starts right where this
         * one ends, so even the last source row contributes exactly once. */
        for (int v = y * COVER_SIZE / TILE_SIDE; v < (y + 1) * COVER_SIZE / TILE_SIDE; ++v) {
            /* Advance across this row of the box, excluding its right edge. */
            for (int u = x * COVER_SIZE / TILE_SIDE; u < (x + 1) * COVER_SIZE / TILE_SIDE; ++u) {
                unsigned color = pixels[v * COVER_TEXTURE_SIZE + u];
                /* PSP RGB565 puts red in the low five bits, then six green. */
                red += color & 31;
                green += (color >> 5) & 63;
                blue += color >> 11;
                ++samples;
            }
        }
        /* Pixel 64 starts a new strip at (168,1). None of these writes
         * touch the large square that Now Playing will sample. */
        int offset = (i / TILE_STRIP) * COVER_TEXTURE_SIZE + COVER_SIZE + i % TILE_STRIP;
        pixels[offset] = red / samples | (green / samples << 5) | (blue / samples << 11);
    }
}
```

</details>

### [`cover_tile`](../src/audio/cover.c#L182)

Row 8 reuses the space once used by row 0. Until the new image arrives a folder icon avoids showing the previous album there.

<details>
<summary>Read the full function</summary>

```c
int cover_tile(int index, int line, TextureRegion *region) {
    int slot = line % TILE_SLOTS;
    wanted[slot] = index + 1;
    /* Slot ownership matters even if two covers have the same dimensions. */
    if (loaded[slot] != wanted[slot]) return 0;
    *region = (TextureRegion){&tile_page, 0, slot * TILE_SIDE, TILE_SIDE, TILE_SIDE};
    return 1;
}
```

</details>

### [`cover_request_tile`](../src/audio/cover.c#L198)

Main checks eight small numbers. A verified cover for a requested row creates one read job. A missing cover leaves time for other work.

<details>
<summary>Read the full function</summary>

```c
int cover_request_tile(void) {
    /* Inspect each slot once and hand over at most one album per poll. */
    for (int i = 0; i < TILE_SLOTS; ++i) {
        int id = wanted[i];
        /* Zero has no row. A completed or failed request needs no work. */
        if (id && abs(loaded[i]) != id && atomic_load(&prepared[id - 1])) {
            /* The same cover can appear at the top and in Albums.
             * Keep the destination alongside this one outstanding job. */
            requested_slot = i;
            requested = id;
            return 1;
        }
    }
    return 0;
}
```

</details>

### [`cover_read_tile`](../src/audio/cover.c#L221)

Skip 168 colors in each of the first four rows. Four strips of 64 colors make 256, exactly enough for the little square.

<details>
<summary>Read the full function</summary>

```c
void cover_read_tile(void) {
    const char *folder = collections.paths[requested - 1];
    char path[sizeof(ART_DIRECTORY "/00000000.art")];
    snprintf(path, sizeof(path), ART_DIRECTORY "/%08x.art", tile_key[requested - 1]);
    success = 0; /* A previous album's reply must never count as this one. */
    int file = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* No handle to close when the cache file has disappeared. */
    if (file < 0) return;
    CoverHeader header;
    unsigned short rows[TILE_ROWS][COVER_TEXTURE_SIZE];
    /* A hash collision must never show another album's picture. Check
     * the exact directory, including the slash before a song's name. */
    if (sceIoRead(file, &header, sizeof(header)) == sizeof(header)) {
        size_t length = strlen(folder);
        const char *name = header.key.folder;
        int album = header.key.version == ARTWORK_VERSION && !strncmp(name, folder, sizeof(header.key.folder));
        int track = header.key.version == SONG_ART_VERSION && !strncmp(name, folder, length) &&
                    name[length] == '/' && memchr(name + length, 0, sizeof(header.key.folder) - length) &&
                    !strchr(name + length + 1, '/');
        /* Read colors only after identifying a picture from this album. */
        success = (album || track) && sceIoRead(file, rows, sizeof(rows)) == sizeof(rows);
    }
    sceIoClose(file);
    /* Each successful pass supplies four more rows of the small picture. */
    for (int i = 0; success && i < TILE_ROWS; ++i)
        memcpy(reply + i * TILE_STRIP, rows[i] + COVER_SIZE, TILE_STRIP * sizeof(*reply));
}
```

</details>

### [`cover_accept_tile`](../src/audio/cover.c#L255)

Scroll by eight items while a read is in progress. The slot now wants a different album. The obsolete answer must never replace the new picture.

<details>
<summary>Read the full function</summary>

```c
void cover_accept_tile(void) {
    /* Main saved this line's slot before handing the job to the worker. */
    int slot = requested_slot;
    /* A newer request for the same slot still needs its own turn. */
    if (wanted[slot] != requested) return;
    loaded[slot] = success ? requested : -requested;
    /* Make all 512 bytes visible to the graphics chip before drawing. */
    if (success) {
        memcpy(tiles[slot], reply, sizeof(reply));
        sceKernelDcacheWritebackRange(tiles[slot], sizeof(reply));
    }
}
```

</details>

### [`update_collections`](../src/screens/file_browser_screen.c#L331)

Try Up on the Now Playing shortcut. The shortcut counts as index -1,
so Up reaches the final album. Down from that album returns to -1.
Only after choosing the row do we count the separator lines.

With two lists the second mix and first album are adjacent choices. One Down crosses the Albums heading. A second press is needed to open the folder.

<details>
<summary>Read the full function</summary>

```c
static int update_collections(unsigned int actions) {
    /* The worker may still be sorting. Back has no parent here. */
    if (!collections_ready() || (actions & ACTION_BACK)) return 0;
    CollectionLayout map = collection_layout();
    /* The shortcut can disappear while an album ends. Resolve the
     * visible selection before opening options, even on an empty card. */
    if (!map.queue && collection_row < 0) collection_row = 0;
    /* Create remains available when there are no saved lists or songs. */
    if (actions & ACTION_CONTEXT) return playlist_menu_update(actions, collection_row, 1);
    /* Without a queue or discovered music even Cross has no destination. */
    if (!map.lines) return 0;
    int top = map.queue ? -1 : 0;
    int old = collection_row;
    /* Wrap among choices, never the section headings. Down on the
     * final album returns to the shortcut when present, else row zero. */
    collection_row = controls_list_row(actions, collection_row, top, collections.count);
    int line = collection_line(map, collection_row);
    /* Keep the heading visible at the top. */
    if (collection_row == top) collection_first = 0;
    /* Scroll just enough to reveal the new highlight at either edge. */
    if (line < collection_first) collection_first = line;
    /* For example, line 8 needs a window beginning at line 1. */
    if (line >= collection_first + ROWS) collection_first = line - ROWS + 1;
    /* Moving alone never changes the playing queue. */
    if (!(actions & (ACTION_CONFIRM | ACTION_OPEN_FOLDER))) return old != collection_row;
    inside = 1;
    /* A queue borrowed from Browse can begin with directories. Skip
     * those rows so position 2 after three folders opens entry 4.
     * For position 9 start at song 2 to fit song 9 in the eighth slot. */
    if (collection_row < 0) {
        int start = map.queue->directories;
        int offset = app_state.queue.position - 1;
        songs = (ListCursor){.listing = map.queue, .selected = start + offset,
                             .first = start + (offset < ROWS ? 0 : offset - ROWS + 1)};
        /* The queue already holds the exact order, including repeats. */
        return 1;
    }
    songs = (ListCursor){0};
    FolderKind kind = collection_row < collections.mixes ? CUSTOM_LIST : ALBUM_FOLDER;
    /* Protect Browse and the playing queue until the new songs arrive. */
    if (!file_worker_scan(folder_queue_scan_target(browser.listing), collections_path(collection_row), kind))
        songs.notice = FOLDER_OPEN_ERROR;
    return 1;
}
```

</details>

### [`draw_collection`](../src/screens/file_browser_screen.c#L599)

Both repeat icons use the same 12-pixel space and five-pixel gap. Only
the Now Playing heading reserves those 17 pixels, and only while a repeat
mode is active. Enabling Repeat song replaces the arrows with a numbered pair.

Without a queue, two headings put album zero on line four after two mixes. With a queue that album moves to line six. Missing artwork leaves the title and arrow in place.
Try Walk.M3U and Walk.m3u8. Both captions read Walk. The last dot
in the original filename determines which badge appears, and moving
the highlight picks the matching selected drawing.

<details>
<summary>Read the full function</summary>

```c
static void draw_collection(int line, int y, int active, CollectionLayout map) {
    const char *text = NULL; /* A missing caption means this is a selectable row. */
    /* Each present section puts its label just above the first item.
     * Check the group size so a missing group cannot steal another line. */
    if (map.queue && !line) text = ui.now_playing;
    /* A lone ordinary group has no heading. */
    if (map.headings && collections.mixes && line == map.mixes - 1) text = ui.playlists;
    /* Albums occupy the remaining lines, if any. */
    if (map.headings && map.albums < map.lines && line == map.albums - 1) text = ui.albums;
    /* Only the first heading can show a repeat symbol. */
    if (text) {
        /* The loop belongs only to the very first heading. Center the
         * words and icon as one group so the two rules stay balanced.
         *   rule | 12 gap | title | 5 gap | 12 icon | 12 gap | rule */
        int loop = map.queue && !line && app_state.repeat != REPEAT_OFF;
        int width = 7 * (int)strlen(text); /* One byte per translated glyph. */
        int x = (480 - width - (loop ? 17 : 0)) / 2;
        /* Repeat the designer's line on either side. Subtract the left
         * margin (14) and the gap (12) from the centered title position.
         * With a long translation the title can leave no room for lines. */
        int span = x - 26;
        /* When the sheet is unavailable, the heading alone still identifies
         * the group. Both strips have the same owner and the same length. */
        if (span > 0) {
            framebuffer_strip(BACKGROUND_DIVIDER, 14, y + 10, 0, span);
            framebuffer_strip(BACKGROUND_DIVIDER, 492 - x, y + 10, 0, span);
        }
        framebuffer_text(x, y + 6, text, MUTED);
        /* Icon coordinates name its center, six pixels beyond the gap. */
        if (loop) {
            /* The same 12-pixel slot fits plain arrows or arrows with a 1. */
            ThemeIcon icon = app_state.repeat == REPEAT_ONE ? ICON_LOOP_ONE : ICON_LOOP;
            framebuffer_icon(icon, x + width + 11, y + 10);
        }
        return;
    }
    /* For a shortcut the path and kind are known even if the catalog
     * filled up. Only an album picture needs its ordinary catalog index. */
    int shortcut = map.queue && line == 1;
    int mix = shortcut ? map.queue->kind == CUSTOM_LIST : line < map.albums;
    int index = -1; /* A shortcut to a mix needs no catalog lookup. */
    const char *path;
    /* A shortcut always names the source of the queue. */
    if (shortcut) {
        path = map.queue->path;
        /* An edited or restored queue keeps its original label. Look
         * at the suffix to keep the M3U badge without linking the file. */
        if (map.queue->kind == RAM_QUEUE) {
            const char *dot = strrchr(path, '.');
            mix = dot && (!strcasecmp(dot, ".m3u8") || !strcasecmp(dot, ".m3u"));
        }
        /* Only folders have cached album pictures. */
        if (!mix) index = queued_album(path);
    } else {
        /* A mix has a visible item number. A thumbnail always uses the
         * same album slot even when the playlist count changes. */
        index = mix ? line - map.mixes : line - map.albums;
        path = mix ? collections_path(index) : collections.paths[index];
    }
    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    TextureRegion tile; /* Only a successful lookup initializes these coordinates. */
    size_t bytes = strlen(name); /* Exclude the mix extension before translating. */
    /* Hide the extension in the caption. The stored path stays intact. */
    if (mix) {
        const char *dot = strrchr(name, '.');
        /* Keep all bytes before the last dot, even for wide characters. */
        if (dot && dot > name) bytes = dot - name;
        /* Discovery accepts both extensions in any letter case. Read
         * the real suffix before clipping the caption. Walk.M3U and
         * Walk.m3u8 must stay distinguishable even on the blue row. */
        if (dot && !strcasecmp(dot, ".m3u")) {
            framebuffer_icon(active ? ICON_M3U_SELECTED : ICON_M3U, 20, y + 10);
        } else {
            /* The only other extension admitted by the scan is M3U8. */
            framebuffer_icon(active ? ICON_M3U8_SELECTED : ICON_M3U8, 20, y + 10);
        }
    } else if (index >= 0 && cover_tile(index, line, &tile)) {
        /* Two pixels of breathing space remain above and below the picture. */
        framebuffer_draw_region(12, y + 2, &tile);
    } else {
        /* A missing or pending picture never hides the album name. */
        framebuffer_icon(active ? ICON_FOLDER_SELECTED : ICON_FOLDER, 20, y + 10);
    }
    char label[3 * 58 + 1]; /* Even a three-byte symbol per step fits. */
    music_filename(label, sizeof(label), name, bytes);
    framebuffer_music(40, y + 6, label, 58, active ? SELECTED_TEXT : INK, 0);
    framebuffer_text(460, y + 6, ui.arrow, active ? SELECTED_TEXT : ACCENT);
}
```

</details>

### [`checkPlaylists`](../tests/ppsspp-navigation.mjs#L1926)

First create Playlist 01 on the temporary emulator card. Check the header, save the next number and try Cancel on the deletion prompt. Remove that new file and compare every pixel with the original two-mix screen. Then play songs with the same filename from two different albums. The cover changes from blue to red to blue. The paused shortcut highlights row 3 despite the matching name in row 1.

<details>
<summary>Read the full function</summary>

```js
async function checkPlaylists() {
    await press('rtrigger');
    // Check the permanent overlay independently of Classic's solid colors.
    const menuPage = readFileSync(theme + 'menu_a.rgb565');
    const actual = await request('memory.read', {address: 0x040dc000, size: 128 * 1024});
    assert.ok(Buffer.from(actual.base64, 'base64').equals(menuPage));
    const mixed = await capture('mixed', 'dbb8dbd19788539097f5161ebd3b3ea8ef5f16288ed7d95bb607f6868df452b8');
    await press('cross');
    await capture('mixSongs', '8522263a20877be197d08da857e8293ad236ca271c78d8d02aa95d479a00867a');
    assert.equal(outputs().length, 0);
    await press('left');
    await capture('mixedAgain', mixed);
    await press('down');
    // Work.m3u now has its own selected badge below Walk.M3U8.
    await capture('shortExtension', 'ab1e44009ddf77d206a952e464a0892320af1ed260295bc446b01af5f59d5a52');
    await press('down');
    await capture('firstAlbum', '6edc1eced528cd6a312099da8575ba9b353364c2980eadc01ad0a1f071d05353');
    // START offers Add first, then Create. The shoulder press must stay
    // inside the modal. A second creation should propose number 02.
    const music = process.argv[2] + '/.ppsspp/MUSIC/';
    const created = music + 'Playlist 01.m3u8';
    await request('input.buttons.send', {buttons: {select: false}});
    await press('start');
    await press('ltrigger');
    await capture('albumOptions', 'ff3f12af398805b106eec8b240de0b582bc59336530ce368d178cb022118d90b');
    await press('down');
    await press('cross');
    // The debugger sees the plain dark surface under the native
    // keyboard. Finish without typing to choose Playlist 01 directly.
    const keyboard = await capture('keyboard', 'cbb34fe07d029d0168aa50f3bf43f1dda56c236ca55b3587dc9e8c8ecf2fc58f');
    await press('start');
    const saved = await capture('created', 'd8439d8b676db47229c76a2b240c57599656337df9967ec33b68a99ebf3262f7');
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n');
    // A new mix has no rows. Opening it should never tell the
    // listener to add music to the card or to restart the player.
    await press('cross');
    await capture('emptyMix', '593846512945257c85f209d74bb9c9e9b985d91740b0bc9b56e01a9dc7f85368');
    assert.equal(outputs().length, 0);
    await press('circle');
    // Browse supplies the first entry. Cancelling must leave just the
    // header. Two deliberate confirmations must produce two full lines.
    for (const key of ['rtrigger', 'right', 'start']) await press(key);
    const actions = await capture('songActions', '4439cb53297a65b91cf7905f718cf779eb169025bbef3aa744dc484d0fc959b1');
    await press('cross');
    await capture('picker', '966ffee6419c33e581a8a98f5147884f2c2a57e5d8b096adf29876eba7a0723e');
    await press('circle');
    await capture('songBack', actions);
    await press('circle');
    const entry = 'Album/First song.mp3\n';
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n');
    for (let copies = 1; copies <= 2; ++copies) {
        await press('start');
        await press('cross');
        await press('cross');
        assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + entry.repeat(copies));
    }
    // Reopen the result. The second row must use its real album path
    // even when copying from a playlist back into the same playlist.
    for (const key of ['ltrigger', 'cross', 'down']) await press(key);
    await capture('repeatRows', '828b8f6aa060950a901c1878d400d8d562db2352d5dd5da6fd40f7e3e92a6eb9');
    await press('start');
    await press('cross');
    await press('cross');
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + entry.repeat(3));
    assert.equal(outputs().length, 0);
    await press('circle');
    await press('start');
    await capture('options', '0d16c70d06e24247d475aacffc019c0972ab45225dced4f864eec9f82064b183');
    await press('down');
    await press('cross');
    await capture('secondKeyboard', keyboard);
    // PPSSPP uses Circle as backspace inside its keyboard. Submit
    // another blank name, check the increment and remove the new mix.
    await press('start');
    const second = music + 'Playlist 02.m3u8';
    await delay(400);
    assert.equal(readFileSync(second, 'utf8'), '#EXTM3U\n');
    for (const key of ['start', 'down', 'down', 'down', 'cross', 'down', 'cross', 'up']) await press(key);
    await capture('firstAgain', saved);
    assert.ok(!existsSync(second));
    // Cross defaults to Cancel. Only a deliberate second Down can
    // approve deletion, and the original two mixes must survive it.
    for (const confirm of [false, true]) {
        await press('start');
        await press('down');
        await press('down');
        await press('down'); // Pass Shuffle to reach Delete.
        await press('cross');
        await capture(confirm ? 'confirmAgain' : 'cancel', '3314a61c0ca283a7d4e0ac8b38b3bbabc5e253d100c11e63c600daed107c0964');
        if (confirm) await press('down');
        await press('cross');
        await capture(confirm ? 'restoredMix' : 'kept', confirm ? mixed : saved);
        assert.equal(existsSync(created), !confirm);
    }
    assert.ok(existsSync(music + 'Mixes/Walk.M3U8') && existsSync(music + 'Work.m3u'));
    await press('down');
    await press('down');
    await press('right');
    await request('input.buttons.send', {buttons: {start: true}});
    await delay(100);
    await press('circle'); // Dismiss the destination list while START stays down.
    await capture('playlistTracks', '351d9af7b162094adf3fbe19f9fd8474a20eab76058093426061dd39e5fb2378');
    assert.equal(outputs().length, 0);
    await press('circle');
    await press('up');
    await press('up');
    await press('cross');
    await press('cross');
    await checkTone();
    await press('ltrigger');
    await capture('liveCover', 'ed5e779a335cc298a903e4c6a3fa7a344e73ba020016bb31bd1abbdde8d1f124', 'progress');
    await press('right');
    await checkTone();
    await capture('albumCover', 'f5b28669c5d6ae9f50d187ef6cc320affafd70d4497ad8fe462441d389359bb2', 'progress');
    await press('right');
    await checkTone();
    await capture('repeatCover', 'f11280f0f8908d47c4f1d40d7bafc6ad1333275d7b1a3e78638680cecb401bd5', 'progress');
    // The first and third lines are the same file. Opening the paused
    // shortcut should highlight the third without sending any new samples.
    await press('cross');
    const quiet = outputs().length;
    await press('rtrigger');
    await press('circle');
    await press('up');
    await capture('pinnedMix', '693e71a5e3f1c79a2803311bcf2312aab3943b59c68be6d934dca6ab6bbb2cdb', true);
    await press('cross');
    await capture('currentMixSong', '66b5a5655a40c47f8ba548bf890d85f71504a56ab597506f76ca05651fec09eb', true);
    assert.equal(outputs().length, quiet);
    assert.equal(releases(), 2);
    // Work is a one-song mix. After the last note its regular row stays
    // available, while Now Playing and its shortcut both disappear.
    await press('circle');
    await press('down');
    await press('down');
    await press('cross');
    await press('cross');
    for (let i = 0; i < 100 && releases() < 4; ++i) await delay(50);
    assert.equal(releases(), 4);
    await press('circle');
    await capture('mixEnded', 'ab1e44009ddf77d206a952e464a0892320af1ed260295bc446b01af5f59d5a52');
    await press('ltrigger');
    await capture('emptyAfterMix', emptyPlayer);
    // The same selection in Browse can add to either file type.
    // Check the original BOM, comments and line endings byte for byte.
    await request('input.buttons.send', {buttons: {start: false}});
    await press('circle');
    const nested = music + 'Mixes/Walk.M3U8';
    const before = readFileSync(nested, 'utf8');
    for (const key of ['down', 'start', 'cross', 'cross']) await press(key);
    const next = 'Album/Test tone.mp3\n';
    assert.equal(readFileSync(nested, 'utf8'), before + '../' + next);
    for (const key of ['start', 'cross', 'down', 'cross']) await press(key);
    assert.equal(readFileSync(music + 'Work.m3u', 'utf8'), entry + next);
    // Creating from a song must include that song immediately.
    for (const key of ['start', 'cross', 'down', 'down', 'cross']) await press(key);
    await capture('createWithSong', keyboard);
    await press('start');
    await delay(400);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next);
    // Start the single saved tone and keep Cross down until START
    // opens its menu. In turbo mode a gap can trigger an idle fade.
    for (const key of ['ltrigger', 'up', 'up', 'cross']) await press(key);
    await request('input.buttons.send', {buttons: {cross: true}});
    await delay(350);
    await checkTone();
    const beforeAdd = outputs().length;
    await request('input.buttons.send', {buttons: {start: true}});
    await delay(150);
    await request('input.buttons.send', {buttons: {cross: false}});
    // Let the game sample the release before confirming the destination.
    await delay(150);
    await press('cross');
    await press('cross');
    // Now Playing comes first. Its extra copy stays in memory.
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next);
    assert.ok(outputs().length > beforeAdd && releases() === 4);
    // The source still shows one song. Only the shortcut has two.
    await press('square');
    const original = await capture('unchangedMix', null, true);
    for (const key of ['circle', 'up', 'cross']) await press(key);
    const extended = await capture('extendedShortcut', null, true);
    assert.notEqual(original, extended);
    // Export the private order as a new list with the default name.
    await request("input.buttons.send", {buttons: {start: false}});
    for (const key of ['circle', 'start', 'down', 'down', 'cross']) await press(key);
    await capture('copyKeyboard', keyboard);
    await press('start');
    await delay(400);
    assert.equal(readFileSync(second, 'utf8'), '#EXTM3U\n' + next.repeat(2));
    // Return to the shortcut. Cancel protects the one-song file, then
    // a second visit deliberately replaces it with both copies.
    for (const key of ['up', 'up', 'start', 'down', 'down', 'down', 'cross', 'cross', 'cross']) await press(key);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next);
    for (const key of ['start', 'down', 'down', 'down', 'cross', 'cross', 'down', 'cross']) await press(key);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next.repeat(2));
    assert.equal(releases(), 4);
    // Album and Browse folder insert the same three direct songs.
    // The queue is paused throughout. An export preserves both repeats.
    const album = entry + next + 'Album/Very short.mp3\n';
    for (const key of ['down','down','down','down','down','start','cross','down','cross']) await press(key);
    await delay(250);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next.repeat(2) + album);
    for (const key of ['rtrigger','left','start','cross','down','cross']) await press(key);
    await delay(250);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next.repeat(2) + album.repeat(2));
    // Append a whole saved list to the queue, then save it to a different file.
    for (const key of ['ltrigger','up','up','up','up','start','cross','cross']) await press(key);
    await delay(300);
    for (const key of ['up','start','down','down','down','cross','down','cross','down','cross']) await press(key);
    await delay(300);
    assert.equal(readFileSync(second, 'utf8'), '#EXTM3U\n' + next.repeat(4) + album.repeat(2));
    assert.equal(releases(), 4);
    // Remove only occurrence 3 from the saved eight-song mix.
    for (const key of ['down','cross','down','down','start']) await press(key);
    await capture('removeActions', null, true);
    for (const key of ['down','cross']) await press(key);
    await delay(300);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next.repeat(3) + 'Album/Very short.mp3\n' + album);
    // Remove a different occurrence from the queue. The song remains paused.
    for (const key of ['circle','up','cross','down','start','down','cross']) await press(key);
    await capture('shorterQueue', null, true);
    assert.equal(releases(), 4);
    // Remove the current row. The next tone must actually play.
    for (const key of ['up','start','down','cross']) await press(key);
    await delay(350);
    await checkTone();
    await press('square');
    await capture('nextAfterRemoval', null, true);
    assert.equal(readFileSync(second, 'utf8'), '#EXTM3U\n' + next.repeat(4) + album.repeat(2));
    assert.doesNotMatch(log(), /Bad memory access/);
    console.log('PASS playlist order, mixed albums and repeated song');
}
```

</details>

### [`folder_queue_current`](../src/audio/folder_queue.c#L83)

Stop leaves a valid song number. A new launch without a bookmark has zero instead. Only the first case needs a shortcut.

<details>
<summary>Read the full function</summary>

```c
const MusicFolder *folder_queue_current(void) {
    /* Stop closes the decoder but leaves the song number intact. A
     * zero position means there is no song for the shortcut to open. */
    return app_state.queue.position ? order : NULL;
}
```

</details>

### [`collection_layout`](../src/screens/file_browser_screen.c#L295)

With one queue, two mixes and one album, the shortcut is on line 1, the mixes start at 3 and the album starts at 6. Removing the mixes moves the album to line 3.

<details>
<summary>Read the full function</summary>

```c
static CollectionLayout collection_layout(void) {
    CollectionLayout map = {.queue = folder_queue_current()};
    int albums = collections.count - collections.mixes;
    /* An empty group takes no heading. A lone queue keeps its own label. */
    map.headings = map.queue || (collections.mixes && albums);
    map.mixes = (map.queue ? 2 : 0) + (map.headings && collections.mixes);
    map.albums = map.mixes + collections.mixes + (map.headings && albums);
    map.lines = map.albums + albums;
    return map;
}
```

</details>

### [`collection_line`](../src/screens/file_browser_screen.c#L315)

Down from the shortcut moves from item −1 to 0. With two mixes the blue bar jumps from line 1 to 3, skipping the Playlists label.

<details>
<summary>Read the full function</summary>

```c
static int collection_line(CollectionLayout map, int item) {
    /* The shortcut always follows its own heading on line zero. */
    if (item < 0) return 1;
    /* Each starting line already accounts for any headings above it. */
    return item < collections.mixes ? map.mixes + item : map.albums + item - collections.mixes;
}
```

</details>

### [`queued_album`](../src/screens/file_browser_screen.c#L569)

A mix points at songs from several folders. Only a folder queue uses this search. The complete path distinguishes two identically named albums.

<details>
<summary>Read the full function</summary>

```c
static int queued_album(const char *path) {
    static int last = -1; /* Main remembers one index, never a reusable folder address. */
    /* Check the new length before reading a slot from the previous list. */
    if (last >= 0 && last < collections.albums && !strcmp(path, collections.paths[last])) return last;
    /* Skip mixes and try one album per pass until a match or the end. */
    for (int i = 0; i < collections.albums; ++i) {
        /* Save the match for next frame and stop looking immediately. */
        if (!strcmp(path, collections.paths[i])) {
            last = i;
            return i;
        }
    }
    /* The folder icon is still safe for an unindexed album. */
    return -1;
}
```

</details>

### [`folder_queue_clear`](../src/audio/folder_queue.c#L442)

A zero count makes Now Playing use its empty view. Clearing the pointer leaves the album entries intact, so Browse can still highlight a song.

<details>
<summary>Read the full function</summary>

```c
void folder_queue_clear(void) {
    /* With no order or song number, Play cannot reuse the old filename.
     * A zeroed TrackInfo drops our borrowed cover and empties every
     * label. The file worker continues to own the actual pixels. */
    order = NULL;
    app_state.repeat = REPEAT_OFF; /* An empty player has nothing to repeat. */
    app_state.queue = (QueueSelection){0};
    app_state.track = (TrackInfo){0};
}
```

</details>

### [`file_browser_queue_ended`](../src/screens/file_browser_screen.c#L987)

Try letting a song finish inside the shortcut. Item −1 disappears with the queue. The same song opened through Albums has a real catalog index and can keep its list open.

<details>
<summary>Read the full function</summary>

```c
void file_browser_queue_ended(void) {
    /* Only the shortcut uses item -1. Its rows lose their purpose at
     * the end, so release the tab's reference and show the top again. */
    if (collection_row < 0) {
        inside = 0;
        songs = (ListCursor){0};
        collection_first = 0;
    }
    /* Ordinary items keep their catalog indices. Fit the highlight
     * around the remaining headings without sending an Open command. */
    update_collections(0);
}
```

</details>
