# Refresh the index, covers and active theme

[Functions](functions/README.md) · [Album art](006-artwork.md) · [Theme layout](theme-design.md) · [Library](library-refresh.md)

## Rebuilding during playback

Choose **Settings → Force rebuild cache → Rebuild**. Cancel starts highlighted.
In Spanish the path is **Ajustes → Forzar reconstrucción de caché → Reconstruir**.
You can switch tabs and keep listening. The footer dots show work in progress.
Return to the same Settings row to see whether the pass finished or some files
could not be rebuilt. Leaving the app ends background work.

Try changing just `themes/classic/backgrounds/menu_normal.png`. Keep the
328 × 24 dimensions. On the next launch an existing menu can appear first.
The new drawing arrives after a background check, without restarting the song.
The other seven native files keep their previous timestamps. Choosing Rebuild
makes the worker replace all eight even when none of the PNGs changed.

## What changes on the card

| Player-owned location | Ordinary launch | Confirmed rebuild |
| --- | --- | --- |
| `cache/library.dat` | Show a valid list while checking names. Save a changed or recovered list. | Save a complete scan even if names match. Keep the old list on a truncated scan. |
| `cache/themes/<active folder>/` | Verify the saved pixels, then compare the source for each sheet. Repair missing, changed or corrupt sheets. | Pack each of seven sheets again and read the fourteen colors from `theme.ini`. |
| `cache/package.key` | [Check fixed files](integrity.md#fixed-installation-files) on first launch or after a change. Independently check PRX bytes before loading. | Read every fixed file and replace the 240-byte table of successful checks. |
| `cache/font.key` | [Check the font](integrity.md#music_font_check) if the saved stamp is absent or stale. | Reread both tables. Keep only the stamp unless a song needs the font. |
| `cache/artwork/` | Check the source size and date plus the stored picture. Decode only misses. | Revisit each indexed album within the [cover budget](006-artwork.md). Prefer folder artwork. Without usable folder art check individual MP3 front covers. |

Force rebuild never deletes the cache tree. It refreshes entries for the current collection.
It leaves unrelated files, settings, playlists and songs alone. A picture replaced with the
same byte count and modification time is a good reason to force the pass. Old entries from
removed albums remain subject to the existing eviction policy. The on-device reader accepts
PNGs from [the active theme](theme-design.md#dark-mode). The PC build converts
BMP icon sources to PNG when assembling the package. Rebuilding Dark Mode
leaves the Classic cache untouched, even though both have a file called
`buttons.rgba4444`.

## Follow a press through the player

```mermaid
flowchart TD
    A[Open Settings] --> B{Confirm Rebuild?}
    B -->|Cancel or Back| C[Return to Settings]
    B -->|Yes| D[Finish current job and close unfinished scans]
    D --> E[Refresh library]
    E --> F[Check one theme sheet]
    F --> G[Main installs completed pixels between frames]
    G -->|More sheets| F
    G -->|Last sheet| H[Check next picture when RAM permits]
    H -->|More pictures| H
    H -->|End| I[Show completion or warning]
```

[Settings](functions/settings.md#settings_screen_update) queues work and returns to
the last row. [The worker](005-file-worker.md#file_worker_poll) still serves song
and folder requests first. [The index scan](library-refresh.md#collections_scan)
runs before graphics because an album number can change. The worker closes old
directory handles before main forgets the miniature slots. Playback can keep using
a valid picture while a [new cover](006-artwork.md#cover_step) is prepared.

The [PC packer](functions/asset-tools.md#prepare) ships the editable inputs and
eight native fallbacks in both packages. [Startup](functions/framebuffer.md#read_atlas)
uses those fallbacks if a cache pair is missing or invalid. Each eight-byte key
stores two 32-bit numbers. One summarizes the source bytes, image placement and
applicable options. The other checks the finished pixels. Reading a compressed
PNG in 2 KiB chunks detects edits even when the date is unchanged. A hit needs
no PNG decoding and writes nothing. A damaged input leaves the previous drawing
visible. A failed install can require repair at the next launch.

The worker borrows `codecs/theme.prx` for one changed sheet at a time. The
module has a 1 MiB private heap and decodes one rectangle at a time. The largest
output sheet occupies 256 KiB of the player's heap. [Main](003-now-playing.md#main)
receives that allocation after conversion. The player reuses the same VRAM regions.
No rendering call opens a file. The palette needs no PNG reader. Theme conversion
finishes before the larger artwork reader runs. Artwork waits when the 12 MiB heap,
800 KiB module allowance and 6 MiB reserve cannot fit. A retry checks once a second.

## Verification


- The clean build and packaging checks passed. Development and standalone
  Classic files and language directories matched. A new standalone installation
  on the physical card remains untested.
- PPSSPP passed all six `--cache` launches, including reading the changed menu
  back from VRAM, checking writes during audio output and preserving the source
  songs and mix. The eight `--settings` launches passed after retrying a debugger
  timeout reading the Spanish screen.
- PSPLink produced eight files identical to the PC output. Cancel and a warm
  launch kept all 22 timestamps. Changing a menu PNG and dating one cover
  differently updated just the menu, its key and that cover. A same-size
  damaged symbols sheet was repaired independently. Blocking the artwork
  temporary file kept all five previous checksums and showed the Spanish warning.
- During USB testing one silent MP3 stalled on Loading before rebuilding.
  Another attempt stopped advancing at 00:05 across a pause and screenshot.
  In a fresh uninterrupted run the timer reached 00:10 while all 22 files
  were replaced. The cause of the earlier stalls remains unconfirmed.
- The listener confirmed that the cache rebuilds on the PSP. They requested
  [resource checks](integrity.md) on startup and manual rebuild.

## Function walkthrough

The file worker handles one job at a time. Start with the request below, then
follow [the page check](#theme_cache_step) into [the PNG reader](#decode_piece).
The source links lead to definitions. Expand a function to read it here.

### [`file_worker_rebuild`](../src/files/file_worker.c#L903)

Confirm twice during a slow pass. The second request sees the busy flag and leaves the first pass alone. If there is no file thread, the status immediately tells Settings that the operation could not finish.

<details>
<summary>Read the full function</summary>

```c
void file_worker_rebuild(void) {
    /* One pending or active pass already covers every album. */
    if (cache_status == CACHE_BUSY) return;
    rebuild_pending = thread >= 0;
    cache_status = rebuild_pending ? CACHE_BUSY : CACHE_INCOMPLETE;
}
```

</details>

### [`file_worker_cache_status`](../src/files/file_worker.c#L917)

The footer reads the last result from main without opening a file. This is why you can change tabs during a pass and see its result when you return.

<details>
<summary>Read the full function</summary>

```c
CacheStatus file_worker_cache_status(void) {
    /* Only main reads or changes this value, even during playback. */
    return cache_status;
}
```

</details>

### [`cover_rebuild`](../src/audio/cover.c#L728)

A new album at the start of the list shifts every other row by one. Clear the small lookup table before using those numbers again. The current cover can stay visible because it has its own memory.

<details>
<summary>Read the full function</summary>

```c
void cover_rebuild(void) {
    memset(loaded, 0, sizeof(loaded));
    /* A new album order makes every old file key unavailable until checked.
     * Each atomic flag guards one key. Reset all, including hidden rows. */
    for (int i = 0; i < COLLECTION_LIMIT; ++i) atomic_store(&prepared[i], 0);
    memset(fallback, 0, sizeof(fallback));
    demo_fallback = 0;
    indexed = 0; /* The next save must count the actual files again. */
    rebuilding = 1;
    incomplete = 0;
}
```

</details>

### [`checksum`](../src/lib/graphics/theme_cache.c#L104)

Change a byte in an icon without changing its length. The running number now includes that new value. The same operation over the final sheet catches damaged cached pixels independently.

<details>
<summary>Read the full function</summary>

```c
static unsigned int checksum(unsigned int hash, const void *data, size_t size) {
    const unsigned char *bytes = data;
    /* Every iteration mixes one byte and advances to the next one. */
    for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash; /* Zero-length input leaves the previous result unchanged. */
}
```

</details>

### [`read_exact`](../src/lib/graphics/theme_cache.c#L122)

A buttons file must supply 16,384 bytes. After that last byte we must find the end of the file. A 16,385th byte would mean that these dimensions cannot describe the complete image.

<details>
<summary>Read the full function</summary>

```c
static int read_exact(const char *path, void *data, size_t bytes) {
    FILE *file = fopen(path, "rb");
    /* First launch has no cache. The caller will use the original file. */
    if (!file) return 0;
    int ok = fread(data, 1, bytes, file) == bytes && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    return ok; /* A partial read never authorizes an upload. */
}
```

</details>

### [`theme_cache_load`](../src/lib/graphics/theme_cache.c#L145)

Read the small key before committing to a large image. When a single stored pixel has changed, ignore the whole cached page and let startup read the packed original into the same buffer. The worker can repair that page later.

<details>
<summary>Read the full function</summary>

```c
int theme_cache_load(const char *path, void *data, size_t bytes) {
    /* Match one of eight known names before constructing either path. */
    for (int i = 0; i < THEME_COUNT; ++i) {
        /* Other sheets have independent keys and may have the same size. */
        if (strcmp(path, pages[i].layout_path)) continue;
        /* Seven prefix bytes, up to 31 for the name, a slash and a
         * fixed filename such as now_playing_a.rgb565 fit in 72 bytes. */
        char installed[72], file[96], key[104];
        snprintf(installed, sizeof(installed), "themes/%s/%s", design, pages[i].file);
        snprintf(file, sizeof(file), "cache/%s", installed);
        snprintf(key, sizeof(key), "%s.key", file);
        ThemeKey saved;
        /* A bad key skips the large read. A short read skips the checksum. */
        if (!read_exact(key, &saved, sizeof(saved)) || !read_exact(file, data, bytes) ||
            checksum(2166136261u, data, bytes) != saved.output) {
            /* Classic already has a disk fallback in read_atlas. Only
             * the alternate design needs a different file here. */
            return strcmp(design, DEFAULT_ACTIVE_THEME) && read_exact(installed, data, bytes);
        }
        loaded[i] = saved.source;
        return 1; /* The worker can now skip decoding on a source match. */
    }
    return 0; /* Unknown artwork belongs to its original loader. */
}
```

</details>

### [`install_file`](../src/lib/graphics/theme_cache.c#L181)

Write a complete temporary file before moving the previous one. If renaming the new file fails, try to restore the original. One page and its key need two such calls. The output checksum detects mismatched pairs after a power loss.

<details>
<summary>Read the full function</summary>

```c
static int install_file(const char *path, const void *data, size_t bytes) {
    /* Keep the temporary file and its backup beside the final sheet.
     * Only the one file worker writes them. A switch to a different
     * theme on restart cannot overwrite this folder's last good copy. */
    char pending[64], backup[64]; /* 31 folder bytes plus the fixed prefix and suffix. */
    snprintf(pending, sizeof(pending), "cache/themes/%s/sheet.tmp", design);
    snprintf(backup, sizeof(backup), "cache/themes/%s/sheet.bak", design);
    FILE *out = fopen(pending, "wb");
    /* A read-only card must never lose a previous complete file. */
    if (!out) return 0;
    int full = fwrite(data, 1, bytes, out) == bytes;
    /* Closing flushes buffered data. Check it even after a short write. */
    if (fclose(out) || !full) {
        sceIoRemove(pending);
        return 0;
    }
    sceIoRemove(backup);
    int saved = cache_rename(path, backup);
    /* An interrupted rename can leave the old copy under the backup name. */
    if (!cache_rename(pending, path)) {
        /* A first installation has no previous page to restore. */
        if (saved) cache_rename(backup, path);
        sceIoRemove(pending);
        return 0;
    }
    /* This backup is obsolete only once the destination exists again. */
    if (saved) sceIoRemove(backup);
    return 1;
}
```

</details>

### [`read_colors`](../src/lib/graphics/theme_cache.c#L221)

Follow a red value of FF0000. The PSP stores red in the low byte, so the native number for this opaque red is 0xff0000ff. An omitted entry inherits its compiled value. A malformed override rejects the new table.

<details>
<summary>Read the full function</summary>

```c
static int read_colors(FILE *ini, unsigned int *colors) {
    static const struct { const char *name; unsigned int value, digits; } defaults[] = {
#define COLOR(name, value, digits) {#name, value, digits},
#include "themes/classic/colors.def"
#undef COLOR
    };
    _Static_assert(sizeof(defaults) / sizeof(*defaults) == COLOR_COUNT, "Match the renderer palette");
    /* Each field starts from its fallback and can be overridden independently. */
    for (int i = 0; i < COLOR_COUNT; ++i) {
        char name[48], text[128]; /* Include the final zero in both strings. */
        strcpy(name, defaults[i].name);
        /* The shared map uses uppercase identifiers. INI keys use lowercase. */
        for (char *p = name; *p; ++p) *p = tolower((unsigned char)*p);
        colors[i] = defaults[i].value;
        rewind(ini);
        /* No key leaves this one default in place. */
        if (!storeReadString(ini, "colors", name, text, sizeof(text))) continue;
        /* Reject signs, spaces and partial pairs before converting hex. */
        unsigned int digits = defaults[i].digits;
        /* A missing alpha byte would make a shadow read as an opaque fill. */
        if (strlen(text) != digits || strspn(text, "0123456789abcdefABCDEF") != digits) return 0;
        unsigned int rgb = strtoul(text, NULL, 16);
        unsigned int alpha = 255; /* Labels remain fully opaque. */
        /* For 020B1670, save 70 as the opacity and leave 020B16 as RGB.
         * On this little-endian CPU the GPU reads the red byte first. */
        if (digits == 8) {
            alpha = rgb & 255;
            rgb >>= 8;
        }
        colors[i] = (alpha << 24) | (rgb >> 16) | (rgb & 0xff00) | ((rgb & 255) << 16);
    }
    return !ferror(ini); /* A read error should never install a partial palette. */
}
```

</details>

### [`describe_sheet`](../src/lib/graphics/theme_cache.c#L425)

Start with the menu. Five rectangles belong to it. Each contributes its position and compressed image bytes. The other sheets have independent numbers. The optional selected state can borrow the normal drawing without recoloring it.

<details>
<summary>Read the full function</summary>

```c
static int describe_sheet(ThemeSheet sheet, ThemePiece *pieces, unsigned int *hash, const char **failed) {
    int count = 0;
    /* Every pass checks one rectangle. Ignore those on other pages. */
    for (size_t i = 0; i < sizeof(layout) / sizeof(*layout); ++i) {
        /* The CPU can skip even constructing names for unrelated graphics. */
        if (layout[i].sheet != sheet) continue;
        ThemePiece *piece = &pieces[count++];
        piece->x = layout[i].x;
        piece->y = layout[i].y;
        piece->width = layout[i].w;
        piece->height = layout[i].h;
        /* Check the end, not just the start, before lending a rectangle. */
        if (piece->x + piece->width > pages[sheet].stride ||
            piece->y + piece->height > pages[sheet].rows) return 0;
        /* Resolve the exact same name checked before opening the library. */
        if (!source_path(i, piece->path)) return 0;
        FILE *file = fopen(piece->path, "rb");
        char *suffix = strstr(piece->path, "_selected.png");
        /* An optional state can reuse its normal drawing. Never recolor it. */
        if (!file && suffix) {
            strcpy(suffix, ".png");
            file = fopen(piece->path, "rb");
        }
        /* An incomplete sheet must never replace a complete one. */
        if (!file) {
            *failed = piece->path;
            return 0; /* Settings can name this specific missing PNG. */
        }
        *hash = checksum(*hash, piece, sizeof(*piece));
        unsigned char block[2048]; /* At most 2 KiB of compressed input on the stack. */
        size_t bytes;
        /* Each read consumes part of this file. Stop at EOF or an error. */
        while ((bytes = fread(block, 1, sizeof(block), file))) *hash = checksum(*hash, block, bytes);
        int ok = !ferror(file);
        fclose(file);
        /* Retain the last working picture if a card read failed. */
        if (!ok) {
            *failed = piece->path;
            return 0; /* A read error is different from an empty valid drawing. */
        }
    }
    return count; /* Only initialized rectangles will reach the PNG reader. */
}
```

</details>

### [`convert_sheet`](../src/lib/graphics/theme_cache.c#L479)

A PSP module is executable code loaded for a short job. Start the PNG module, borrow its function address, finish the sheet and unload it. A failed stop leaves a handle for another cleanup attempt. Calling the old address after unloading would be unsafe.

<details>
<summary>Read the full function</summary>

```c
static int convert_sheet(ThemeJob *job) {
    static SceUID module = -1; /* A negative ID means there is no code to unload. */
    static int running;
    char base[1024], path[1088]; /* Device prefix, then room for the module filename. */
    int status = 0, complete = 0;
    /* A previous failed unload needs cleanup before any further loading. */
    if (module < 0) {
        /* Leave one extra byte for a slash and keep the terminating zero. */
        if (!getcwd(base, sizeof(base) - 1) || !base[0]) return 0;
        /* A device root such as ms0:/ already includes its separator. */
        if (base[strlen(base) - 1] != '/') strcat(base, "/");
        job->base = base;
        snprintf(path, sizeof(path), "%scodecs/theme.prx", base);
        ThemeReader reader = NULL; /* Only a successful module start supplies an address. */
        ThemeReader *slot = &reader;
        psp_status_guard(0, GUARD_ART);
        module = package_load(path, sceKernelLoadModule);
        /* A checksum failure leaves the old sheet usable. Always end the guard. */
        if (module >= 0)
            running = sceKernelStartModule(module, sizeof(slot), &slot, &status, NULL) >= 0 && !status;
        psp_status_guard(0, GUARD_ART_READY);
        /* Calling a missing entry would jump to address zero. */
        if (running && reader) complete = reader(job);
    }
    /* Loading can fail before the PSP assigns a module number. */
    if (module < 0) return 0;
    /* Only a started module owns a C library to shut down. */
    if (running) {
        /* Keep the handle if the reader is still in use. */
        if (sceKernelStopModule(module, 0, NULL, &status, NULL) < 0 || status) return 0;
        running = 0;
    }
    /* Never reuse a function address after unloading its code. */
    if (sceKernelUnloadModule(module) < 0) return 0;
    module = -1;
    return complete;
}
```

</details>

### [`theme_cache_step`](../src/lib/graphics/theme_cache.c#L530)

On an unchanged launch the saved input number matches, so the worker can return with an empty reply. On a forced pass it allocates one sheet and saves its pixels and key. A song request during conversion discards the temporary image and leaves that page due for another turn.

<details>
<summary>Read the full function</summary>

```c
int theme_cache_step(ThemeSheet sheet, int force, const atomic_uint *cancelled,
                     unsigned char **replacement, char problem[96]) {
    problem[0] = 0; /* A successful retry must not repeat an old warning. */
    const char *failed = NULL; /* Names point into pieces only until this function returns. */
    size_t bytes = pages[sheet].stride * pages[sheet].rows * 2;
    /* Build once per sheet, never once per frame. The folder comes
     * from the final choice, including Classic after a failed check. */
    char installed[72], definition[64];
    snprintf(installed, sizeof(installed), "themes/%s/%s", design, pages[sheet].file);
    snprintf(definition, sizeof(definition), "themes/%s/theme.ini", design);
    SceIoStat info = {0};
    /* Even on a cache hit the original sheet should still be available
     * after an interrupted update. A missing fallback need not prevent
     * the worker from rebuilding a usable replacement from the PNGs. */
    if (sceIoGetstat(installed, &info) < 0 || info.st_size != bytes)
        strcpy(problem, installed);
    *replacement = NULL; /* Even a skipped page must not repeat a previous reply. */
    /* A fallback lasts until another selection. Show the file that prevented
     * activation even if the worker finds a healthy Classic cache. */
    if (unavailable[0] && !problem[0]) strcpy(problem, unavailable);
    FILE *ini = fopen(definition, "r");
    /* A definition can disappear after the first verification. */
    if (!ini) {
        strcpy(problem, definition);
        return 0; /* Keep the previous sheet and report the missing file. */
    }
    ThemePiece pieces[sizeof(layout) / sizeof(*layout)] = {0}; /* Includes zeroed filename tails. */
    char edges[64] = "smooth"; /* Only icon sheets depend on this preference. */
    unsigned int colors[COLOR_COUNT]; /* Used only for the tiny palette. */
    int palette = sheet == THEME_COLORS;
    int ok = !palette || read_colors(ini, colors);
    /* The desktop packer treats an absent edge option as smooth. */
    if (sheet <= THEME_FORMATS && !storeReadString(ini, "icons", "edges", edges, sizeof(edges)))
        strcpy(edges, "smooth");
    fclose(ini);
    /* Reject unknown choices instead of silently changing outlines. */
    if (!ok || (strcmp(edges, "sharp") && strcmp(edges, "smooth") && strcmp(edges, "crisp"))) return 0;
    unsigned int hash = checksum(2166136261u, edges, strlen(edges));
    int count = 0;
    /* Colors need neither image paths nor a PNG reader. */
    if (palette) hash = checksum(hash, colors, sizeof(colors));
    else {
        /* Distinguish a missing image from a page that has not changed. */
        count = describe_sheet(sheet, pieces, &hash, &failed);
        /* Keep the current theme on an incomplete source set. */
        if (!count) {
            strcpy(problem, failed ? failed : installed);
            return 0; /* The borrowed path must be copied before pieces expires. */
        }
    }
    /* Reserve zero for a cache miss even in the rare zero-checksum case. */
    if (!hash) hash = 1;
    /* A normal warm launch stops here without writing a single byte. */
    if (!force && loaded[sheet] == hash) return 1;
    unsigned char *out = memalign(64, bytes); /* Align the first row for the graphics chip. */
    /* If memory is scarce, leave the old file available. */
    if (!out) return 0;
    memset(out, 0, bytes); /* Clear all unused rows and columns for deterministic output. */
    ThemeJob job = {NULL, pieces, count, pages[sheet].stride, edges, cancelled, (unsigned short *)out, &failed};
    /* The color file is already in native order. Other sheets need libpng. */
    if (palette) memcpy(out, colors, bytes);
    /* A cancelled conversion has no rows worth saving. */
    else ok = !atomic_load(cancelled) && convert_sheet(&job);
    /* A higher-priority request can interrupt a page but cannot publish half of it. */
    if (!ok || atomic_load(cancelled)) {
        free(out);
        /* An interruption may look like a decode error. Retry quietly. */
        if (atomic_load(cancelled)) return -1;
        /* A bad dimension or wrong image format identifies the PNG. */
        if (failed) strcpy(problem, failed);
        /* Failure before the first image points to the converter itself. */
        else if (!palette) strcpy(problem, "codecs/theme.prx");
        return 0; /* Keep the previous sheet in use. */
    }
    sceIoMkdir("cache", 0777);
    sceIoMkdir("cache/themes", 0777);
    char file[96], key[104]; /* Reuse file for the directory, then the full filename. */
    snprintf(file, sizeof(file), "cache/themes/%s", design);
    sceIoMkdir(file, 0777);
    snprintf(file, sizeof(file), "cache/%s", installed);
    snprintf(key, sizeof(key), "%s.key", file);
    ThemeKey saved = {hash, checksum(2166136261u, out, bytes)};
    /* A failed key write makes the next launch verify or repair this page.
     * Keep the old live sheet unless both files were installed. */
    if (!install_file(file, out, bytes) || !install_file(key, &saved, sizeof(saved))) {
        free(out);
        return 0;
    }
    loaded[sheet] = hash;
    sceKernelDcacheWritebackRange(out, bytes);
    *replacement = out;
    return 1; /* Only main may now upload or release this page. */
}
```

</details>

### [`place_pixels`](../src/modules/graphics/theme.c#L38)

Place a 328-pixel menu row in a sheet 512 pixels wide. The next row must begin 512 colors later. The 184 unused colors stay zero. Icons keep four bits of alpha so rounded edges can blend into the background.

<details>
<summary>Read the full function</summary>

```c
static int place_pixels(const ThemeJob *job, const ThemePiece *piece, const unsigned char *rgba) {
    int sharp = !strcmp(job->edges, "sharp"); /* Half coverage chooses solid or clear. */
    int crisp = !strcmp(job->edges, "crisp"); /* Increase contrast around half coverage. */
    /* Each row starts at the same x. Advance by a whole sheet row,
     * leaving room for neighboring drawings and invisible padding. */
    for (int y = 0; y < piece->height; ++y) {
        /* Give playback priority without publishing part of this picture. */
        if (atomic_load(job->cancelled)) return 0;
        unsigned short *row = job->pixels + (piece->y + y) * job->stride + piece->x;
        /* Each step consumes R,G,B,A and writes one 16-bit color. */
        for (int x = 0; x < piece->width; ++x, rgba += 4) {
            int r = rgba[0], g = rgba[1], b = rgba[2], a = rgba[3];
            /* Only background rows span the full framebuffer stride. */
            if (job->stride == 512) {
                /* RGB565 has no alpha channel to preserve this transparency. */
                if (a != 255) return 0;
                row[x] = (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
            } else {
                /* An icon keeps the top four bits of each channel.
                 * For crisp, 95 becomes 78. The positive numerator
                 * avoids C rounding -33 / 2 toward zero instead of -17. */
                if (sharp) a = a >= 128 ? 255 : 0;
                /* Smooth leaves alpha unchanged. Clamp crisp before packing. */
                else if (crisp) {
                    a = 3 * a / 2 - 64;
                    a = a < 0 ? 0 : a > 255 ? 255 : a;
                }
                row[x] = (r >> 4) | (g & 240) | ((b >> 4) << 8) | ((a >> 4) << 12);
            }
        }
    }
    /* Every source pixel now has a destination in this sheet. */
    return 1;
}
```

</details>

### [`decode_piece`](../src/modules/graphics/theme.c#L83)

The file must agree with the fixed rectangle before the decoder allocates pixels. Even a valid 480-pixel background cannot replace a 20-pixel key. Every attempt releases the temporary image.

<details>
<summary>Read the full function</summary>

```c
static int decode_piece(const ThemeJob *job, const ThemePiece *piece) {
    char path[1280]; /* Room for the device, application folder and image. */
    int n = snprintf(path, sizeof(path), "%s%s", job->base, piece->path);
    /* Never read an unintended shorter path. */
    if (n < 0 || (size_t)n >= sizeof(path)) return 0;
    png_image image = {0}; /* No libpng allocations yet. */
    image.version = PNG_IMAGE_VERSION;
    int ok = 0; /* Even a header error must release the reader below. */
    /* Do not ask the library for pixels until both dimensions match. */
    if (png_image_begin_read_from_file(&image, path) &&
        image.width == piece->width && image.height == piece->height) {
        image.format = PNG_FORMAT_RGBA;
        unsigned char *rgba = malloc(PNG_IMAGE_SIZE(image));
        /* A failed allocation or a truncated PNG must leave no partial row. */
        if (rgba && png_image_finish_read(&image, NULL, rgba, 0, NULL))
            ok = place_pixels(job, piece, rgba);
        free(rgba);
    }
    png_image_free(&image);
    /* The caller can discard the sheet without releasing any libpng memory. */
    return ok;
}
```

</details>

### [`build_sheet`](../src/modules/graphics/theme.c#L115)

All drawings must fit before the page is useful. A failed second image ends the loop, then the module restores the register the player uses to find its own data.

<details>
<summary>Read the full function</summary>

```c
static int build_sheet(const ThemeJob *job) {
    void *previous; /* The player still needs its own data after our call. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int ok = 1;
    /* Each pass adds one rectangle. The first failure ends the loop
     * because an incomplete row of buttons would hide a control. */
    for (int i = 0; ok && i < job->count; ++i) {
        ok = decode_piece(job, &job->pieces[i]);
        /* The path lives in the worker's request. Copy its address before
         * unloading this reader so Settings can identify the bad image. */
        if (!ok) *job->failed = job->pieces[i].path;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return ok; /* The worker owns the only copy that outlives this call. */
}
```

</details>

### [`module_start`](../src/modules/graphics/theme.c#L140)

The worker provides the address of its function pointer. The PSP copies that address into a short message. Writing through both pointers fills the original variable with the entry point the worker will call.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    ThemeReader **slot = argp;
    /* A missing destination would leave the worker without an entry. */
    if (args != sizeof(*slot) || !slot || !*slot) return 1;
    char *argv[] = {"theme.prx", NULL}; /* The C library expects a program name. */
    __libcglue_init(1, argv);
    **slot = build_sheet;
    return 0; /* The worker can now call the reader on its own thread. */
}
```

</details>

### [`module_stop`](../src/modules/graphics/theme.c#L159)

Close the temporary C library after the last PNG is finished. The output was allocated in the player, so the renderer can still read it after this module disappears.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    __libcglue_deinit();
    return 0; /* No code in this reader is needed for rendering. */
}
```

</details>

### [`framebuffer_install_theme`](../src/lib/graphics/framebuffer.c#L538)

Between frames, keep a replacement tab sheet in RAM for the next draw. A new button sheet instead copies into the hidden margin of the first framebuffer. The temporary sheet is then freed. Both paths reuse the original graphics layout.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_install_theme(ThemeSheet sheet, unsigned char *packed) {
	/* Text and overlay colors stay in RAM. Update the public pointer too
	 * so no caption can refer to memory that was just released. */
	if (sheet == THEME_COLORS) {
		free(palette);
		palette = (unsigned int *)packed;
		theme_colors = palette;
	} else if (sheet >= THEME_BROWSE && sheet <= THEME_HEADER) {
		/* Browse uses one sheet. Player uses A for the body, B for
		 * the header. No GPU work is outstanding between frames. */
		BackgroundTab *tab = sheet == THEME_BROWSE ? &tab_BROWSE : &tab_PLAYER;
		int page = sheet == THEME_HEADER;
		free(tab->source[page]);
		tab->source[page] = packed;
		resident = NULL;
	} else {
		/* Use the same permanent VRAM offsets as startup, even if
		 * the original file was missing and that page has no pointer. */
		unsigned char *vram = sceGeEdramGetAddr();
		unsigned char *formats_base = vram + 2 * FRAME_BYTES + (LARGE_ROWS + SMALL_ROWS) * ROW_BYTES;
		/* The menu starts just past the formats sheet. */
		if (sheet == THEME_MENU) {
			upload_page(NULL, &menu_page, formats_base + BADGE_WIDTH * BADGE_ROWS * PIXEL_BYTES, packed);
		} else {
			/* Buttons use margin A, symbols margin B. Formats sit
			 * beyond both tab pages. Upload frees the worker's copy. */
			unsigned char *margin = vram + PSP_SCREEN_WIDTH * PIXEL_BYTES;
			unsigned char *dest = sheet == THEME_FORMATS ? formats_base : margin + sheet * FRAME_BYTES;
			upload_page(NULL, &icon_pages[sheet], dest, packed);
		}
	}
}
```

</details>

### [`checkCache`](../tests/ppsspp-navigation.mjs#L2509)

Give old files a date in 2001 to distinguish a real rewrite even when the bytes are identical. Check the converted menu in graphics memory too. Finally block the artwork write and check the warning while audio output continues.

<details>
<summary>Read the full function</summary>

```js
async function checkCache() {
    const dir = process.argv[2], mode = process.argv[3];
    const library = dir + '/cache/library.dat', art = dir + '/cache/artwork/';
    const cold = mode === 'library-cold', delta = mode === 'library-delta';
    const failure = mode === 'library-failure';
    const stamp = cold ? 0 : Number(readFileSync(dir + '/stamp', 'utf8'));
    // Two valid entries must exist before we inspect their source identities.
    for (let i = 0; i < 100 && (!existsSync(art) ||
        readdirSync(art).filter(name => name.endsWith('.art')).length < 2); ++i) await delay(50);
    const names = readdirSync(art).filter(name => name.endsWith('.art'));
    assert.equal(names.length, 2);
    const files = [library, ...names.map(name => art + name)];
    const native = dir + '/cache/themes/classic/';
    const pages = readdirSync(theme).filter(name => /\.(?:rgba4444|rgb565|rgba8888)$/.test(name));
    const repair = mode === 'library-repair-page';
    const converter = /sceKernelStartModule\(.*YAPMPTheme/g;
    assert.equal(pages.length, 8);
    for (const page of pages) {
        const expected = readFileSync(theme + page);
        // A selected image replaces the normal one for just two launches.
        // Menu rows 76..99 are copied onto rows 52..75, 1024 bytes each.
        if (page === 'menu_a.rgb565' && (delta || repair))
            expected.copy(expected, 52 * 1024, 76 * 1024, 100 * 1024);
        assert.deepEqual(readFileSync(native + page), expected, page);
        // Inspect the actual GPU menu region. The first launch must
        // install the edit live, the second must load it from disk.
        if (page === 'menu_a.rgb565' && (delta || repair)) {
            const visible = await request('memory.read', {address: 0x040dc000, size: expected.length});
            assert.ok(Buffer.from(visible.base64, 'base64').equals(expected), 'Menu in VRAM');
        }
        const changed = cold || (repair && page === 'symbols.rgba4444') ||
                        ((delta || failure) && page === 'menu_a.rgb565');
        assert.equal(Math.floor(statSync(native + page).mtimeMs / 1000) !== stamp, changed, page);
    }
    assert.equal((log().match(converter) ?? []).length, cold ? 7 : delta || repair || failure ? 1 : 0);
    for (const file of files) {
        const bytes = readFileSync(file);
        const album = bytes.toString('utf8', 0, bytes.indexOf(0));
        const rewritten = Math.floor(statSync(file).mtimeMs / 1000) !== stamp;
        assert.equal(rewritten, cold || (delta && album.endsWith('/Old')), file);
    }
    // The second launch reuses the fixed files even with editable PNGs.
    const packageKey = dir + '/cache/package.key';
    assert.equal(Math.floor(statSync(packageKey).mtimeMs / 1000) !== stamp, cold);
    // Check actual module starts. Reading a valid cache never needs a PNG decoder.
    const pattern = /sceKernelStartModule\(.*PSPlayerArt/g;
    assert.equal((log().match(pattern) ?? []).length, cold ? 2 : delta ? 1 : 0);
    if (mode === 'library-rebuild' || failure) {
        // Play the tone from the saved mix. Turn left twice to Settings.
        for (const key of ['rtrigger', 'cross', 'cross', 'ltrigger', 'ltrigger',
                           'down', 'down', 'down', 'down', 'down', 'cross']) await press(key);
        const prior = log().length;
        assert.ok(outputs().length > 0);
        // Confirming the initial Cancel and backing out of Rebuild must both be safe.
        for (const key of ['cross', 'right', 'down', 'left']) await press(key);
        for (const file of files) assert.equal(Math.floor(statSync(file).mtimeMs / 1000), stamp);
        for (const key of ['right', 'down', 'cross']) await press(key);
        for (let i = 0; i < 100 && (log().match(pattern) ?? []).length < 2; ++i) await delay(50);
        await delay(300);
        await capture(failure ? 'cacheFailure' : 'cacheDone', failure
            ? '4cc971b74b9e05363fd57c9afbf9956cc30c92dd53fa135c900d5938ca8b2124'
            : '1e644afabfe2f1bd6ff800d70109ccd8e7503bcecfaf6dfe8df59fe0cc851ad9');
        assert.equal((log().match(pattern) ?? []).length, 2);
        for (const file of files)
            assert.equal(Math.floor(statSync(file).mtimeMs / 1000) !== stamp, !failure || file === library);
        assert.notEqual(Math.floor(statSync(packageKey).mtimeMs / 1000), stamp);
        const during = log().slice(prior);
        assert.equal((during.match(converter) ?? []).length, 7);
        for (const page of pages) {
            assert.notEqual(Math.floor(statSync(native + page).mtimeMs / 1000), stamp);
            assert.deepEqual(readFileSync(native + page), readFileSync(theme + page), page);
        }
        assert.match(during.slice(during.indexOf('YAPMPTheme')), /=sceAudioSRCOutputBlocking/);
        assert.equal(releases(), 0);
    }
    console.log('PASS', mode, 'index, artwork and source checks');
}
```

</details>
