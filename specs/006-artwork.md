# 006 · From a folder image to a PSP texture

[Function index](functions/README.md) · [Measured costs](004-mvp-alignment.md#step-6-evidence) · [Playback tests](003-playback-tests.md#folder-artwork)

## When do we decode again?

Start Kaizin while the player is still checking your albums. The song can
start immediately. On either tab, three moving dots beside **Art** mean the
worker is preparing a picture. If Kaizin is missing its picture, the placeholder
can fill in while the track keeps playing. Switch to Under Blue first and
Kaizin's finished picture goes into the cache without replacing Under Blue.

```mermaid
flowchart TD
    A[Launch] --> S[Scan music folders and publish Playlist]
    S --> B[File worker has a free turn]
    B --> C{Another album with a song?}
    C -->|No| D[Close directories and free scratch page]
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
    J -->|Still the selected album| M
```

[file_worker_poll](005-file-worker.md#file_worker_poll) gives folder lists,
song details and badges priority. One idle turn walks at most 64 directory
entries or checks one folder. The worker follows Browse's first accessible music root, including nested folders.
Once the sorted [collection index](playlist.md) is visible, it prepares
the optional demo and then the albums. A memory wait leaves names usable.
A supported filename is enough to identify an album. Photos alone do not
trigger conversion. One directory handle stays open per level until the
walk returns to the parent or the worker exits.

The walk runs once. A skip or a new folder request can interrupt a reader
between rows. Its folder stays pending until the worker gets another turn.
After the walk finishes, a missing or changed picture waits until relaunch.
A cache hit checks all saved rows, so a cold launch can read up to the cache
budget even when no conversion is needed. Song selection alone never loads
the reader. A second song on the same displayed page skips even the disk read.

### What stays in memory?

The graphics chip reads the usual 128 KiB page from system RAM. During the
walk a separate 128 KiB scratch page and about 5 KiB of directory state
come from the player's existing 4 MiB heap. This keeps the displayed cover
safe while the worker checks another album. There is no additional VRAM.
A failed scratch allocation postpones the walk. A missing reader leaves
music and valid entries available.

[cover_has_room](#cover_has_room) checks the PSP's available user memory
before each reader load. The 12 MiB private heap plus a 1 MiB allowance
for code and data must fit together. The player also leaves 6 MiB free
for audio and system work. These are conservative admission thresholds.
They do not reserve RAM or guarantee that a later allocation will succeed.

| Free in total | Largest gap | Result |
| ---: | ---: | --- |
| 20 MiB | 10 MiB | Wait for a continuous block of at least 13 MiB |
| 15 MiB | 14 MiB | Wait for at least 19 MiB free in total |
| 20 MiB | 14 MiB | Try the reader and check the 6 MiB margin again after startup |

If a check fails, the worker keeps the current album and checks RAM at most
once per second. Later albums wait behind it. Folder and song requests can
still read existing cache entries. A reader that starts is stopped and
unloaded before the worker saves the rows. The dots stop too. A load or
decode failure leaves a placeholder until the next launch.

### What stays on the card?

Each file under `cache/artwork/` in the application folder is named
with eight hexadecimal digits derived from the folder path. Compare the
full path in the header too. If two paths share a filename, one entry may
replace the other, but the wrong cover cannot pass that path check.

| Part of a version 2 file | Bytes | Why keep it? |
| --- | ---: | --- |
| Header | 1,120 | Folder, three source sizes and dates, layout, version and checksum |
| RGB565 rows | 86,016 | 168 rows × 256 stored colors × 2 bytes |
| Total | 87,136 | One read goes straight into the existing page after checking the header |

Version 2 puts a [16 × 16 thumbnail](playlist.md#where-the-thumbnails-go)
in four strips beside the visible square. The checksum covers both sizes.
Older entries regenerate on the first launch with this reader.

At a compile-time budget of 64 MiB, 770 files fit by byte count.
Reserve one place for `pending.tmp`, leaving 769 albums. This counts
file contents. Filesystem allocation units and directory entries can
occupy additional card space. A list of 769 numbers costs 3,076 bytes in
RAM. To avoid repeatedly evicting the first albums on every startup, the
conversion pass stops after 769 usable pictures including cache hits. Albums beyond
that point can still use existing entries. Each verified visit moves its number to the newest end. When full, evict
the least recently visited entry. Across restarts the untouched entries
start in directory order to avoid writing access history to the card.

Replacing or removing a source is checked on the next folder change
or relaunch. A replacement preserving both the size and the filesystem
timestamp can evade this check. Clearing the cache while the app is closed
forces regeneration. Startup repairs missing or damaged entries within the same budget.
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
   from the song and tells [cover_load](#cover_load) which folder to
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

### [`cover_step`](../src/audio/cover.c#L606)

Follow Artist/01 and Artist/02. When the first song in 01 appears, save the folder
and return to main. The next free turn checks the picture. A skip can interrupt
that check and leave 01 pending. Once the check finishes, later songs in 01
cost no further conversions. Closing 01 leaves the Artist cursor ready for 02.

<details>
<summary>Read the full function</summary>

```c
CoverProgress cover_step(const atomic_uint *cancelled, const TextureRegion **ready) {
    *ready = NULL; /* Most turns have nothing new to display. */
    /* Allocate once. Zero counts mean no open directories or pending work. */
    if (!scan) {
        scan = calloc(1, sizeof(*scan));
        /* Even without scratch space, playback can use existing cache files. */
        if (!scan) return COVER_WAIT;
        SceIoStat info = {0};
        /* The bundled demo lives outside the normal music tree. */
        if (sceIoGetstat("demo/track.mp3", &info) >= 0) {
            scan->demo = 1;
        }
    }
    /* Names come first. Even a long wait for JPEG memory must leave
     * every discovered album selectable. Prepare just one cover per turn. */
    if (collections_ready()) {
        /* Stop writing when the cache is full to avoid evicting earlier albums. */
        if (scan->pictures == ART_CAPACITY || (!scan->demo && scan->next == collections.albums)) {
            cover_scan_close();
            return COVER_DONE;
        }
        strcpy(scan->folder, scan->demo ? "demo" : collections.paths[scan->next]);
        /* While waiting, check only RAM. A healthy entry on the first
         * visit works with any amount of free module space. */
        if (scan->waiting && !cover_has_room()) return COVER_WAIT;
        int found = fetch_cover(scan->folder, cancelled, scan->scratch, 1);
        /* A fragmented heap can recover when a software decoder unloads. */
        scan->waiting = found < 0;
        /* Ask main for a one-second delay so we never spin on low RAM. */
        if (scan->waiting) return COVER_WAIT;
        /* A skip may have stopped a JPEG halfway through. Retry this
         * folder after the user's request has received its reply. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed)) return COVER_MORE;
        /* A completed album advances even if it has no picture. Only a
         * verified square permits a later tile read. Demo has no index. */
        if (scan->demo) scan->demo = 0;
        else {
            /* Remember successful verification before moving to the next album. */
            atomic_store(&prepared[scan->next], found == 1);
            ++scan->next;
        }
        /* Update a placeholder only for the album still selected. Never
         * overwrite a page that the graphics chip could be reading. */
        if (found && !page_valid && !strcmp(scan->folder, cover_folder)) {
            memcpy(pixels, scan->scratch, ART_ROWS);
            sceKernelDcacheWritebackRange(pixels, ART_ROWS);
            page_valid = 1;
            *ready = &cover_region;
        }
        /* A walk longer than the cache could evict its own first album
         * and redo the same writes on every launch. Count successful
         * pictures, including hits. Empty folders consume no places. */
        if (found) ++scan->pictures;
        /* Leave any further directory reads for the next turn. */
        return COVER_MORE;
    }
    /* Follow Browse's first accessible root, including its local fallback. */
    if (!scan->depth) {
        static const char *const roots[] = {MUSIC_ROOT, PSP_MUSIC_ROOT, "MUSIC"};
        /* Move to the next layout only after an open fails. */
        for (size_t i = 0; i < sizeof(roots) / sizeof(*roots); ++i) {
            SceUID dir = sceIoDopen(roots[i]);
            /* This root owns the rest of the walk. Ignore later aliases. */
            if (dir >= 0) {
                /* Keep the same root for a new playlist even if this
                 * directory has no albums. The string survives the walk. */
                collections.root = roots[i];
                strcpy(scan->folder, roots[i]);
                scan->level[0].dir = dir;
                scan->depth = 1;
                break;
            }
        }
    }
    /* Each read advances one directory or finishes it. The fixed budget
     * gives a waiting title a turn even inside a very large album. */
    for (int i = 0; scan->depth && i < 64; ++i) {
        /* All open cursors stay valid for the next turn. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed)) return COVER_MORE;
        int top = scan->depth - 1; /* Last occupied level, counting from zero. */
        SceIoDirent item = {0};   /* Do not pass an old driver pointer back. */
        /* A missing subfolder or an exhausted one both return to its parent. */
        if (sceIoDread(scan->level[top].dir, &item) <= 0) {
            sceIoDclose(scan->level[top].dir);
            /* Only a child added a slash that we need to remove. */
            if (--scan->depth) *strrchr(scan->folder, '/') = 0;
            continue; /* There is no filename in this reply. */
        }
        item.d_name[sizeof(item.d_name) - 1] = 0;
        /* Skip hidden names, especially the links to self and parent. */
        if (item.d_name[0] == '.') continue;
        /* Different PSP drivers identify folders in different fields. */
        if (FIO_S_ISDIR(item.d_stat.st_mode) || FIO_SO_ISDIR(item.d_stat.st_attr)) {
            size_t end = strlen(scan->folder); /* Where to restore the parent on failure. */
            /* Reserve one slash and the final zero. Never open a truncated name. */
            if (end + strlen(item.d_name) + 2 > sizeof(scan->folder)) continue;
            scan->folder[end] = '/';
            strcpy(scan->folder + end + 1, item.d_name);
            SceUID dir = sceIoDopen(scan->folder);
            /* A failed open leaves the parent ready for another sibling. */
            if (dir < 0) scan->folder[end] = 0;
            else {
                /* This slot may still describe a previously visited sibling. */
                scan->level[scan->depth].dir = dir;
                scan->level[scan->depth++].checked = 0;
            }
        } else if (!scan->level[top].checked && audio_format(item.d_name) != AUDIO_UNKNOWN) {
            /* A playable suffix identifies an album. Later songs share the
             * same picture, but keep walking for possible subfolders. */
            scan->level[top].checked = 1;
            collections_add(scan->folder, NULL);
        } else {
            /* A playlist can occur before or after this folder's first song. */
            collections_add(scan->folder, item.d_name);
        }
    }
    /* A full budget leaves work for later. No root means we are finished. */
    if (scan->depth) return COVER_MORE;
    /* Album slots begin at zero and never move. The worker must
     * leave the editable playlist count to main after publication. */
    scan->next = 0;
    collections_publish();
    return COVER_MORE;
}
```

</details>

### [`cover_has_room`](../src/audio/cover.c#L389)

Try two 10 MiB gaps. The sum exceeds 19 MiB, but neither gap can hold
13 MiB together. The worker keeps its place and retries the RAM check
after a second without opening the image library.

<details>
<summary>Read the full function</summary>

```c
static int cover_has_room(void) {
    const unsigned int reader = (ARTWORK_HEAP_KIB + 1024u) * 1024u;
    /* A short total already rules out conversion. Otherwise test the gap. */
    return sceKernelTotalFreeMemSize() >= reader + ART_RESERVE &&
           sceKernelMaxFreeMemSize() >= reader;
}
```

</details>

### [`fetch_cover`](../src/audio/cover.c#L472)

Imagine a cover.png with a newer date than the saved header. With prepare
zero the song gets a placeholder. With prepare one the startup job can
load the reader, make the new colors and attempt a save. Either way the
source stays in the music folder and all writes go beside the executable.

<details>
<summary>Read the full function</summary>

```c
static int fetch_cover(const char *folder, const atomic_uint *cancelled,
                       unsigned short *page, int prepare) {
    static const char *const names[ARTWORK_SOURCES] = {"cover.jpg", "cover.jpeg", "cover.png"};
    char storage[ARTWORK_SOURCES][MP3_PATH_SIZE]; /* Paths live until the reader returns. */
    const char *paths[ARTWORK_SOURCES];          /* Empty string for each missing source. */
    CoverHeader header;
    memset(&header, 0, sizeof(header)); /* Includes unused path bytes and padding. */
    strcpy(header.key.folder, folder);
    header.key.version = ARTWORK_VERSION;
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
    for (int i = 0; i < ARTWORK_SOURCES; ++i) {
        paths[i] = "";
        int length = snprintf(storage[i], sizeof(storage[i]), "%s%s/%s", base, folder, names[i]);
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
    /* Count a verified folder as visited so later repairs evict older,
     * unchecked entries first. A second song can still reuse the RAM page. */
    if (read_cover(path, &header.key, page)) {
        /* A failed directory listing still leaves a verified picture. */
        if (index_covers()) remember_cover(id);
        return 1;
    }
    /* This is the boundary between playback and the startup converter. */
    if (!prepare) return 0;

    int complete = make_cover(paths, cancelled, page);
    /* Incomplete rows and interrupted conversions must never reach disk. */
    if (complete == 1 && !atomic_load_explicit(cancelled, memory_order_relaxed))
        save_cover(path, id, &header, page);
    /* End the animation even if loading, decoding or saving failed. */
    atomic_store_explicit(&converting, 0, memory_order_relaxed);
    return complete;
}
```

</details>

### [`cover_scan_close`](../src/audio/cover.c#L585)

Exit while RAM is scarce inside Artist/01. The three handles for 01,
Artist and the music root are still open. Decrementing depth before
indexing closes each one exactly once, then frees the scratch page.
The page currently visible on screen lives separately.

<details>
<summary>Read the full function</summary>

```c
void cover_scan_close(void) {
    /* An early exit before the first idle turn has nothing to release. */
    if (!scan) return;
    /* Move back one level per close. Zero means no parent remains. */
    while (scan->depth) sceIoDclose(scan->level[--scan->depth].dir);
    free(scan);
    scan = NULL;
}
```

</details>

### [`cover_spinner`](../src/audio/cover.c#L739)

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

### [`read_cover`](../src/audio/cover.c#L318)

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
                !memcmp(&header.key, key, sizeof(*key)) &&
                sceIoRead(file, page, ART_ROWS) == ART_ROWS &&
                header.checksum == cover_hash(page, ART_ROWS);
    sceIoClose(file);
    /* Only matching, complete rows let the caller skip the decoder. */
    return valid;
}
```

</details>

### [`make_cover`](../src/audio/cover.c#L410)

Keep the scratch page in the player. The file worker lends it to the reader for one call and can give the module back before saving a single byte. A missing reader only costs a picture on a cache miss.

<details>
<summary>Read the full function</summary>

```c
static int make_cover(const char *const *paths, const atomic_uint *cancelled, unsigned short *page) {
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
        module = sceKernelLoadModule(path, 0, NULL);
        /* The song remains playable even if the reader is missing. */
        if (module < 0) return 0;
        ArtworkLink link = { ARTWORK_VERSION, &entry };
        int result = sceKernelStartModule(module, sizeof(link), &link, &status, NULL);
        started = result >= 0 && status == 0;
        /* Sound may have started between the check and module startup.
         * Give the heap back immediately if our margin disappeared. */
        if (started && sceKernelTotalFreeMemSize() < ART_RESERVE) complete = -1;
        /* Only a running reader with a valid address may write the page. */
        else if (started && entry) complete = entry(paths, cancelled, page);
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

### [`save_cover`](../src/audio/cover.c#L346)

A full card may accept the header and only half the rows. Write them under a temporary name. Only a successful close after both full writes permits replacement. The currently selected album can use the finished rows either way.

<details>
<summary>Read the full function</summary>

```c
static void save_cover(const char *path, unsigned int id, CoverHeader *header, const unsigned short *page) {
    /* Existing directories are fine. Opening the temporary file below
     * is the real test of whether the application folder is writable. */
    sceIoMkdir("cache", 0777);
    sceIoMkdir(ART_DIRECTORY, 0777);
    /* Without a complete listing we cannot enforce the storage budget. */
    if (!index_covers()) return;
    int file = sceIoOpen(ART_PENDING, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0666);
    /* A read-only installation can still update the selected album. */
    if (file < 0) return;
    header->checksum = cover_hash(page, ART_ROWS);
    /* A short header leaves no usable place for the rows. Always close
     * the handle, even if the first write already failed. */
    int full = sceIoWrite(file, header, sizeof(*header)) == sizeof(*header) &&
               sceIoWrite(file, page, ART_ROWS) == ART_ROWS;
    int closed = sceIoClose(file);
    /* Only a complete temporary file can replace a stale or damaged one.
     * Some PSP filesystems require the old name to be free before rename. */
    if (full && closed >= 0 && remember_cover(id)) {
        sceIoRemove(path);
        /* Success moved the temporary file, so there is nothing to clean. */
        if (sceIoRename(ART_PENDING, path) >= 0) return;
        /* A failed rename makes the in-memory directory count uncertain. */
        indexed = 0;
    }
    /* The next album must never open a partially written entry. */
    sceIoRemove(ART_PENDING);
}
```

</details>

### [`index_covers`](../src/audio/cover.c#L245)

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

### [`remember_cover`](../src/audio/cover.c#L283)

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

### [`cover_hash`](../src/audio/cover.c#L132)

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

### [`cover_load`](../src/audio/cover.c#L544)

Try switching from A to B when B has only half a cache file. The worker
records B as the requested folder but leaves page_valid clear. Now neither
album can display the mixed rows. If startup supplies a complete B before
you switch again, only its picture arrives. No track labels get replaced.

<details>
<summary>Read the full function</summary>

```c
const TextureRegion *cover_load(const char *folder, const atomic_uint *cancelled) {
    /* An obsolete request must leave the current choice alone. */
    if (atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;
    /* Only a complete picture makes the fast path safe. */
    if (page_valid && !strcmp(folder, cover_folder)) return &cover_region;
    strcpy(cover_folder, folder);
    page_valid = fetch_cover(folder, cancelled, pixels, 0) == 1;
    /* Never give the graphics chip a partial or superseded read. */
    if (!page_valid || atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;
    /* Flush the CPU's latest colors to RAM before the graphics chip reads. */
    sceKernelDcacheWritebackRange(pixels, ART_ROWS);
    return &cover_region;
}
```

</details>

### [`module_start`](../src/codecs/artwork.c#L603)

The PSP copies the startup message. Its pointer still reaches the worker’s local variable. That is how the reader sends back a function address without making the player link the image libraries.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    ArtworkLink *link = argp;
    /* An old player may have sent fewer bytes. Check the size first. */
    if (args != sizeof(*link) || !link || link->version != ARTWORK_VERSION || !link->entry) return 1;
    /* The C runtime expects a program name before the first fopen. */
    char *argv[] = {"artwork.prx", NULL};
    __libcglue_init(1, argv);
    *link->entry = read_artwork;
    /* Only this success path gives the worker a callable address. */
    return 0;
}
```

</details>

### [`read_artwork`](../src/codecs/artwork.c#L553)

The worker calls this function once for a missing cover. Try a broken JPEG next to a good PNG. The JPEG reader closes its file before the next iteration, so one conversion job can still supply the PNG.

<details>
<summary>Read the full function</summary>

```c
static int read_artwork(const char *const *paths, const atomic_uint *cancelled,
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

### [`module_stop`](../src/codecs/artwork.c#L625)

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

### [`prepare_crop`](../src/codecs/artwork.c#L78)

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

### [`sample_row`](../src/codecs/artwork.c#L163)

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

### [`cover_pixel`](../src/codecs/artwork.c#L123)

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

### [`jpeg_progress`](../src/codecs/artwork.c#L230)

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

### [`decode_jpeg`](../src/codecs/artwork.c#L290)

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

### [`jpeg_error`](../src/codecs/artwork.c#L211)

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

### [`cmyk_to_rgb`](../src/codecs/artwork.c#L255)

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

### [`decode_png`](../src/codecs/artwork.c#L425)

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
