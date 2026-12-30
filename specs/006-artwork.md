# 006 · From a folder or MP3 picture to a PSP texture

[Function index](functions/README.md) · [Measured costs](004-mvp-alignment.md#step-6-evidence) · [Playback tests](003-playback-tests.md#folder-artwork)

## Embedded MP3 front covers

Put two MP3s with different covers in one album. With a working
`cover.jpg`, `cover.jpeg` or `cover.png`, both songs show that picture.
The startup worker checks the three names in that order. A usable image
ends the search for the whole folder. Remove it and restart. Now each
song gets its own picture and Playlist uses the first successful one in
directory order. A song with no usable front picture shows the theme
placeholder, even if its neighbor supplies the album miniature.

An MP3 can start with a block of information called an ID3 tag.
Inside that tag, an attached picture has the name `APIC`. Follow
[mp3_front_cover](#mp3_front_cover) to see the worker skip text and
[picture_range](#picture_range) to see how it skips a back cover.
The graphics module receives two numbers instead of a copy of the image.

```text
Example MP3 file positions in bytes
0             100                     5100
| tag headers | JPEG, 5,000 bytes     | more text | music ... |
              ^ start                 ^ reader stops here
```

After a read of 4,096 bytes, [read_picture_bytes](#read_picture_bytes)
can deliver only 904 more. The next request sees the end of the picture.
The MP3 remains unchanged. A saved hit bypasses the picture search and
conversion. [cover_publish](#cover_publish) lets the title and picture
change together even when the two songs share a folder.

This first pass accepts ordinary ID3v2.3 and v2.4 front pictures (type 3)
with JPEG or PNG bytes. It checks up to 128 frames. The description and
first eight image bytes must fit the first 1,024 bytes of the picture
frame. It skips extended or unsynchronized tags and transformed frames.
The first recognized front picture gets one decode attempt. Image size
limits match folder covers. A full song path must fit 1,023 bytes plus
the final zero. Failures leave the music available. There is no permanent
record for an invalid picture, so startup may try it again next time.

### Verification

[checkEmbedded](#checkembedded) exercises shared, separate, cached and
broken folder pictures in the packaged EBOOT. See the examples below
for the four songs and the colors to expect. The existing theme supplies
the fallback and the existing Art indicator uses the chosen dictionary.
This change adds no text, icons or controls.

- **PPSSPP** passed four launches with four tracks each. Green appeared
  on every track with the folder image. The other three launches showed
  red, blue and two placeholders. The miniature came from the shared image
  or a valid front picture. With the cache warm, only the deliberately
  truncated JPEG retried conversion. All original MP3 checksums matched.
  The separate 24-album test missed audio startup on a single pinned CPU
  core, then passed with normal scheduling. The cause remains unknown.
  All six device indicator comparisons passed.
- **PSPLink on PSP-3000** showed the folder image first, a red JPEG
  without it, red again with the converter temporarily unavailable and a
  blue PNG with a broken folder image. Back-only and truncated pictures
  showed YAPMP. A temporary album showed the red miniature. A screenshot
  run stalled on Loading with the audio thread in `SceMediaEngineRpcWait`.
  After reset, with no capture before pause, song 1 reached 00:02 in red.
  In a new run, switching to song 2 reached 00:03 in blue. Both files
  matched their originals byte for byte. The temporary album was removed.
- **Build parity** checked matching Classic files, language dictionaries
  and artwork module in the development and packaged outputs. Launching
  an installed copy of this revision from the PSP menu remains pending.
- **Listener check** on PSP-3000 confirmed that Kimiko Ishizaka’s
  portrait appeared in Now Playing with only the MP3 in the demo folder.
  Playback controls and the volume bar received no separate verdict this
  time. [Song row thumbnails](../TODO.md#album-artwork) are deferred.

## When do we decode again?

Start Kaizin while the player is still checking your albums. The song can
start immediately. On either tab, three moving dots beside **Art** mean the
worker is preparing a picture. If Kaizin is missing its picture, the placeholder
can fill in while the track keeps playing. Switch to Under Blue first and
Kaizin's finished picture goes into the cache without replacing Under Blue.

```mermaid
flowchart TD
    A[Show saved names if available] --> S[Check folders and publish changed names]
    S --> B[File worker has a free turn]
    B --> C{Another album with a song?}
    C -->|No| D[Free the picture scratch page]
    C -->|Yes| E{Picture needs conversion?}
    E -->|No| B
    E -->|Yes| F{Enough free RAM?}
    F -->|No| G[Keep folder and recheck RAM in one second]
    G --> F
    F -->|Yes| H[Show Art and borrow reader for one picture]
    H --> I[Stop and unload reader]
    I -->|Complete| J[Save under cache/artwork and update matching placeholder]
    I -->|Interrupted| B
    I -->|Broken picture| B
    J -->|Budget reached| D
    J -->|Room remains| B
    K[Song selected] --> L{RAM page or verified saved rows?}
    L -->|Yes| M[Show cover]
    L -->|No| N[Keep playing with placeholder]
    J -->|Matches selected folder or exact MP3| M
```

[file_worker_poll](005-file-worker.md#file_worker_poll) gives folder lists,
song details and badges priority. One idle turn walks at most 64 directory
entries during indexing. Artwork checks one folder or one candidate MP3 per turn. The worker follows Browse's first accessible music root, including nested folders.
Once the sorted [collection index](playlist.md) is visible, it prepares
the optional demo and then the albums. A memory wait leaves names usable.
A supported filename is enough to identify an album. Photos alone do not
trigger conversion. After indexing, the picture pass keeps one directory open at a time
while it checks MP3s. Sleep preparation or exit closes that handle.

The walk runs once. A skip or a new folder request can interrupt a reader
between rows. Its folder stays pending until the worker gets another turn.
After the walk finishes, a missing or changed picture waits until relaunch.
A cache hit checks all saved rows, so a cold launch can read up to the cache
budget even when no conversion is needed. Song selection alone never loads
the reader. A second song with a shared folder picture skips even the disk read.

### What stays in memory?

The graphics chip reads the usual 128 KiB page from system RAM. After the
[library walk](library-refresh.md), the picture reader uses a separate
128 KiB scratch page from the existing 4 MiB heap. On a matching cache
header the worker temporarily borrows 84 KiB to check the new rows.
Main releases them between frames after a song change. No additional
VRAM is needed.
A failed scratch allocation postpones the walk. A missing reader leaves
music and valid entries available.

[cover_has_room](#cover_has_room) checks the PSP's available user memory
before each reader load. The 12 MiB private heap plus an 800 KiB allowance
for code and data must fit together. The player also leaves 6 MiB free
for audio and system work. These are conservative admission thresholds.
They do not reserve RAM or guarantee that a later allocation will succeed.

In the MP3 test, PPSSPP reported `0x012f6900` free during playback,
38,656 bytes below the former 19 MiB cutoff. The difference between
`0x01302900` before loading and `0x00651000` after loading was the 12 MiB
heap plus 710.25 KiB. Allowing 800 KiB for the module keeps extra room for
growth. The check after loading still requires the full 6 MiB margin.

| Free in total | Largest gap | Result |
| ---: | ---: | --- |
| 20 MiB | 10 MiB | Wait for a continuous block of at least 12.78125 MiB |
| 15 MiB | 14 MiB | Wait for at least 18.78125 MiB free in total |
| 20 MiB | 14 MiB | Try the reader and check the 6 MiB margin again after startup |

If a check fails, the worker keeps the current album and checks RAM at most
once per second. Later albums wait behind it. Folder and song requests can
still read existing cache entries. A reader that starts is stopped and
unloaded before the worker saves the rows. The dots stop too. A load or
decode failure leaves a placeholder until the next launch.

### What stays on the card?

Each file under `cache/artwork/` in the application folder is named
with eight hexadecimal digits derived from the folder or MP3 path. Compare the
full path in the header too. If two paths share a filename, one entry may
replace the other, but the wrong cover cannot pass that path check.

| Part of a version 2 or 3 file | Bytes | Why keep it? |
| --- | ---: | --- |
| Header | 1,120 | Path, up to three source sizes and dates, layout, version and checksum |
| RGB565 rows | 86,016 | 168 rows × 256 stored colors × 2 bytes |
| Total | 87,136 | Header and complete rows verified before publication |

Version 2 puts a [16 × 16 thumbnail](playlist.md#where-the-thumbnails-go)
in four strips beside the visible square. The checksum covers both sizes.
Version 3 marks a song entry with the same layout. Its first source
records the MP3 size and date. Existing version 2 folder entries stay valid.

At a compile-time budget of 64 MiB, 770 files fit by byte count.
Reserve one place for `pending.tmp`, leaving 769 pictures shared between folders and songs. This counts
file contents. Filesystem allocation units and directory entries can
occupy additional card space. A list of 769 numbers costs 3,076 bytes in
RAM. To avoid repeatedly evicting the first albums on every startup, the
conversion pass stops after 769 usable pictures including cache hits. Albums beyond
that point can still use existing entries. Each verified visit moves its number to the newest end. When full, evict
the least recently visited entry. Across restarts the untouched entries
start in directory order to avoid writing access history to the card.

Replacing or removing a source is checked on the next folder change
or relaunch. A replacement preserving both the size and the filesystem
timestamp can evade this check. Choose [Force rebuild cache](cache-rebuild.md) to regenerate these entries during playback. Startup repairs missing or damaged entries within the same budget.
An interrupted replacement may require another conversion. The originals
are opened for reading only.

## Read this path first

How can the old cover stay visible while the player starts making a
new one? There are two copies serving different purposes. The finished
screen is already in video memory, where the LCD reads it. The original
picture used to draw that screen lives in ordinary memory. Once the
[graphics chip finishes drawing](functions/framebuffer.md#finish_list),
we can change the original without changing the picture on the LCD.

1. On a skip, [play_track](002-folder-playback.md#play_track) keeps the
   last complete labels and folder picture visible while the file thread
   prepares the next record. On a folder change it calls
   [track_info_defaults](003-now-playing.md#track_info_defaults) to
   release the old picture. A frame drawn while the new folder's picture
   is loading can show the placeholder.
2. [file_thread](005-file-worker.md#file_thread) receives the full song path.
   [track_info_load](003-now-playing.md#track_info_load) reads the text
   from the song and tells [cover_load](#cover_load) which folder and, for MP3, which song to
   search. Reading the title cannot move the audio thread's place in the
   song because the two threads open the file separately.
3. If the complete picture for this folder is still in memory, reuse it.
   Otherwise check the saved header and rows. Only the startup walk can
   repair a miss. When there is enough memory, the module
   tries `cover.jpg`, `cover.jpeg` and `cover.png` in that order.
   The first byte selects a decoder. Large JPEGs are reduced during
   decoding. PNG keeps its 512-pixel limit on each edge.
4. During conversion the image reader gives us one row at a time. We keep the pixels needed
   for the visible square and store each color in two bytes. The
   [two sizes in cover.h](../src/audio/cover.h) are 168 for the square
   the listener sees and 256 for the space reserved along each edge.
5. The processor can keep recent changes in its own fast memory, the
   cache. The worker copies those changes back to the memory the graphics
   chip reads, then tells main it is done. If the listener is still on
   that song, [draw_cover](003-now-playing.md#draw_cover) places the
   picture 19 pixels from the left and 47 from the top of the LCD.

## Large folder JPEGs

For a 1200 × 1200 album cover, follow the divisor in
[decode_jpeg](#decode_jpeg). At 1 the row is too wide. At 2 it still
contains 600 pixels. At 4 it contains 300, so the existing row buffer
fits. Sampling those rows gives the same 168 × 168 display size as before.
The module opens originals with `rb` and creates nothing in the music
folder. The [saved rows](architecture.md#album-artwork-cache) survive
both an album change and a restart.

Single-pass JPEGs can be up to 4096 pixels per edge. At the largest
supported reduction of eight, a 4097-pixel row would still require 513
pixels. The final dimension check protects the 2048-byte row buffer
even if a decoder returns a different size.

A progressive JPEG builds detail across several scans. Its intermediate
numbers, called coefficients, still describe the original image. We round
each edge up to a multiple of 32 for possible block padding and count
each color channel at full size. For three channels at 1200 × 1200 this
estimates 1216 × 1216 × 3 × 2 = 8,871,936 bytes. The 9 MiB check admits
that image and rejects a three-channel 1600 × 1600 progressive image.
The 10 MiB library hint includes headroom. It neither reserves that memory
on startup nor guarantees a total peak. The 128 KiB texture stays fixed.

## What the pointers mean

The page reserves 256 × 256 × 2 = 131,072 bytes. Its visible region uses
168 × 168 × 2 = 56,448 bytes. Padding remains at the end of every row.
To find output column 10 on row 1, start 256 texels into the page and add
10. The result is index 266, or byte offset 532. The GE needs the page
stride to perform the same calculation.

Three objects have different lifetimes. The row exists only during the
decoder call. The pixel array lives throughout the program, but its
contents can change on a new request. The static region describes where
to look in that array. Copying a region pointer never copies the pixels.
The folder name is a cache key. Editing the image in place requires a
new startup pass to generate the updated picture.

## Functions in reading order

Begin at [cover_step](#cover_step) during startup or [cover_load](#cover_load)
when choosing a song. Both call [fetch_cover](#fetch_cover). Only the startup
path can continue through [make_cover](#make_cover), [read_artwork](#read_artwork)
and [save_cover](#save_cover).

### [`cover_step`](../src/audio/cover.c#L793)

Follow Artist/01 and Artist/02 in the final sorted album array. The first
free turn checks the picture for 01. A skip can interrupt the check and
leave 01 pending. The next album number advances only after that check
finishes. There is no second directory walk.

<details>
<summary>Read the full function</summary>

```c
CoverProgress cover_step(const atomic_uint *cancelled, const TextureRegion **ready) {
    *ready = NULL; /* Most turns have nothing new to display. */
    /* Allocate one temporary picture for the entire startup pass. */
    if (!scan) {
        scan = calloc(1, sizeof(*scan));
        /* Even without scratch space, playback can use existing cache files. */
        if (!scan) return COVER_WAIT;
        scan->directory = -1; /* Zero is a possible open file handle. */
        SceIoStat info = {0};
        scan->demo = sceIoGetstat("demo/track.mp3", &info) >= 0;
    }
    /* Count both album and song entries so the walk cannot evict its
     * first picture repeatedly. The demo has no collection index. */
    if (scan->pictures == ART_CAPACITY || (!scan->demo && scan->next >= collections.albums)) {
        /* A full cache can leave albums unvisited. Report this rather
         * than claiming that every picture has been replaced. */
        int partial = rebuilding && (incomplete || scan->next < collections.albums);
        rebuilding = 0;
        cover_scan_close();
        return partial ? COVER_PARTIAL : COVER_DONE;
    }
    /* Avoid opening any files while we are waiting for a decoder to unload. */
    if (scan->waiting && !cover_has_room()) return COVER_WAIT;
    /* Only advance after the previous song completed. A cancelled job
     * still owns its name and must retry before the directory advances. */
    if (scan->directory >= 0 && !scan->song[0] && !next_picture_song(cancelled)) return COVER_MORE;
    strcpy(scan->folder, scan->demo ? "demo" : collections.paths[scan->next]);
    int embedded = scan->song[0] != 0;
    const char *key = embedded ? scan->song : scan->folder;
    int found = fetch_cover(key, embedded, cancelled, scan->scratch, 1);
    /* The demo has just one known track. Check it on the same turn so
     * a missing demo cover never adds a directory job or opens a handle. */
    if (scan->demo && !embedded && !found && !atomic_load_explicit(cancelled, memory_order_relaxed)) {
        demo_fallback = 1;
        embedded = 1;
        strcpy(scan->song, "demo/track.mp3");
        key = scan->song;
        found = fetch_cover(key, 1, cancelled, scan->scratch, 1);
    }
    scan->waiting = found < 0;
    /* A fragmented heap can recover when a software decoder unloads. */
    if (scan->waiting) return COVER_WAIT;
    /* Leave the current key pending until the listener's request finishes. */
    if (atomic_load_explicit(cancelled, memory_order_relaxed)) return COVER_MORE;

    /* Only a missing or unusable folder picture permits looking inside MP3s. */
    if (!found && !embedded && !scan->demo) {
        /* Never walk subfolders. Each album has its own priority decision. */
        fallback[scan->next] = 1;
        scan->directory = sceIoDopen(scan->folder);
        /* A removed or unreadable directory must not trap the worker. */
        if (scan->directory < 0) {
            incomplete = 1;
            ++scan->next;
        }
        return COVER_MORE;
    }
    /* Misses still advance below. Only complete pictures own a tile. */
    if (found) {
        ++scan->pictures;
        /* An album has one Playlist tile even if every song has different art. */
        if (!scan->demo && !atomic_load(&prepared[scan->next])) {
            tile_key[scan->next] = cover_hash(key, strlen(key));
            atomic_store(&prepared[scan->next], 1);
        }
        /* A rebuild can replace an image already on screen. Copy into
         * the same staging area used by song selections. Only main can
         * touch the live page, after the last frame has finished. */
        if ((rebuilding || !page_valid) && !strcmp(key, embedded ? cover_song : cover_folder)) {
            incoming = malloc(ART_ROWS);
            /* If RAM is tight, the disk copy still serves the next selection. */
            if (incoming) {
                memcpy(incoming, scan->scratch, ART_ROWS);
                page_valid = 1;
                shared = !embedded;
                *ready = &cover_region;
            }
        }
    }
    scan->song[0] = 0; /* The next turn may read another entry. */
    /* A real song keeps the album open until next_picture_song reaches
     * the end. A successful folder cover skips that directory entirely. */
    if (scan->demo) scan->demo = 0;
    /* A shared image completes this album. Individual songs advance at directory end. */
    else if (!embedded) ++scan->next;
    return COVER_MORE;
}
```

</details>

### [`cover_has_room`](../src/audio/cover.c#L450)

Try two 10 MiB gaps. The sum exceeds 18.78125 MiB, but neither gap can hold
12.78125 MiB together. The worker keeps its place and retries the RAM check
after a second without opening the image library.

<details>
<summary>Read the full function</summary>

```c
static int cover_has_room(void) {
    /* Convert both KiB counts to bytes for the kernel memory queries. */
    const unsigned int reader = (ARTWORK_HEAP_KIB + 800u) * 1024u;
    /* A short total already rules out conversion. Otherwise test the gap. */
    return sceKernelTotalFreeMemSize() >= reader + ART_RESERVE &&
           sceKernelMaxFreeMemSize() >= reader;
}
```

</details>

### [`fetch_cover`](../src/audio/cover.c#L547)

Imagine a cover.png with a newer date than the saved header. With prepare
zero the song gets a placeholder. With prepare one the startup job can
load the reader, make the new colors and attempt a save. Either way the
source stays in the music folder and all writes go beside the executable.

<details>
<summary>Read the full function</summary>

```c
static int fetch_cover(const char *folder, int embedded, const atomic_uint *cancelled,
                       unsigned short *page, int prepare) {
    static const char *const names[ARTWORK_SOURCES] = {"cover.jpg", "cover.jpeg", "cover.png"};
    char storage[ARTWORK_SOURCES][MP3_PATH_SIZE]; /* Paths live until the reader returns. */
    const char *paths[ARTWORK_SOURCES] = {"", "", ""};          /* Empty string for each missing source. */
    CoverHeader header;
    memset(&header, 0, sizeof(header)); /* Includes unused path bytes and padding. */
    /* Keep version 2 album entries readable. An unusually long song
     * path can still play, but cannot fit this cache's identity field. */
    if (strlen(folder) >= sizeof(header.key.folder)) return 0;
    strcpy(header.key.folder, folder);
    header.key.version = embedded ? SONG_ART_VERSION : ARTWORK_VERSION;
    header.key.side = COVER_SIZE;
    header.key.stride = COVER_TEXTURE_SIZE;
    /* The reader has its own C runtime and working directory. Give it
     * device-qualified paths even for the relative demo beside EBOOT.
     * A real album already begins with a device such as ms0:. */
    char base[MUSIC_PATH_SIZE] = "";
    if (!strchr(folder, ':')) {
        /* Without a known starting directory the demo path is ambiguous. */
        if (!getcwd(base, sizeof(base) - 1) || !base[0]) return 0;
        /* Only append a slash when the directory is below the root. */
        if (base[strlen(base) - 1] != '/') strcat(base, "/");
    }
    int found = 0; /* An album without any picture never needs a module. */
    /* Record all three candidates. A newly added cover.jpg must replace
     * even a still-valid cover.png on our next visit. */
    int count = embedded ? 1 : ARTWORK_SOURCES;
    for (int i = 0; i < count; ++i) {
        /* A song path already includes its filename. The folder search
         * instead appends each of the three possible picture names. */
        int length = snprintf(storage[i], sizeof(storage[i]), "%s%s%s%s", base, folder,
                              embedded ? "" : "/", embedded ? "" : names[i]);
        /* Never open an incomplete path. Another name may still fit. */
        if (length < 0 || (size_t)length >= sizeof(storage[i])) continue;
        SceIoStat info = {0}; /* Ask the filesystem for size and date without reading pixels. */
        /* An empty or absent file cannot supply an image signature. */
        if (sceIoGetstat(storage[i], &info) < 0 || info.st_size <= 0) continue;
        paths[i] = storage[i];
        header.key.source[i].bytes = info.st_size;
        header.key.source[i].changed = info.sce_st_mtime;
        found = 1;
    }
    /* Skip the cache entirely when no image remains in this album. */
    if (!found || atomic_load_explicit(cancelled, memory_order_relaxed)) return 0;
    unsigned int id = cover_hash(folder, strlen(folder));
    char path[sizeof(ART_DIRECTORY "/00000000.art")];
    snprintf(path, sizeof(path), ART_DIRECTORY "/%08x.art", id);
    /* Forcing means bypassing hits only in the background walk. A song
     * selected in the meantime can still read the previous good file. */
    if ((!prepare || !rebuilding) && read_cover(path, &header.key, page)) {
        /* A failed directory listing still leaves a verified picture. */
        if (index_covers()) remember_cover(id);
        return 1;
    }
    /* This is the boundary between playback and the startup converter. */
    if (!prepare) return embedded ? 0 : CHECK_FOLDER;

    ArtworkSlice slice; /* Only a successful MP3 probe fills this pair. */
    /* Skip the 12 MiB reader altogether for untagged songs and back covers. */
    if (embedded && !mp3_front_cover(paths[0], header.key.source[0].bytes, cancelled, &slice)) return 0;
    int complete = make_cover(paths, embedded ? &slice : NULL, cancelled, page);
    /* Incomplete rows and interrupted conversions must never reach disk. */
    if (complete >= 0 && !atomic_load_explicit(cancelled, memory_order_relaxed)) {
        /* A failed conversion has no rows to write. Keep checking later
         * albums even when the card cannot store this one. */
        if (!complete || !save_cover(path, id, &header, page)) incomplete = 1;
    }
    /* End the animation even if loading, decoding or saving failed. */
    atomic_store_explicit(&converting, 0, memory_order_relaxed);
    return complete;
}
```

</details>

### [`cover_scan_close`](../src/audio/cover.c#L713)

Exit while waiting for RAM to prepare Artist/01. The file worker frees the
scratch page and forgets the next album number. The displayed picture lives
separately. [Directory cleanup](library-refresh.md#collections_discard)
belongs to the earlier library scan.

<details>
<summary>Read the full function</summary>

```c
void cover_scan_close(void) {
    /* The worker might be partway through an album at the budget limit. */
    if (scan && scan->directory >= 0) sceIoDclose(scan->directory);
    free(scan);
    scan = NULL;
}
```

</details>

### [`cover_spinner`](../src/audio/cover.c#L889)

At 375,000 microseconds the fourth position leads the arc. At 500,000
the fifth leads. When conversion ends the main loop receives zero and
repaints the footer once. Waiting for memory leaves the footer clear.

<details>
<summary>Read the full function</summary>

```c
unsigned int cover_spinner(void) {
    /* An idle worker needs no timer query or extra frame. */
    if (!atomic_load_explicit(&converting, memory_order_relaxed)) return 0;
    /* Remainders start at zero. Add one to reserve zero for idle. */
    return 1 + (sceKernelGetSystemTimeLow() / 125000u) % 8;
}
```

</details>

### [`read_cover`](../src/audio/cover.c#L351)

Imagine the size matches but a single color changed on disk. Reading exactly 86,016 bytes would still succeed. Comparing the checksum makes that damage a miss, so the worker can rebuild the square.

<details>
<summary>Read the full function</summary>

```c
static int read_cover(const char *path, const CoverKey *key, unsigned short *page) {
    int file = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* The first visit normally has no saved file. */
    if (file < 0) return 0;
    CoverHeader header; /* Read a complete header before examining its fields. */
    /* Each && stops on failure. In particular a truncated read never mixes
     * the tail of the last album with the beginning of this one. */
    int valid = sceIoRead(file, &header, sizeof(header)) == sizeof(header) &&
                !memcmp(&header.key, key, sizeof(*key));
    /* A song selection passes NULL. Borrow just 84 KiB after a header
     * matches. Main releases verified rows. We release any bad read here. */
    if (valid && !page) {
        incoming = malloc(ART_ROWS);
        page = incoming;
    }
    /* A short read, lack of RAM or changed checksum leaves the old
     * texture untouched until main can draw the new song's fallback. */
    valid = valid && page && sceIoRead(file, page, ART_ROWS) == ART_ROWS &&
            header.checksum == cover_hash(page, ART_ROWS);
    sceIoClose(file);
    /* A damaged folder record might be followed by a second lookup
     * for the song. Give back the failed read before that happens. */
    if (!valid && incoming) {
        free(incoming);
        incoming = NULL;
    }
    /* Only matching, complete rows let the caller skip the decoder. */
    return valid;
}
```

</details>

### [`make_cover`](../src/audio/cover.c#L473)

A new converter load gets its own POWER protection. Once the module
has started, the final 500 ms can run while it makes the picture. A
missing module ends the start attempt too.

Keep the scratch page in the player. The file worker lends it to the reader for one call and can give the module back before saving a single byte. A missing reader only costs a picture on a cache miss.

<details>
<summary>Read the full function</summary>

```c
static int make_cover(const char *const *paths, const ArtworkSlice *slice,
                      const atomic_uint *cancelled, unsigned short *page) {
    /* Keep an ID across calls only if the PSP refused cleanup. Never
     * accumulate copies of the module after repeated failed unloads. */
    static SceUID module = -1;
    static int started; /* Only a running module needs the stop callback. */
    ArtworkEntry entry = NULL; /* The new module fills this during startup. */
    int status = 0;            /* Separate from the kernel call's result. */
    int complete = 0;          /* Leave a placeholder on any failed start. */
    /* A previous cleanup failure needs another stop or unload attempt
     * before a future request can safely load fresh code. */
    if (module < 0) {
        char path[MP3_PATH_SIZE]; /* The file worker inherited main's folder explicitly. */
        const char suffix[] = "codecs/artwork.prx";
        /* Leave space for the name, a possible slash and the final zero. */
        if (!getcwd(path, sizeof(path) - sizeof(suffix)) || !path[0]) return 0;
        size_t length = strlen(path);
        /* A root such as host0:/ already has the separator. */
        if (path[length - 1] != '/') path[length++] = '/';
        memcpy(path + length, suffix, sizeof(suffix));
        /* Recheck after any source and cache reads. Sound may have
         * claimed a block since the last check. Keep this album pending. */
        if (!cover_has_room()) return -1;
        /* Only a real attempt needs an animation. The caller clears it on return. */
        atomic_store_explicit(&converting, 1, memory_order_relaxed);
        /* The file worker can load code during playback. Protect this
         * module separately so its completion cannot unlock audio. */
        psp_status_guard(0, GUARD_ART);
        module = package_load(path, sceKernelLoadModule);
        /* A missing or damaged converter leaves the song playable. End its startup
         * window here since there will be no module start call. */
        if (module < 0) {
            psp_status_guard(0, GUARD_ART_READY);
            return 0;
        }
        ArtworkLink link = { ARTWORK_API, &entry };
        int result = sceKernelStartModule(module, sizeof(link), &link, &status, NULL);
        /* Success and failure both begin the final half second. */
        psp_status_guard(0, GUARD_ART_READY);
        started = result >= 0 && status == 0;
        /* Sound may have started between the check and module startup.
         * Give the heap back immediately if our margin disappeared. */
        if (started && sceKernelTotalFreeMemSize() < ART_RESERVE) complete = -1;
        /* Only a running reader with a valid address may write the page. */
        else if (started && entry) complete = entry(paths, slice, cancelled, page);
    }
    /* Stop releases the private heap. The finished page lives elsewhere. */
    if (started) {
        /* A failed stop leaves code in use. Keep its ID for the next call. */
        if (sceKernelStopModule(module, 0, NULL, &status, NULL) < 0 || status) return complete;
        started = 0;
    }
    /* Only the PSP can confirm the code is gone and the ID is reusable. */
    if (sceKernelUnloadModule(module) >= 0) module = -1;
    /* The caller checks cancellation again before saving these colors. */
    return complete;
}
```

</details>

### [`save_cover`](../src/audio/cover.c#L394)

A full card may accept the header and only half the rows. Write them under a temporary name. Only a successful close after both full writes permits replacement. The currently selected album can use the finished rows either way.

<details>
<summary>Read the full function</summary>

```c
static int save_cover(const char *path, unsigned int id, CoverHeader *header, const unsigned short *page) {
    /* Existing directories are fine. Opening the temporary file below
     * is the real test of whether the application folder is writable. */
    sceIoMkdir("cache", 0777);
    sceIoMkdir(ART_DIRECTORY, 0777);
    /* Without a complete listing we cannot enforce the storage budget. */
    if (!index_covers()) return 0;
    int file = sceIoOpen(ART_PENDING, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0666);
    /* A read-only installation can still update the selected album. */
    if (file < 0) return 0;
    header->checksum = cover_hash(page, ART_ROWS);
    /* A short header leaves no usable place for the rows. Always close
     * the handle, even if the first write already failed. */
    int full = sceIoWrite(file, header, sizeof(*header)) == sizeof(*header) &&
               sceIoWrite(file, page, ART_ROWS) == ART_ROWS;
    int closed = sceIoClose(file);
    /* Only a complete temporary file can replace a stale or damaged one.
     * Some PSP filesystems require the old name to be free before rename. */
    if (full && closed >= 0 && remember_cover(id)) {
        /* Some cards refuse to rename over an existing file. A failed
         * move leaves that file alone. Never delete the destination first. */
        sceIoRemove(ART_PREVIOUS);
        int backup = cache_rename(path, ART_PREVIOUS);
        /* After the new rows are in place, retire only our own backup. */
        if (cache_rename(ART_PENDING, path)) {
            /* The first conversion has no older version to remove. */
            if (backup) sceIoRemove(ART_PREVIOUS);
            return 1;
        }
        /* A failed install should leave a working cover whenever possible. */
        if (backup) cache_rename(ART_PREVIOUS, path);
        /* A failed rename makes the in-memory directory count uncertain. */
        indexed = 0;
    }
    /* The next album must never open a partially written entry. */
    sceIoRemove(ART_PENDING);
    /* The current song may still use the completed pixels in RAM. */
    return 0;
}
```

</details>

### [`index_covers`](../src/audio/cover.c#L278)

Every entry costs one number in the player, four bytes. On the first visit count the existing names so we can enforce the budget without listing the whole directory for every album.

<details>
<summary>Read the full function</summary>

```c
static int index_covers(void) {
    /* Reopening albums after this first scan needs no directory walk. */
    if (indexed) return 1;
    int dir = sceIoDopen(ART_DIRECTORY);
    /* A missing directory or unavailable card can still allow RAM playback. */
    if (dir < 0) return 0;
    used = 0;
    int result; /* Positive means a name, zero means end, negative means error. */
    /* Ask for one entry each time. Clear device-specific pointers before
     * calling the PSP. Stop at the end, an error or a full list. */
    for (;;) {
        SceIoDirent item = {0};
        result = sceIoDread(dir, &item);
        /* Both end and failure still need a directory close. */
        if (result <= 0) break;
        const char *name = item.d_name; /* Valid only for this iteration. */
        /* Leave temporary files and unrelated names entirely alone. */
        if (strspn(name, "0123456789abcdefABCDEF") != 8 || strcasecmp(name + 8, ".art")) continue;
        /* More entries than this build allows means reads only. */
        if (used == ART_CAPACITY) break;
        recent[used++] = strtoul(name, NULL, 16);
    }
    sceIoDclose(dir);
    /* A positive result here means we stopped early with an extra file. */
    indexed = result == 0;
    return indexed;
}
```

</details>

### [`remember_cover`](../src/audio/cover.c#L316)

Start with A, B, C and visit A again. Sliding B and C to the left gives B, C, A. If we need space next, B goes first. These moves happen in RAM, with no access-time file to update.

<details>
<summary>Read the full function</summary>

```c
static int remember_cover(unsigned int id) {
    size_t i = 0; /* First possible match or the oldest item if full. */
    /* Move past other albums until this one turns up or the list ends. */
    while (i < used && recent[i] != id) ++i;
    /* A new album needs an empty slot. Replacing existing art uses its own. */
    if (i == used && used == ART_CAPACITY) {
        char oldest[sizeof(ART_DIRECTORY "/00000000.art")];
        snprintf(oldest, sizeof(oldest), ART_DIRECTORY "/%08x.art", recent[0]);
        /* A failed removal leaves the old order and the disk limit intact. */
        if (sceIoRemove(oldest) < 0) return 0;
        i = 0;
    }
    /* Slide the newer names left one place over the old occurrence.
     * memmove permits overlap. A new name in a non-full list just appends. */
    if (i < used) {
        memmove(recent + i, recent + i + 1, (used - i - 1) * sizeof(*recent));
        --used;
    }
    recent[used++] = id;
    /* The caller may now publish the file under its final name. */
    return 1;
}
```

</details>

### [`cover_hash`](../src/audio/cover.c#L158)

Try two paths with the same final folder name under different artists. All the earlier letters also contribute to the filename. The full path in the header protects against an accidental match.

<details>
<summary>Read the full function</summary>

```c
static unsigned int cover_hash(const void *data, size_t size) {
    const unsigned char *bytes = data; /* Look at one byte regardless of its original type. */
    unsigned int hash = 2166136261u;   /* FNV-1a's 32-bit starting value. */
    /* Mix in the next byte, then multiply by the FNV prime. Stop before
     * index size, the first byte outside the caller's data. */
    for (size_t i = 0; i < size; ++i) {
        hash = (hash ^ bytes[i]) * 16777619u;
    }
    /* The same bytes in the same order always give the same answer. */
    return hash;
}
```

</details>

### [`cover_load`](../src/audio/cover.c#L632)

Try switching from A to B when B has only half a cache file. The worker
records B as the requested folder but leaves page_valid clear. Now neither
album can display the mixed rows. If startup supplies a complete B before
you switch again, only its picture arrives. No track labels get replaced.

<details>
<summary>Read the full function</summary>

```c
const TextureRegion *cover_load(const char *folder, const char *song, const atomic_uint *cancelled) {
    /* The existing page can stay visible while a newer request is waiting. */
    if (atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;
    /* A folder picture serves every track. A song picture can only be
     * reused when a playlist repeats that exact recording. */
    if (page_valid && !strcmp(folder, cover_folder) &&
        (shared || (song && !strcmp(song, cover_song)))) {
        /* A folder picture can disappear before a rebuild. Remember the
         * actual song so the correct embedded picture can take its place. */
        strcpy(cover_song, song ? song : "");
        return &cover_region;
    }
    strcpy(cover_folder, folder);
    strcpy(cover_song, song ? song : "");
    int result = fetch_cover(folder, 0, cancelled, NULL, 0);
    shared = result == 1;
    /* A broken folder image can exist on disk. Wait until the startup
     * converter actually rejects it before allowing the MP3 to win. */
    if (song && result == CHECK_FOLDER) {
        /* The demo lives beside the executable, outside the album index. */
        if (demo_fallback && !strcmp(folder, "demo")) result = 0;
        /* Only a matching album with a failed folder check qualifies. */
        for (int i = 0; i < collections.albums && result; ++i) {
            /* A match permits the song lookup and ends the search. */
            if (fallback[i] && !strcmp(folder, collections.paths[i])) result = 0;
        }
    }
    /* A missing image does not delay audio. Only read already prepared rows. */
    if (song && !result && !atomic_load_explicit(cancelled, memory_order_relaxed))
        result = fetch_cover(song, 1, cancelled, NULL, 0);
    page_valid = result == 1;
    /* Main still has to accept this reply before drawing the region. */
    return page_valid ? &cover_region : NULL;
}
```

</details>

### [`module_start`](../src/modules/graphics/artwork.c#L655)

The PSP copies the startup message. Its pointer still reaches the worker’s local variable. That is how the reader sends back a function address without making the player link the image libraries.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    ArtworkLink *link = argp;
    /* An old player may have sent fewer bytes. Check the size first. */
    if (args != sizeof(*link) || !link || link->version != ARTWORK_API || !link->entry) return 1;
    /* The C runtime expects a program name before the first fopen. */
    char *argv[] = {"artwork.prx", NULL};
    __libcglue_init(1, argv);
    *link->entry = read_artwork;
    /* Only this success path gives the worker a callable address. */
    return 0;
}
```

</details>

### [`read_artwork`](../src/modules/graphics/artwork.c#L589)

The worker calls this function once for a missing cover. Try a broken JPEG next to a good PNG. The JPEG reader closes its file before the next iteration, so one conversion job can still supply the PNG.

<details>
<summary>Read the full function</summary>

```c
static int read_artwork(const char *const *paths, const ArtworkSlice *slice,
                        const atomic_uint *cancelled,
                        unsigned short *page) {
    /* The MIPS global pointer ($gp) locates a module's small variables.
     * We entered from player code. Save its base and select ours before
     * using either library. All exits pass through the matching restore. */
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    pixels = page;
    int complete = 0; /* Even a file with the right signature can fail. */
    /* Each pass advances one filename. Success ends the search so a
     * lower priority file can never overwrite a finished picture. */
    for (int i = 0; i < ARTWORK_SOURCES && !complete; ++i) {
        /* A new song or exit request makes further reads unnecessary. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed)) break;
        /* The worker already checked which names exist. */
        if (!paths[i][0]) continue;
        FILE *file = fopen(paths[i], "rb");
        /* The file might have disappeared since that check. Try the next. */
        if (!file) continue;
        PictureInput input = {file, 0}; /* The original file owns the descriptor. */
        /* Folder pictures already end at the right place. An embedded
         * picture needs a temporary read-only stream starting inside the MP3. */
        if (slice) {
            input.remaining = slice->bytes;
            /* A failed seek must never feed the song header to an image library. */
            file = fseek(input.song, slice->start, SEEK_SET) ? NULL : fropen(&input, read_picture_bytes);
            /* No view to close if the C library could not create one. */
            if (!file) {
                fclose(input.song);
                break; /* An MP3 request carries exactly one filename. */
            }
        }
        /* Put the byte back so either decoder starts at byte zero. */
        int first = fgetc(file);
        /* Empty files and failed rewinds leave complete at zero. */
        if (first != EOF && ungetc(first, file) != EOF) {
            /* The JPEG marker starts with FF. */
            if (first == 0xff) complete = decode_jpeg(file, cancelled);
            /* Unknown signatures fall through to the next candidate. */
            else if (first == 0x89) complete = decode_png(file, cancelled);
        }
        fclose(file);
        /* Closing the window does not close the underlying MP3. */
        if (slice) fclose(input.song);
    }
    /* A failed or cancelled decode must never contribute a partial tile. */
    if (complete == 1) make_album_tile();
    /* Forget the borrowed page and switch back to the player's variables
     * before it sees our answer. The caller checks cancellation again. */
    pixels = NULL;
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return complete;
}
```

</details>

### [`module_stop`](../src/modules/graphics/artwork.c#L677)

After a good or bad decode the worker asks the module to release its private heap and locks. The square remains valid because it belongs to the player.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    __libcglue_deinit();
    /* No reader can run again until the next successful start. */
    return 0;
}
```

</details>

### [`prepare_crop`](../src/modules/graphics/artwork.c#L82)

Imagine a 240 by 168 photo. The largest square we can take is 168 pixels
wide. That leaves 72 columns to remove. Taking 36 off each side keeps the
center. Output column 0 reads original column 36, and column 167 reads
column 203.

We only need to calculate these positions once. Store them in x and y so the
row reader can look up a position without repeating the divisions for every
pixel.

<details>
<summary>Read the full function</summary>

```c
static void prepare_crop(Crop *crop, unsigned int width, unsigned int height) {
    /* Here width and height describe what the decoder returns. For
     * 240 × 168 there is no vertical margin. Right edges are exclusive.
     *
     *     0     36                   204    240
     *     ┌──────┬────────────────────┬──────┐
     *     │ skip │  keep 168 columns  │ skip │
     *     │  36  │    36 ... 203      │  36  │
     *     └──────┴────────────────────┴──────┘
     *            ↓                    ↓
     *         output 0          stop before 168
     *
     * A tall cover has the same margins above and below instead. */
    /* Choose the shorter side so the square never reaches past either
     * edge. Integer division drops a fraction. If we need to remove an
     * odd number of columns, the extra one comes off the right. */
    unsigned int side = width < height ? width : height;
    /* Count from output position 0 to 167. First find how far that
     * position lies inside the square. For a 336-pixel square each step
     * advances by two original pixels. Then add the margin we skipped on
     * the left or top. */
    for (unsigned int i = 0; i < COVER_SIZE; ++i) {
        unsigned int offset = i * side / COVER_SIZE;
        crop->x[i] = (width - side) / 2 + offset;
        crop->y[i] = (height - side) / 2 + offset;
    }
    crop->next = 0;
}
```

</details>

### [`sample_row`](../src/modules/graphics/artwork.c#L167)

Suppose the source is only two pixels tall. To fill 168 rows, the screen
needs the first source row 84 times. A single if would fill only one. The
while loop writes all 84 before the decoder replaces row with the second
source row. When shrinking a large image some source rows are never needed,
and this loop runs zero times.

An interlaced PNG supplies its picture in stages, called passes. Each pass
fills only some positions. For such a file the two continue statements
protect the colors that belong to a different pass.

<details>
<summary>Read the full function</summary>

```c
static void sample_row(Crop *crop, const unsigned char *row, unsigned int y,
                       int channels, int pass) {
    /* next is the first row still missing from the finished square. Check
     * it is below 168 before looking it up. If it wants this source row
     * y, fill it and check again. Once it wants a later y, return to the
     * decoder for more data. */
    while (crop->next < COVER_SIZE && crop->y[crop->next] == y) {
        /* Use next before incrementing it. Row 1 begins at slot 256, even
         * though we draw only 168 colors from row 0. Move next forward
         * here so a continue also makes progress. */
        unsigned short *dest = pixels + crop->next++ * COVER_TEXTURE_SIZE;
        /* A pass of -1 means every position is available. For an
         * interlaced file, skip an entire row when this pass has no
         * colors for it. */
        if (pass >= 0 && !PNG_ROW_IN_INTERLACE_PASS(y, pass)) continue;
        /* Stop at the crop edge. Leave the 88 spare columns alone here.
         * The miniature uses part of that space after decoding finishes. */
        for (int i = 0; i < COVER_SIZE; ++i) {
            unsigned int x = crop->x[i];
            /* Adam7 also splits columns. Ignore any byte left over from an
             * earlier row until this pass supplies the requested x. */
            if (pass >= 0 && !PNG_COL_IN_INTERLACE_PASS(x, pass)) continue;
            /* Column x begins x times channels bytes into the source row.
             * For example the third RGB pixel starts at byte 6. Put the
             * converted color in column i of our destination. */
            dest[i] = cover_pixel(row + x * channels, channels);
        }
    }
}
```

</details>

### [`cover_pixel`](../src/modules/graphics/artwork.c#L127)

A PNG can say how much of the background shows through a pixel. That fourth
value is called alpha. Our final picture has room for only red, green and
blue, so we work out how the pixel would look on white first.
Half-transparent red becomes pink.

The PSP format here is RGB565. The digits tell us how the 16 available bits
are shared. Red gets five, green gets six and blue gets five. Each shift
below moves one color into its place in that single number.

<details>
<summary>Read the full function</summary>

```c
static unsigned short cover_pixel(const unsigned char *p, int channels) {
    unsigned int red = p[0], green = p[1], blue = p[2];
    /* The fourth byte exists only when channels is four. Test that first.
     * An alpha of 255 means entirely visible, so those colors stay as
     * they are. */
    if (channels == 4 && p[3] != 255) {
        unsigned int alpha = p[3];
        /* For each color, 255 minus its value is how far it is from
         * white. Keep only the fraction given by alpha, then subtract
         * that distance from white. Adding 127 before dividing by 255
         * rounds to the nearest whole number. */
        red = 255 - ((255 - red) * alpha + 127) / 255;
        green = 255 - ((255 - green) * alpha + 127) / 255;
        blue = 255 - ((255 - blue) * alpha + 127) / 255;
    }
    /* Shifting right drops low precision bits. Shift the remaining green
     * bits left by five and blue by eleven so the three fields occupy
     * disjoint parts of one 16-bit word. */
    return (red >> 3) | ((green >> 2) << 5) | ((blue >> 3) << 11);
}
```

</details>

### [`jpeg_progress`](../src/modules/graphics/artwork.c#L234)

Suppose you switch albums while the file worker is still reading the
first picture. A progressive JPEG may need several passes before the
first output row arrives. During these passes libjpeg calls this function.
It checks the same cancellation flag that the normal row loop checks.
If the listener has moved on, [jpeg_error](#jpeg_error) jumps to cleanup.
The worker discards the partial result and can move to the newer album.

<details>
<summary>Read the full function</summary>

```c
static void jpeg_progress(j_common_ptr codec) {
    const atomic_uint *cancelled = codec->client_data;
    /* A value of one means the worker has a newer request or is exiting.
     * Otherwise return normally and let the decoder continue this pass. */
    if (atomic_load_explicit(cancelled, memory_order_relaxed)) jpeg_error(codec);
}
```

</details>

### [`decode_jpeg`](../src/modules/graphics/artwork.c#L294)

Check the original dimensions, estimate the extra storage for multi-scan
images and select the smallest reduction that fits the row buffer.
For a [1200-pixel cover](#large-folder-jpegs) this is one quarter size.
The [progress callback](#jpeg_progress) lets a new album interrupt a
long first pass. On an error the decoder releases its memory and the
caller can try another file. A truncated JPEG can yield convincing colors,
so finish the stream and check for warnings before publishing the result.

<details>
<summary>Read the full function</summary>

```c
static int decode_jpeg(FILE *file, const atomic_uint *cancelled) {
    /* Start with the library's usual error handling, then replace just
     * the function it calls for fatal errors. errors must stay in scope
     * while the decoder might use it. */
    struct jpeg_error_mgr errors;
    jpeg.err = jpeg_std_error(&errors);
    errors.error_exit = jpeg_error;
    /* On the first visit setjmp returns zero. A fatal library error
     * returns here a second time with a nonzero value, bypassing the
     * unfinished read. */
    if (setjmp(jpeg_failure)) {
        jpeg_destroy_decompress(&jpeg);
        /* The caller still owns the file. Report failure so it can close
         * the stream and consider a PNG in the same folder. */
        return 0;
    }
    jpeg_create_decompress(&jpeg);
    jpeg.mem->max_memory_to_use = JPEG_MEMORY_LIMIT;
    jpeg_stdio_src(&jpeg, file);
    /* A JPEG larger than 4096 on either edge would exceed our row limit
     * even at one eighth size. Reject it before allocating image data. */
    if (jpeg_read_header(&jpeg, TRUE) != JPEG_HEADER_OK ||
        jpeg.image_width > JPEG_SOURCE_LIMIT || jpeg.image_height > JPEG_SOURCE_LIMIT ||
        atomic_load_explicit(cancelled, memory_order_relaxed)) goto failed;

    /* Multiple scans build a picture in stages. The decoder keeps blocks
     * of numbers called coefficients until it has all the stages. A normal
     * single-pass JPEG can be read row by row without that extra storage. */
    if (jpeg_has_multiple_scans(&jpeg)) {
        /* Count every color channel at full resolution to be conservative.
         * JPEG groups at most four 8-pixel blocks along each edge, so round
         * both edges up to 32. A 1200-pixel side becomes 1216. The earlier
         * 4096 limit keeps this multiplication within a PSP integer. */
        size_t width = (jpeg.image_width + 31) & ~31u;
        size_t height = (jpeg.image_height + 31) & ~31u;
        size_t bytes = width * height * jpeg.num_components * sizeof(JCOEF);
        /* Leave memory for the playing song. A rejected picture can still
         * fall back to another file in the folder. */
        if (bytes > JPEG_COEFFICIENT_LIMIT) goto failed;
    }

    /* Start with a scale of 1/1 so smaller files keep their original rows. */
    jpeg.scale_num = 1;
    jpeg.scale_denom = 1;
    /* Trace a 1200 × 1200 cover through the row decoder.
     *
     *   divisor 1      2       4
     *   width 1200 → 600 → 300     fits the 512-pixel limit
     *                        ↓
     *                  one row at a time
     *                        ↓
     *                  168 × 168 crop → 256 × 256 page in RAM
     *
     * These are candidate widths. Only the chosen size is decoded.
     * Reducing the output does not remove the separate working space
     * a progressive image needed in the check above. */
    /* Double the divisor until both edges fit. For 1200, dividing by
     * two still gives 600. Four gives 300. Compare before division so
     * a 513-pixel edge never rounds down to the allowed 512. */
    while (jpeg.image_width > DECODE_LIMIT * jpeg.scale_denom ||
           jpeg.image_height > DECODE_LIMIT * jpeg.scale_denom) {
        jpeg.scale_denom *= 2;
    }
    /* libjpeg calls this local monitor during long reads. Its generic
     * data pointer carries the worker's flag, which we only read. Both
     * stay valid until jpeg_destroy_decompress releases this decoder. */
    struct jpeg_progress_mgr progress = {.progress_monitor = jpeg_progress};
    jpeg.client_data = (void *)cancelled;
    jpeg.progress = &progress;

    /* A gray JPEG can repeat the brightness in all three colors. CMYK and
     * YCCK are two ways to store printer colors. Ask for the four ink
     * values in both cases and convert them below. */
    int cmyk = jpeg.jpeg_color_space == JCS_CMYK || jpeg.jpeg_color_space == JCS_YCCK;
    jpeg.out_color_space = cmyk ? JCS_CMYK : JCS_RGB;
    /* Check the actual output before allowing the first row write. This
     * also protects the fixed buffer if a decoder cannot honor the scale. */
    if (!jpeg_start_decompress(&jpeg) || jpeg.output_width > DECODE_LIMIT ||
        jpeg.output_height > DECODE_LIMIT || jpeg.output_components != (cmyk ? 4 : 3)) goto failed;
    Crop crop;
    prepare_crop(&crop, jpeg.output_width, jpeg.output_height);
    /* unsigned char row holds the actual bytes. line points to its first
     * byte. libjpeg expects an array of pointers, one per line requested.
     * Giving it &line for a single line satisfies that interface with no
     * second copy. */
    unsigned char row[ROW_BYTES];
    JSAMPROW line = row;
    /* Each successful read advances output_scanline by one. Stop at the
     * declared height even if no later row contributes to the crop. */
    while (jpeg.output_scanline < jpeg.output_height) {
        /* The read advances output_scanline, so save its old index. */
        unsigned int y = jpeg.output_scanline;
        /* The left side of || runs first. A cancellation skips the read
         * altogether. A short read also leaves the texture incomplete.
         * Both paths release the decoder below. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed) ||
            jpeg_read_scanlines(&jpeg, &line, 1) != 1) goto failed;
        /* Only four-component input needs conversion. After this point the
         * sampler can always step three bytes per JPEG pixel. */
        if (cmyk) cmyk_to_rgb(row, jpeg.output_width, jpeg.saw_Adobe_marker);
        sample_row(&crop, row, y, 3, -1);
    }
    /* libjpeg can invent data to complete a row when a file is cut short.
     * Even if it returned all rows, reject a warning so a usable PNG can
     * take its place. */
    if (!jpeg_finish_decompress(&jpeg) || errors.num_warnings) goto failed;
    jpeg_destroy_decompress(&jpeg);
    /* The decoder owns no more memory. The completed pixels still live in
     * our separate texture page. */
    return 1;

failed:
    /* Destroy also frees a decoder abandoned before the last scanline. */
    jpeg_destroy_decompress(&jpeg);
    return 0;
}
```

</details>

### [`jpeg_error`](../src/modules/graphics/artwork.c#L215)

The JPEG library calls this function when it cannot continue. Its usual
response would end the program, stopping the music because of a broken
picture. Instead we go back to the recovery point installed by
decode_jpeg(). That function can clean up and let the caller try a PNG.

<details>
<summary>Read the full function</summary>

```c
static void jpeg_error(j_common_ptr codec) {
    /* The library requires this argument even though we have only one
     * active decoder. Casting to void says we intentionally ignore it.
     * longjmp makes the earlier setjmp call return 1 this time. */
    (void)codec;
    longjmp(jpeg_failure, 1);
}
```

</details>

### [`cmyk_to_rgb`](../src/modules/graphics/artwork.c#L259)

Some JPEGs describe ink on paper. Their four numbers represent cyan,
magenta, yellow and black (CMYK). Cyan takes away red light, magenta takes
away green and yellow takes away blue. Black darkens all three. We estimate
how much light remains for each screen color.

The old row needs four bytes per pixel and the new row needs three. Reading
from left to right lets us reuse the same array safely. For instance, the
second input begins at byte 4 while its output starts at byte 3.

<details>
<summary>Read the full function</summary>

```c
static void cmyk_to_rgb(unsigned char *row, unsigned int width, int inverted) {
    /* Each turn reads one four-byte pixel. Save its black value before
     * changing any of the row. In an ordinary file we subtract ink from
     * 255 to find the light left over. Adobe files can store that
     * reversed value already. */
    for (unsigned int x = 0; x < width; ++x) {
        const unsigned char *p = row + 4 * x;
        unsigned int light = inverted ? p[3] : 255 - p[3];
        /* Repeat for the three screen colors. Multiplying by light
         * darkens each by the same amount of black. Dividing by 255
         * brings the answer back into the 0 to 255 range. */
        for (int i = 0; i < 3; ++i) {
            unsigned int color = inverted ? p[i] : 255 - p[i];
            row[3 * x + i] = (color * light + 127) / 255;
        }
    }
}
```

</details>

### [`decode_png`](../src/modules/graphics/artwork.c#L429)

A black and white PNG might store just a brightness. Another might store a
number that means "look up this color in a table". We ask libpng to turn
both into red, green, blue and opacity. That gives every pixel a predictable
address, four bytes after its neighbor.

For an ordinary image we visit the rows once. Some files store a rough
picture first and fill gaps in later passes. This scheme is called Adam7.
Its outer loop makes seven passes. The inner loop visits the rows for one
pass. Only the positions supplied in that pass can be copied.

<details>
<summary>Read the full function</summary>

```c
static int decode_png(FILE *file, const atomic_uint *cancelled) {
    /* png keeps track of the reading process and info describes the
     * picture. Create both before saving the error recovery point so a
     * jump back still leaves us the two addresses we need to release. */
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    /* No handle exists yet. This is the only allocation failure that needs
     * no cleanup. */
    if (!png) return 0;
    png_infop info = png_create_info_struct(png);
    /* The decoder exists even if allocating its metadata failed. Let the
     * failure label release whichever objects were created. */
    if (!info) goto failed;
    /* Install the recovery point before parsing any file data. A fatal PNG
     * error jumps here and follows the same cleanup path. */
    if (setjmp(png_jmpbuf(png))) goto failed;
    png_init_io(png, file);
    /* Set the size limit before reading the header. Ignore extra
     * information such as written comments or color profiles. Keep what
     * determines the pixels, including the color table and transparency. */
    png_set_user_limits(png, DECODE_LIMIT, DECODE_LIMIT);
    png_set_keep_unknown_chunks(png, PNG_HANDLE_CHUNK_NEVER, NULL, -1);
    png_read_info(png, info);
    unsigned int width = png_get_image_width(png, info);
    unsigned int height = png_get_image_height(png, info);
    int type = png_get_color_type(png, info);

    /* Ask for one byte per color. Expand table entries to their colors,
     * tiny gray values to the full brightness range, and one gray value
     * to three equal red, green and blue values. */
    png_set_strip_16(png);
    png_set_expand(png);
    png_set_gray_to_rgb(png);
    /* An image may have an alpha byte for every pixel or name a special
     * color that should be transparent (tRNS). When it has neither, ask
     * libpng to add a fourth byte of 255. That means fully visible. */
    if (!(type & PNG_COLOR_MASK_ALPHA) && !png_get_valid(png, info, PNG_INFO_tRNS)) {
        png_set_add_alpha(png, 255, PNG_FILLER_AFTER);
    }
    int passes = png_set_interlace_handling(png);
    png_read_update_info(png, info);
    /* Check the transformed layout before letting libpng write to a fixed
     * array. A single unexpectedly wide row could overwrite the worker
     * stack. */
    if (png_get_rowbytes(png, info) != width * 4 || width > DECODE_LIMIT ||
        height > DECODE_LIMIT) goto failed;

    Crop crop;
    prepare_crop(&crop, width, height);
    /* Start the scratch row at zero because an interlaced read may leave
     * some positions unchanged. Only columns from the current pass are
     * sampled. */
    unsigned char row[ROW_BYTES] = {0};
    /* Start at the top of the output for each pass because even the first
     * row can be missing colors until a later pass. passes is one for an
     * ordinary picture and seven for Adam7. */
    for (int pass = 0; pass < passes; ++pass) {
        crop.next = 0;
        /* libpng needs one call for every source row in each pass, even
         * for rows outside the crop. y resets to zero at the beginning of
         * each pass. */
        for (unsigned int y = 0; y < height; ++y) {
            /* A new request makes the partial pixels obsolete. Leave both
             * loops through one cleanup path instead of finishing another
             * pass. */
            if (atomic_load_explicit(cancelled, memory_order_relaxed)) goto failed;
            png_read_row(png, row, NULL);
            sample_row(&crop, row, y, 4, passes == 1 ? -1 : pass);
        }
    }
    /* Read through the end marker before making the page available. */
    png_read_end(png, NULL);
    png_destroy_read_struct(&png, &info, NULL);
    /* Only a complete stream reaches this return. All requested samples
     * now belong to this image. */
    return 1;

failed:
    /* Cancellation and decoder errors leave the page unlabelled. Free the
     * library state before read_artwork considers another file. */
    png_destroy_read_struct(&png, &info, NULL);
    return 0;
}
```

</details>

### [`picture_range`](../src/audio/track_info.c#L148)

Imagine the description is the letter A in UTF-16 little endian. Its bytes are 41 00. Stopping at the first zero would put the start of the image in the middle of the description. Looking for the next whole pair 00 00 finds the real boundary.

<details>
<summary>Read the full function</summary>

```c
static int picture_range(FILE *file, unsigned int size, ArtworkSlice *slice) {
    /* Leave room for a description and the first eight signature bytes.
     * [encoding][MIME][0][type][description][terminator][image ...] */
    unsigned char prefix[1024];
    size_t take = size < sizeof(prefix) ? size : sizeof(prefix);
    long start = ftell(file);
    /* Stop before indexing an incomplete header or an unknown text encoding. */
    if (start < 0 || take < 5 || fread(prefix, 1, take, file) != take || prefix[0] > 3) return 0;
    size_t i = 1; /* The MIME name is always single-byte text. */
    /* Walk to the first zero without treating the file as a trusted C string. */
    while (i < take && prefix[i]) ++i;
    /* Require a type byte and skip pictures such as the back cover (4). */
    if (i + 1 >= take || prefix[i + 1] != 3) return 0;
    i += 2;
    size_t step = prefix[0] == 1 || prefix[0] == 2 ? 2 : 1;
    /* Stop at the first complete zero character. A missing terminator
     * reaches the prefix limit without a usable start address. */
    while (i + step <= take) {
        int end = !prefix[i] && (step == 1 || !prefix[i + 1]);
        i += step;
        /* An ordinary description character leaves another to inspect. */
        if (!end) continue;
        /* Check the bytes themselves. A linked URL or unknown image must
         * never cause a download or load a converter just for its name. */
        if (i + 8 > take || (memcmp(prefix + i, "\xff\xd8\xff", 3) &&
                             memcmp(prefix + i, "\x89PNG\r\n\x1a\n", 8))) return 0;
        slice->start = start + (long)i;
        slice->bytes = size - i;
        /* The image ends at the frame boundary, before the next label. */
        return 1;
    }
    /* A description beyond our bounded prefix is unsupported. */
    return 0;
}
```

</details>

### [`mp3_front_cover`](../src/audio/track_info.c#L197)

A song can store a concert photo before the front cover. Read ten header bytes per frame, skip the first picture by its recorded size and stop at a supported front picture. A size that runs past the tag ends the search safely.

<details>
<summary>Read the full function</summary>

```c
int mp3_front_cover(const char *path, unsigned long long size,
                    const atomic_uint *cancelled, ArtworkSlice *slice) {
    FILE *file = fopen(path, "rb");
    /* The song could have been removed after the directory scan. */
    if (!file) return 0;
    unsigned char header[10]; /* Both the tag and its frames begin with ten bytes. */
    int found = 0;
    /* Reject altered bytes and extended headers, just like the text reader.
     * Check the declared tag against the actual file before any seeks. */
    if (fread(header, 1, 10, file) != 10 || memcmp(header, "ID3", 3) ||
        (header[3] != 3 && header[3] != 4) || (header[5] & 0xc0)) goto close_file;
    int bits = header[3] == 4 ? 7 : 8;
    unsigned int limit = 10 + read_size(header + 6, 7);
    /* Even a valid picture signature cannot rescue a truncated tag. */
    if (limit > size) goto close_file;
    unsigned int next = 10; /* Offset of the first frame, always within a 28-bit tag plus ten. */
    /* Cap work at 128 frames. Each pass advances by one header and its
     * declared payload. Padding or an incomplete final header ends the walk. */
    for (int i = 0; i < 128 && next + 10 <= limit; ++i) {
        /* No reliable next field after a short read, a failed seek or cancellation. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed) ||
            fseek(file, next, SEEK_SET) || fread(header, 1, 10, file) != 10 || !header[0]) break;
        next += 10;
        unsigned int bytes = read_size(header + 4, bits);
        /* Subtract first so a corrupt four-byte length cannot wrap an addition. */
        if (!bytes || bytes > limit - next) break;
        next += bytes;
        /* Keep compressed, encrypted or specially encoded frames out of
         * the ordinary JPEG and PNG readers. Text needs no payload reads. */
        if (!header[9] && !memcmp(header, "APIC", 4) && picture_range(file, bytes, slice)) {
            found = 1;
            break; /* The first supported front picture owns this song. */
        }
    }
close_file:
    fclose(file);
    /* A failed probe leaves the music and its text available as usual. */
    return found;
}
```

</details>

### [`cover_publish`](../src/audio/cover.c#L676)

Try switching between a red cover and a blue one. While the worker checks blue, the screen can finish drawing red. Main accepts the new rows between frames, or frees them if you already skipped ahead.

<details>
<summary>Read the full function</summary>

```c
void cover_publish(int accept) {
    /* Folder reuse and cache misses can leave no temporary rows to free. */
    if (!incoming) return;
    /* Never keep the identity of a cancelled picture with the old pixels. */
    if (!accept) page_valid = 0;
    /* Reject short or damaged reads even when main still wants the song. */
    if (page_valid) {
        memcpy(pixels, incoming, ART_ROWS);
        sceKernelDcacheWritebackRange(pixels, ART_ROWS);
    }
    free(incoming);
    incoming = NULL;
}
```

</details>

### [`next_picture_song`](../src/audio/cover.c#L750)

After song A the open directory remembers where to find B. If you start a song during the search, the worker can yield without reopening the album and rescanning A.

<details>
<summary>Read the full function</summary>

```c
static int next_picture_song(const atomic_uint *cancelled) {
    SceIoDirent item; /* PSP writes one filename and its attributes per read. */
    /* Each read advances the handle. Yield on cancellation without losing
     * our place, and close the handle on either EOF or a failed read. */
    while (!atomic_load_explicit(cancelled, memory_order_relaxed)) {
        memset(&item, 0, sizeof(item));
        int read = sceIoDread(scan->directory, &item);
        /* End of directory advances normally. A driver error also ends
         * this folder but warns that some songs could be missing. */
        if (read <= 0) {
            /* Zero means every song was checked. */
            if (read < 0) incomplete = 1;
            sceIoDclose(scan->directory);
            scan->directory = -1;
            ++scan->next;
            return 0;
        }
        /* Ignore directories and unrelated files without opening them. */
        if (FIO_S_ISDIR(item.d_stat.st_mode) || FIO_SO_ISDIR(item.d_stat.st_attr) ||
            audio_format(item.d_name) != AUDIO_MP3) continue;
        int n = snprintf(scan->song, sizeof(scan->song), "%s/%s", scan->folder, item.d_name);
        /* A truncated identity could show a different song. Only return
         * names that fit both the path buffer and the saved header. */
        if (n > 0 && n < MUSIC_PATH_SIZE) return 1;
        scan->song[0] = 0;
    }
    /* The open handle belongs to the worker until it resumes or shuts down. */
    return 0;
}
```

</details>

### [`read_picture_bytes`](../src/modules/graphics/artwork.c#L564)

Try asking for 4096 bytes with just 30 left. The helper returns at most 30. The next request gets zero even if the MP3 continues for another three minutes.

<details>
<summary>Read the full function</summary>

```c
static int read_picture_bytes(void *context, char *buffer, int count) {
    PictureInput *input = context;
    /* End the temporary stream even though the song itself continues. */
    if (!input->remaining || count <= 0) return 0;
    /* Never let a read extend past the declared frame length. */
    if ((unsigned int)count > input->remaining) count = (int)input->remaining;
    size_t received = fread(buffer, 1, count, input->song);
    input->remaining -= received;
    /* A short read advances by only the bytes the decoder will see. */
    return (int)received;
}
```

</details>

### [`checkEmbedded`](../tests/ppsspp-navigation.mjs#L2391)

Run `bash scripts/ppsspp-test.sh --embedded release/EBOOT.PBP`. Green wins with a folder cover. Without it, a red JPEG and blue PNG follow their own songs. A back cover and an eight-byte fragment both leave the theme visible. A warm launch retries only the damaged image.

<details>
<summary>Read the full function</summary>

```js
async function checkEmbedded() {
    const folder = process.argv[3] === 'embedded-folder';
    const cold = process.argv[3] === 'embedded-tracks';
    const warm = process.argv[3] === 'embedded-cache';
    const base = process.argv[2];
    // All four songs share green at first. Without that image we want
    // the JPEG, PNG, and placeholders for back-only and truncated pictures.
    const colors = folder ? Array(4).fill('00FF00') : ['FF0000', '0000FF', 'DEE7EF', 'DEE7EF'];
    // From Browse, L shows the only album. Its miniature occupies
    // x=12..27 and y=53..68. Either song can come first in a directory.
    await delay(650);
    await press('ltrigger');
    await delay(300);
    const tile = process.argv[3] + '-tile';
    await capture(tile, null, 'progress');
    const center = execFileSync('magick', [base + '/' + tile + '.png',
        '-format', '%[hex:p{20,61}]', 'info:']).toString().slice(0, 6);
    assert.ok(colors.slice(0, 2).includes(center), 'Album miniature: ' + center);
    await press('rtrigger');
    await press('right');
    await press('cross');
    await openPlayerFromBrowse();
    for (let i = 0; i < colors.length; ++i) {
        // Change tracks without leaving Now Playing. Allow time for the
        // metadata reply before sampling a point inside the image.
        if (i) await press('right');
        await delay(250);
        const name = process.argv[3] + '-' + i;
        await capture(name, null, 'progress');
        const pixel = execFileSync('magick', [base + '/' + name + '.png',
            '-format', '%[hex:p{45,75}]', 'info:']).toString().slice(0, 6);
        assert.equal(pixel, colors[i], name);
    }
    // The former folder entry remains cached. A back cover adds no file.
    const names = readdirSync(base + '/cache/artwork');
    assert.equal(names.length, folder ? 1 : 3);
    assert.ok(outputs().length > 10);
    const loads = log().match(/sceKernelStartModule\(.*PSPlayerArt/g) ?? [];
    // The damaged JPEG can only be rejected by the decoder. Count
    // that failed attempt separately from hits on the two valid songs.
    assert.equal(loads.length, folder ? 1 : cold ? 3 : warm ? 1 : 2, 'Unexpected artwork conversions');
    console.log('PASS', process.argv[3], colors, loads.length, 'converter starts');
}
```

</details>
