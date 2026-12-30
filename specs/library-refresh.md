# Open Playlist while the card is being checked

[Function index](functions/README.md) · [Disk layout](library-format.md) · [Playlist](playlist.md)

Press **R** as soon as Now Playing appears. A returning listener can open
an album from the previous list while **Scan** (Spanish **Leer**) spins
in the footer. The first run needs to find the names before Playlist has
rows. Browse, playback and button handling remain available. A small card
may finish before you see the dots. The folder count is unknown at launch,
so the dots mean work is in progress and make no percentage claim.

[Force rebuild cache](cache-rebuild.md) starts this same walk from Settings.
Its extra flag asks for a fresh save even when the final names are identical.
A missing root or an incomplete listing leaves the previous index in place.

## How a new album appears

Suppose you add A before Eve. Leave Eve highlighted during the refresh.
The first launch had Eve in slot zero. The new sorted list has Eve in
slot one. [Publication](playlist.md#collections_publish) looks up the old
full path while it still exists, then moves the selection. If Eve has gone,
the browser returns to the collection list. Your independent Now Playing
order survives either change. A menu borrowing a filename delays publication
until you close it.

```mermaid
sequenceDiagram
    participant M as Main and controls
    participant F as File worker
    participant A as Audio thread
    F->>M: Offer last complete index if available
    loop Until all folders are checked
        M->>F: Allow up to 64 directory reads
        F->>M: Finish this turn and retain open folders
        opt Listener chooses a song
            M->>F: Give the selected folder or title priority
            M->>A: Play from the independent queue
        end
    end
    F->>M: Offer changed names or keep existing rows
    M->>F: Save if needed, then check pictures
```

[Main](003-now-playing.md#main) polls the [file worker](005-file-worker.md#file_worker_poll)
without waiting. The DONE event means the file thread has stopped writing
its answer. Main can transfer ownership of a complete list between jobs.
The [footer](003-now-playing.md#render_art_status) reuses the existing
theme accent, text color and animated dots. **Art** can follow **Scan**
while a missing picture is being converted.

The visible and incoming lists each hold up to 1,024 pointers (4 KiB each
on PSP) and allocate only the names found, up to 96 KiB each. A single
directory walk keeps one 1 KiB path and 512 pairs of 32-bit numbers for
open directories. Publishing transfers the strings and frees the old ones.
The [cover scratch page](006-artwork.md#cover_step) is allocated after
discovery. No extra thread, decoder, VRAM page or song database is needed.

A failed directory read or oversized library leaves the last good list
intact. With no previous list, show the rows that fit and mark the count
as incomplete. Never save that partial result. A new or deleted playlist
also changes the cached names. Adding a song to an existing mix needs no
new index. Opening a mix reads its current contents.

## Checks

- PPSSPP, `bash scripts/ppsspp-test.sh --library`. Six starts passed with
  cold discovery, renamed album and mix, unchanged timestamp, overflow
  retaining a playable mix, backup recovery and a rebuild with a deleted album.
  A separate 12,000-directory test showed the cached list, **Scan** during
  playback and the new row appearing without moving the highlight off Eve.
  Audio output continued. The artwork check converted all 24 covers during
  playback and kept a later playback-only miss out of the converter.
- On PSPLink the first relative rename tried `cache/cache/library.dat`.
  [Use the full destination](#cache_rename) for indexes and pictures.
  After the fix the PSP-3000 wrote a 160-byte index and four 87,136-byte
  covers to a private host directory. The inspector reported two Eve and
  two YOASOBI albums under `ms0:/PSP/MUSIC`. The PSP replaced a stale
  1,024-name index and repaired a damaged primary with a valid backup.
  Captures showed the dots moving and all four covers. An unchanged
  restart kept the index and cover timestamps. The muted player saved
  Lazy Cat at 00:08. The four-folder check finished too quickly for
  sustained playback during discovery on this card. Only the emulator
  used the large tree and overflow fixture.
- The inspector passed four unit tests. Both languages passed the 211
  label checks. The standalone EBOOT ran under PPSSPP. This test leaves
  the installed v0.1 copy untouched.
- Listener check on PSP-3000 with physical controls and the volume reader.
  The listener reported everything worked when checking covers, playing
  a song and browsing. The regular player also saved a 160-byte index.

## Function review

Start with [collections_scan](#collections_scan), then follow the answer through
[file_worker_publish](#file_worker_publish) and [file_browser_refresh](#file_browser_refresh).

### [`clear_index`](../src/files/collections.c#L150)

With two albums and one mix, free slots 0, 1 and 1023. Stopping at slot 2 would lose the mix, and freeing all 1,024 slots could touch old pointers left in the gap.

<details>
<summary>Read the full function</summary>

```c
static void clear_index(CollectionIndex *list) {
    /* Before sorting, albums is still zero. Derive the left range from
     * the two counts maintained even during an interrupted walk. */
    for (int i = 0; i < list->count - list->mixes; ++i) free((void *)list->paths[i]);
    /* The right range ends just before slot COLLECTION_LIMIT. */
    for (int i = COLLECTION_LIMIT - list->mixes; i < COLLECTION_LIMIT; ++i) free((void *)list->paths[i]);
    *list = (CollectionIndex){0};
}
```

</details>

### [`collections_discard`](../src/files/collections.c#L166)

Imagine exiting while checking Eve. Close Eve first and MUSIC next. The screen can still draw from its own separate set of names.

<details>
<summary>Read the full function</summary>

```c
void collections_discard(void) {
    /* Each close gives back one PSP directory handle down to level zero. */
    while (walk.depth) sceIoDclose(walk.level[--walk.depth].dir);
    walk.failed = 0;
    clear_index(&pending);
    pending_bytes = 0;
}
```

</details>

### [`sort_index`](../src/files/collections.c#L185)

Sort only the occupied ends. A new playlist can then take the slot just left of the other playlists without changing any album number.

<details>
<summary>Read the full function</summary>

```c
static void sort_index(void) {
    pending.albums = pending.count - pending.mixes;
    const char **rows = pending.paths;
    qsort(rows, pending.albums, sizeof(*rows), compare_collection);
    qsort(rows + COLLECTION_LIMIT - pending.mixes, pending.mixes, sizeof(*rows), compare_collection);
}
```

</details>

### [`read_index`](../src/files/collections.c#L252)

For a 14-byte name the reader consumes 16 disk bytes and charges 15 bytes against the RAM budget. If the last path is cut short, discard this whole attempt before trying the backup.

<details>
<summary>Read the full function</summary>

```c
static int read_index(const char *filename, const char *root, int verify) {
    FILE *file = fopen(filename, "rb");
    /* A first launch normally comes here. Continue with directory discovery. */
    if (!file) return 0;
    int valid = 0; /* Every failed check below still closes the same stream. */
    unsigned char header[24];
    /* The eight-byte signature includes version and flags. This reader
     * cannot use the older track-and-artist tables as a list of paths. */
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "PSPL\2\0\0\0", 8)) goto close_file;
    unsigned int id = audio_little_word(header + 8);
    unsigned int mixes = audio_little_word(header + 12);
    unsigned int albums = audio_little_word(header + 16);
    unsigned int left = audio_little_word(header + 20);
    /* Check each count before adding. A corrupt unsigned sum could wrap
     * around to a small number and pass an ordinary upper-bound test. */
    if (id >= sizeof(roots) / sizeof(*roots) || mixes > COLLECTION_LIMIT ||
        albums > COLLECTION_LIMIT - mixes || left > PATH_BUDGET) goto close_file;
    /* A different active root makes this snapshot inapplicable. */
    if (root && strcmp(root, roots[id])) goto close_file;
    size_t base = strlen(roots[id]);
    /* A verification pass can compare strings directly, using no second
     * allocation even if the player is nearly out of memory. */
    if (verify) {
        /* Matching totals alone would miss a mix misclassified as a folder. */
        if (mixes != (unsigned int)collections.mixes || albums != (unsigned int)collections.albums)
            goto close_file;
    } else {
        /* The root comes from the permanent table, never from writable input. */
        pending.root = roots[id];
    }
    /* Consume one bounded row per pass. A zero count is a valid empty library. */
    for (unsigned int i = 0; i < mixes + albums; ++i) {
        unsigned char length[2];
        char path[MUSIC_PATH_SIZE];
        /* A missing length would put the next read at an unknown boundary. */
        if (fread(length, 1, 2, file) != 2) goto close_file;
        unsigned int size = length[0] + 256u * length[1];
        /* Count one extra byte for the final zero used in RAM. Reject a
         * shorter embedded string before treating these bytes as a path. */
        if (size < base || size >= sizeof(path) || size >= left ||
            fread(path, 1, size, file) != size || memchr(path, 0, size)) goto close_file;
        left -= size + 1;
        path[size] = 0;
        const char *tail = path + base;
        /* MUSIC2 is not MUSIC. The walk also skips hidden names. Disallow
         * traversal, other drives and empty path components from a cache. */
        if (memcmp(path, roots[id], base) || (*tail && (*tail != '/' || path[size - 1] == '/')) ||
            strstr(tail, "/.") || strstr(tail, "//") || strpbrk(tail, "\\:\r\n")) goto close_file;
        /* The just-written file must match even when only one name changed. */
        if (verify) {
            /* A mismatch keeps the backup and prevents publishing a bad write. */
            if (strcmp(path, collections_path(i))) goto close_file;
            continue;
        }
        char *name = NULL;
        /* Split a playlist into folder and name for the same extension
         * filter used during discovery. An album keeps its whole path. */
        if (i < mixes) {
            /* The root can hold loose songs but cannot itself be a mix. */
            if (!*tail) goto close_file;
            name = strrchr(path, '/');
            *name++ = 0;
        }
        collections_add(path, name);
        /* A failed allocation or invalid suffix cannot silently lose a row. */
        if ((unsigned int)pending.count != i + 1) goto close_file;
    }
    /* Reject hidden extra rows as well as a truncated last path. */
    valid = !left && fgetc(file) == EOF && !ferror(file);
close_file:
    fclose(file);
    return valid;
}
```

</details>

### [`cache_rename`](../src/files/collections.c#L338)

The USB bridge starts a relative destination in the old file’s folder. Giving it the whole name prevents a second cache directory from appearing in the path. Both cover and library writers use this call.

<details>
<summary>Read the full function</summary>

```c
int cache_rename(const char *source, const char *target) {
    char path[MUSIC_PATH_SIZE]; /* Temporary destination on the worker stack. */
    /* A missing working directory makes the intended destination ambiguous. */
    if (!getcwd(path, sizeof(path)) || !path[0]) return 0;
    size_t base = strlen(path);
    /* The device root ends in a slash already. Reserve one more byte
     * only below it, and keep the last byte for the terminating zero. */
    int slash = path[base - 1] != '/';
    /* Never install a file under a shortened name, even in a deep folder. */
    if (base + slash + strlen(target) >= sizeof(path)) return 0;
    /* For host0:/player insert a separator before the word cache. */
    if (slash) path[base++] = '/';
    strcpy(path + base, target);
    /* The driver returns a negative error code when a move fails. */
    return sceIoRename(source, path) >= 0;
}
```

</details>

### [`collections_save`](../src/files/collections.c#L364)

Imagine the card fills during the final row. The temporary copy fails verification or close, so the previous file stays in place. The player still has the new list in memory.

<details>
<summary>Read the full function</summary>

```c
int collections_save(void) {
    /* Never replace a complete library with a partial or unavailable tree. */
    if (!collections.root || collections.truncated) return 0;
    sceIoMkdir("cache", 0777); /* An existing cache directory is fine. */
    FILE *out = fopen(INDEX_TEMP, "wb");
    /* A read-only card still permits listening with the in-memory list. */
    if (!out) return 0;
    /* The scanner always supplies one of the three permanent roots.
     * Write the same little-endian fields on every machine, with no
     * compiler padding, addresses or track metadata on disk. */
    unsigned int id = collections.root == roots[0] ? 0 : collections.root == roots[1] ? 1 : 2;
    unsigned int fields[] = {id, collections.mixes, collections.albums, used};
    unsigned char header[24] = {'P','S','P','L',2};
    /* Four words occupy the final sixteen bytes. For 1,024 the first
     * two bytes are 0 and 4. Each shift exposes the next eight bits. */
    for (int i = 0; i < 16; ++i) header[8 + i] = fields[i / 4] >> (8 * (i % 4));
    int ok = fwrite(header, 1, sizeof(header), out) == sizeof(header);
    /* Save mixes before albums. Stop at the first failed write, keeping
     * the zero terminator in RAM only. Each path fits in 1,023 bytes. */
    for (int i = 0; ok && i < collections.count; ++i) {
        const char *path = collections_path(i);
        size_t size = strlen(path);
        unsigned char length[2] = {size, size >> 8};
        ok = fwrite(length, 1, 2, out) == 2 && fwrite(path, 1, size, out) == size;
    }
    /* Closing can still report a late error while flushing buffered bytes. */
    if (fclose(out) || !ok || !read_index(INDEX_TEMP, collections.root, 1)) goto discard;
    SceIoStat stat = {0};
    int saved = 0;
    /* Keep a known-good backup if the primary was damaged at startup. */
    if (sceIoGetstat(INDEX_PATH, &stat) >= 0) {
        /* An older successful installation is recoverable until we have
         * checked the new final name. Remove only YAPMP's own cache files. */
        if (recovered) sceIoRemove(INDEX_PATH);
        else {
            /* The primary is the known good file in this case. */
            sceIoRemove(INDEX_BACKUP);
            /* If the old file cannot move, it stays usable as it is. */
            saved = cache_rename(INDEX_PATH, INDEX_BACKUP);
            /* Do not attempt to overwrite a name that could not be moved. */
            if (!saved) goto discard;
        }
    }
    /* Only a successful rename makes this the next launch's cache. */
    if (cache_rename(INDEX_TEMP, INDEX_PATH)) {
        /* Retire the old file only after the final name opens correctly. */
        if (read_index(INDEX_PATH, collections.root, 1)) {
            sceIoRemove(INDEX_BACKUP);
            recovered = 0;
            return 1; /* The primary passed verification under its final name. */
        }
        sceIoRemove(INDEX_PATH);
    }
    /* On failure the next launch can also recover a remaining backup. */
    if (saved) cache_rename(INDEX_BACKUP, INDEX_PATH);
discard:
    sceIoRemove(INDEX_TEMP);
    /* Let a manual refresh distinguish a write failure from success. */
    return 0;
}
```

</details>

### [`collections_scan`](../src/files/collections.c#L438)

After opening a folder, its directory handle remembers which name comes next. A Play request between the 64th and 65th reads leaves that position intact. Compare paths at the end to catch a rename with no change in count.

<details>
<summary>Read the full function</summary>

```c
LibraryStep collections_scan(const atomic_uint *cancelled, int force) {
    /* Only the first turn of a walk needs to choose a music root. */
    if (!walk.depth) {
        const char *root = NULL;
        /* The first accessible location wins, just as in Browse. */
        for (size_t i = 0; i < sizeof(roots) / sizeof(*roots); ++i) {
            int dir = sceIoDopen(roots[i]);
            /* A missing directory permits the next supported layout. */
            if (dir < 0) continue;
            walk.root = root = roots[i];
            strcpy(walk.folder, root);
            walk.level[0].dir = dir;
            walk.level[0].checked = 0;
            walk.depth = 1;
            break;
        }
        /* Only a cold launch can restore the previous list. An edit that
         * restarted this walk already has a newer visible list in RAM. */
        if (!force && !collections_ready()) {
            /* A missing or damaged primary may have a backup from a
             * previous interrupted save. Never combine their partial rows. */
            static const char *const files[] = {INDEX_PATH, INDEX_BACKUP};
            /* Prefer the primary, then try the backup once. */
            for (int i = 0; i < 2; ++i) {
                /* Offer the cached rows before reading the first directory.
                 * The open root belongs to the walk, outside the index. */
                if (read_index(files[i], root, 0)) {
                    recovered = i == 1;
                    sort_index();
                    return LIBRARY_CACHED;
                }
                clear_index(&pending);
                pending_bytes = 0;
            }
        }
        /* A missing root is not evidence that the library was emptied. */
        if (!root) return force || collections_ready() ? LIBRARY_DONE : LIBRARY_REFRESHED;
    }
    /* Publishing a cached list clears pending. The directory handles
     * and the active root belong to the walk and survive that handoff. */
    pending.root = walk.root;
    /* Each read consumes one name or closes an exhausted directory.
     * Retain the parent cursor while a child is on top of the stack. */
    for (int i = 0; walk.depth && i < 64; ++i) {
        /* All handles remain available when the listener needs the worker. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed)) return LIBRARY_SCAN;
        int top = walk.depth - 1;
        SceIoDirent item = {0}; /* The driver must see a fresh private pointer. */
        int read = sceIoDread(walk.level[top].dir, &item);
        /* Zero means end. A negative result makes the entire walk incomplete. */
        if (read <= 0) {
            /* Keep a working snapshot if a directory failed halfway through. */
            if (read < 0) walk.failed = 1;
            sceIoDclose(walk.level[top].dir);
            /* A child contributed a slash. Remove just its name on the way up. */
            if (--walk.depth) *strrchr(walk.folder, '/') = 0;
            continue;
        }
        item.d_name[sizeof(item.d_name) - 1] = 0;
        /* Skip hidden entries including the two links back up the tree. */
        if (item.d_name[0] == '.') continue;
        /* Drivers differ on where they mark a directory. */
        if (FIO_S_ISDIR(item.d_stat.st_mode) || FIO_SO_ISDIR(item.d_stat.st_attr)) {
            size_t end = strlen(walk.folder);
            /* A path that cannot fit is an incomplete scan, never a deletion. */
            if (end + strlen(item.d_name) + 2 > sizeof(walk.folder)) {
                walk.failed = 1;
                continue;
            }
            walk.folder[end] = '/';
            strcpy(walk.folder + end + 1, item.d_name);
            int dir = sceIoDopen(walk.folder);
            /* A missing child must not erase its previously indexed albums. */
            if (dir < 0) {
                walk.failed = 1;
                walk.folder[end] = 0;
                continue;
            }
            walk.level[walk.depth].dir = dir;
            walk.level[walk.depth++].checked = 0;
        } else if (!walk.level[top].checked && audio_format(item.d_name) != AUDIO_UNKNOWN) {
            /* Only the first playable name identifies this folder as an album. */
            walk.level[top].checked = 1;
            collections_add(walk.folder, NULL);
        } else {
            /* Look for M3U and M3U8 files even after the first song. */
            collections_add(walk.folder, item.d_name);
        }
    }
    /* A remaining parent means the next worker turn must continue the walk. */
    if (walk.depth) return LIBRARY_SCAN;
    pending.truncated |= walk.failed;
    /* On first launch a partial list is useful, but never save it. With
     * a previous list, keep every old row until a complete scan succeeds. */
    if (pending.truncated && (force || collections_ready())) {
        collections_discard();
        return LIBRARY_DONE;
    }
    sort_index();
    /* A count alone misses renames. Compare the two sorted sections
     * before deciding whether the Memory Stick needs another write. */
    if (collections_ready() && pending.root == collections.root &&
        pending.count == collections.count && pending.mixes == collections.mixes) {
        /* Stop at the first different path. Only a complete match is a hit. */
        for (int i = 0; i < collections.count; ++i) {
            int slot = i < collections.mixes ? COLLECTION_LIMIT - collections.mixes + i : i - collections.mixes;
            /* Keep pending intact for the main-thread swap. */
            if (strcmp(pending.paths[slot], collections.paths[slot])) return LIBRARY_REFRESHED;
        }
        collections_discard();
        /* A manual rebuild must repair even a missing index with unchanged
         * names. A normal launch only rewrites a recovered backup here. */
        return force || recovered ? LIBRARY_SAVE : LIBRARY_DONE;
    }
    /* The caller will remap the highlight before the first cover job. */
    return LIBRARY_REFRESHED;
}
```

</details>

### [`file_worker_publish`](../src/files/file_worker.c#L854)

A cached answer schedules the folder walk. A changed answer schedules one save. While a read is active only the worker knows which answer it is preparing, so main waits for another turn.

<details>
<summary>Read the full function</summary>

```c
int file_worker_publish(int *row) {
    /* Before DONE the file thread can still be changing library. Test
     * active first so main never reads the worker's half of a job. */
    if (active != FILE_IDLE || (library != LIBRARY_CACHED && library != LIBRARY_REFRESHED)) return 0;
    int next = collections_publish(*row);
    library = library == LIBRARY_CACHED ? LIBRARY_SCAN : LIBRARY_SAVE;
    /* A missing item sends Playlist back to the first ordinary entry.
     * Preserve -1 when the listener was looking at the independent queue. */
    *row = next == -2 ? 0 : next;
    return next == -2 ? 2 : 1;
}
```

</details>

### [`file_worker_indexing`](../src/files/file_worker.c#L873)

Main records the current activity when it accepts a reply. The renderer can query that copy even if the worker has already begun its next read.

<details>
<summary>Read the full function</summary>

```c
int file_worker_indexing(void) {
    /* This copy is independent of library while the worker is writing. */
    return indexing;
}
```

</details>

### [`file_browser_refresh`](../src/screens/file_browser_screen.c#L386)

If a menu is about to delete Mix A, its path must remain valid until confirmation or cancellation. On a later frame the browser can switch lists and refit the scrolling window.

<details>
<summary>Read the full function</summary>

```c
int file_browser_refresh(void) {
    /* A confirmation dialog can still refer to an old filename.
     * Defer the swap until the menu has released every borrowed name. */
    if (playlist_menu_active()) return 0;
    int change = file_worker_publish(&collection_row);
    /* Most frames have no new library and need no scrolling calculations. */
    if (!change) return 0;
    /* A removed item no longer has a safe parent row. Do not free its
     * songs here since the audio queue may still be using that list. */
    if (change == 2) {
        inside = 0;
        songs = (ListCursor){0};
    }
    collection_first = 0;
    /* Preserve -1 for the current queue or the initial top position.
     * Only an ordinary row may need to scroll past a new heading. */
    if (collection_row >= 0) update_collections(0);
    return 1;
}
```

</details>

### [`checkLibrary`](../tests/ppsspp-navigation.mjs#L2308)

The same private card survives six launches. Compare the actual Playlist pixels, exported paths and a deliberately old file timestamp. The overflow case also opens the saved mix and checks the audio channel.

<details>
<summary>Read the full function</summary>

```js
async function checkLibrary() {
    const root = process.argv[2], mode = process.argv[3];
    const cache = root + '/cache/library.dat';
    const original = mode === 'library';
    const repair = mode === 'library-repair';
    await press('rtrigger');
    const expected = original ? '6b29518228448a7b0a2b1e3552494bc53919e265ba001e373f59307f97865b13'
        : repair ? 'a19d2ce1d4299c8114bf1b7656f6f53157b3df30820f5ad74c1168c819b98095'
        : '6bddd6057022bce2e3d074a4725accfc17d68eb0ceb69f317d9a593db0b868fa';
    await capture(mode, expected);
    const index = JSON.parse(execFileSync('python3', ['-B', 'scripts/inspect-library.py', cache]));
    // FAT short names can come back in uppercase even when the host
    // uses lowercase. Require the new stem and extension either way.
    assert.deepEqual(index.playlists.map(name => name.toLowerCase()),
                     ['ms0:/music/' + (original ? 'a.m3u8' : 'b.m3u')]);
    const albums = ['ms0:/MUSIC/Eve'];
    if (!repair) albums.push('ms0:/MUSIC/' + (original ? 'Old' : 'New'));
    assert.deepEqual(index.albums, albums);
    if (mode === 'library-same' || mode === 'library-full') {
        const saved = Number(readFileSync(root + '/stamp', 'utf8'));
        assert.equal(Math.floor(statSync(cache).mtimeMs / 1000), saved);
    }
    if (mode === 'library-backup') assert.ok(!existsSync(root + '/cache/library.bak'));
    if (mode === 'library-full') {
        // A partial replacement would have inserted hundreds of empty mixes.
        // Open the first saved entry and play its song from the cached list.
        await press('cross');
        await capture('cachedSongs', 'e8d5fa3f873f7466a929cdef7ff7c9312f5f00ff6a62be50856fb0216bf6f3bd');
        await press('cross');
        assert.ok(outputs().length > 0);
    }
    console.log('PASS', mode, index.playlists, index.albums);
}
```

</details>
