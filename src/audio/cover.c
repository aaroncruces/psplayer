/**
 * @file cover.c
 * @brief Show the same album picture again without decoding it again.
 *
 * Start with track_info_load() on the file worker. A second Kaizin song
 * can use the square already in RAM. After Under Blue has replaced it,
 * cover_load() can read Kaizin's saved colors from the application folder.
 * Selecting a song never loads codecs/artwork.prx. At startup cover_step()
 * walks the music tree once. It borrows that module for each missing,
 * changed or damaged entry when the PSP has room for it.
 *
 * One worker owns the page below. Main releases its previous reference
 * after drawing finishes, before the worker changes albums. The worker
 * lends a separate scratch page to the reader, then unloads the reader.
 * Only a complete result for the selected album can replace a placeholder.
 * A failed save can still supply that album's current picture. A failed
 * read leaves the screen free to show a placeholder.
 * Album slots stay fixed while new playlist files change the visible rows.
 * Playlist requests visible pictures from RAM. Only the worker opens cache files.
 */
#include "artwork.h"
#include "audio_format.h"
#include "files/collections.h"
#include "mp3_player.h"

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Reject a build that could place visible texels beyond the end of their
 * storage. The graphics chip requires power-of-two dimensions. */
_Static_assert(COVER_SIZE <= COVER_TEXTURE_SIZE, "The crop must fit the GE page.");

/* Keep the requested folder even on a miss. If its cover finishes while
 * we listen, the worker can tell which empty square to fill. Only a
 * valid page may be reused for the next song in that same album. */
static char cover_folder[MUSIC_PATH_SIZE];
static int page_valid;
/* The UI may sample this flag while the worker owns both pages. */
static atomic_uint converting;
/* A row has 256 colors, each two bytes. With 256 rows this takes 128 KiB.
 * Start the array on a 64-byte boundary, the size of one group of bytes
 * the PSP processor keeps together in its fast local memory (the cache). */
static unsigned short pixels[COVER_TEXTURE_SIZE * COVER_TEXTURE_SIZE] __attribute__((aligned(64)));
/* cover_page tells the graphics chip where the whole array lives.
 * cover_region picks the square at its top left. The drawing code
 * separately chooses where that square appears on the LCD.
 *
 *   pixels[]      |<────── 256 stored colors per row ──────>|
 *   row 0         [168 sampled colors       ][64 tile,24 free]
 *   row 1         [168 sampled colors       ][64 tile,24 free]
 *   ...           ...
 *   row 167       [168 sampled colors       ][88 unused     ]
 *
 * Row 1 begins at pixels[256], byte 512. Using pixels[168] there
 * would make the second row start in the blank end of the first. */
static const TexturePage cover_page = {
    pixels, COVER_TEXTURE_SIZE, COVER_TEXTURE_SIZE, COVER_TEXTURE_SIZE, TEXTURE_RGB565
};
static const TextureRegion cover_region = {&cover_page, 0, 0, COVER_SIZE, COVER_SIZE};

/* Eight visible rows share 4 KiB of system RAM. The graphics chip can
 * read this 16 × 128 page directly. Row 8 reuses row 0's slot after it
 * scrolls away. Store index + 1 so zero always means an unused slot. */
enum { TILE_SLOTS = 8, TILE_ROWS = TILE_COLORS / TILE_STRIP };
_Static_assert(COVER_SIZE + TILE_STRIP <= COVER_TEXTURE_SIZE, "Tile overlaps next cover row");
static unsigned short tiles[TILE_SLOTS][TILE_COLORS] __attribute__((aligned(64)));
static const TexturePage tile_page = {
    tiles, TILE_SIDE, TILE_SIDE * TILE_SLOTS, TILE_SIDE, TEXTURE_RGB565
};
static int wanted[TILE_SLOTS], loaded[TILE_SLOTS]; /* Main owns both tables. */
static atomic_uint prepared[COLLECTION_LIMIT]; /* Worker publishes verified covers only. */
static int requested, requested_slot, success; /* One job between FILE_WORK and FILE_DONE. */
static unsigned short reply[TILE_COLORS]; /* Worker never writes to a live texture. */

/* Each name has its own slot so adding cover.jpg invalidates a cached
 * PNG too. A missing or empty file leaves both fields zero. */
typedef struct source_stamp {
    SceOff bytes;           /**< Full file length, including metadata. */
    ScePspDateTime changed; /**< The PSP's last modification date and time. */
} SourceStamp;

/* These are disposable PSP-native files. Zero every byte before filling
 * the fields so even the padding between fields compares consistently.
 *
 *  [ identity | checksum ][ 168 rows × 256 colors × 2 bytes ]
 *  ^ file starts here     ^ read 86,016 bytes directly into pixels
 *  Rows 168 through 255 of the RAM page never need to travel to disk.
 */
typedef struct cover_key {
    char folder[MUSIC_PATH_SIZE];         /**< Full path catches filename collisions. */
    SourceStamp source[ARTWORK_SOURCES];  /**< In JPEG, JPEG alias, PNG order. */
    unsigned int version;                 /**< Change when conversion rules change. */
    unsigned int side, stride;            /**< Visible and stored row widths in colors. */
} CoverKey;

typedef struct cover_header {
    CoverKey key;           /**< Which album and source files produced the rows. */
    unsigned int checksum;  /**< Detect damaged colors before drawing them. */
} CoverHeader;

/* The file worker starts in the application directory. These names are
 * fixed, never taken from an album or from a saved file. Reserve a whole
 * entry for the temporary write even when the directory is full. */
#define ART_DIRECTORY "cache/artwork"
#define ART_PENDING ART_DIRECTORY "/pending.tmp"
#define ART_ROWS (COVER_SIZE * COVER_TEXTURE_SIZE * sizeof(*pixels))
#define ART_BUDGET (64u * 1024 * 1024)
#define ART_CAPACITY (ART_BUDGET / (sizeof(CoverHeader) + ART_ROWS) - 1)
_Static_assert(ART_BUDGET >= 2 * (sizeof(CoverHeader) + ART_ROWS), "Allow a cover and its replacement.");

/* Each item is just the eight-digit filename as a number. The last item
 * was used most recently. Remembering this in RAM avoids writing a date
 * to the card every time a listener revisits an album. */
static unsigned int recent[ART_CAPACITY];
static size_t used;  /* Only [0, used) contains known names. */
static int indexed;  /* Set once a complete directory listing succeeded. */

/**
 * @brief Turn a sequence of bytes into a repeatable 32-bit number.
 *
 * For an album path this gives a short filename. For the saved rows it
 * lets us detect an accidental change to a pixel. Two paths could give
 * the same number, so the header must also match the entire path.
 *
 * @param data Borrowed folder string or RGB565 rows.
 * @param size How many bytes to include, excluding a string's final zero.
 * @return The FNV-1a value, including ordinary unsigned wraparound.
 */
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

/**
 * @brief Look up the tile for a visible row without making the LCD wait.
 *
 * Now Playing can show album 9 beside album 1. Both album numbers
 * would choose slot 1 if divided by eight. Instead use the remainder
 * of the screen line in the whole list. Eight consecutive lines always
 * have eight different remainders, even when some are headings.
 * @param index Fixed album slot, counting from zero without mixes.
 * @param line Absolute Playlist line counting headings from zero.
 * @param[out] region Coordinates into the eight-slot page on success.
 * @return One for an exact match, zero for missing or pending art.
 */
int cover_tile(int index, int line, TextureRegion *region) {
    int slot = line % TILE_SLOTS;
    wanted[slot] = index + 1;
    /* Slot ownership matters even if two covers have the same dimensions. */
    if (loaded[slot] != wanted[slot]) return 0;
    *region = (TextureRegion){&tile_page, 0, slot * TILE_SIDE, TILE_SIDE, TILE_SIDE};
    return 1;
}

/**
 * @brief Pick a requested cover after its normal cache check succeeds.
 *
 * A failed read is remembered as a negative row number. This avoids
 * reopening a missing cache file sixty times a second.
 * @return One for a new worker job, zero when all requests must wait or are done.
 */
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

/**
 * @brief Recover a thumbnail from the start of a verified .art file.
 *
 * Read four rows of 256 colors after the header. In each, skip the
 * visible cover and copy the next 64 colors. A cache eviction or hash
 * collision leaves the row with its ordinary folder drawing.
 */
void cover_read_tile(void) {
    const char *folder = collections.paths[requested - 1];
    char path[sizeof(ART_DIRECTORY "/00000000.art")];
    snprintf(path, sizeof(path), ART_DIRECTORY "/%08x.art", cover_hash(folder, strlen(folder)));
    success = 0; /* A previous album's reply must never count as this one. */
    int file = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* No handle to close when the cache file has disappeared. */
    if (file < 0) return;
    CoverHeader header;
    unsigned short rows[TILE_ROWS][COVER_TEXTURE_SIZE];
    /* Only trust the folder bytes after receiving a complete header. */
    success = sceIoRead(file, &header, sizeof(header)) == sizeof(header) &&
              header.key.version == ARTWORK_VERSION &&
              !strncmp(header.key.folder, folder, sizeof(header.key.folder)) &&
              sceIoRead(file, rows, sizeof(rows)) == sizeof(rows);
    sceIoClose(file);
    /* Each successful pass supplies four more rows of the small picture. */
    for (int i = 0; success && i < TILE_ROWS; ++i)
        memcpy(reply + i * TILE_STRIP, rows[i] + COVER_SIZE, TILE_STRIP * sizeof(*reply));
}

/**
 * @brief Replace one small square after the graphics chip finishes a frame.
 *
 * A quick scroll can replace request 1 with 9 while reading the card.
 * Ignore the obsolete result so the new occupant never shows the old art.
 */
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

/**
 * @brief Count the player's existing covers once before allowing a write.
 *
 * Only eight hexadecimal digits followed by .art belong to this cache.
 * At startup the previous session's files all have equal priority. Each
 * actual visit moves one to the back of the list. A failed listing disables
 * saving for this request because we cannot safely choose a file to evict.
 *
 * @return One when every existing entry fits in the in-memory list.
 */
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

/**
 * @brief Keep this album at the newest end of the eviction list.
 *
 * Visiting A after A, B, C leaves B, C, A. At capacity a new D can
 * replace B. This ordering lasts until exit. We never rewrite a healthy
 * entry just to remember a visit.
 *
 * @param id Number used in the cache filename.
 * @return Zero if a full directory could not make room for this entry.
 */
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

/**
 * @brief Copy a verified saved square straight into the graphics page.
 *
 * If someone replaces cover.png, even a correctly sized old texture may
 * show the wrong album art. Compare all three source stamps before reading
 * any colors. A short read or a damaged row leaves the page unpublished.
 *
 * @param path Application-relative name ending in .art.
 * @param key Current folder and picture details.
 * @param[out] page Display storage for a selection, scratch storage during startup.
 * @return One for a complete match, zero for a placeholder or startup repair.
 */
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

/**
 * @brief Save one finished square without touching the music directory.
 *
 * Fill pending.tmp first. A full card can leave a short write. Closing
 * that file and removing it keeps the old entry usable. Even a failed
 * rename still lets the current song use the completed square.
 *
 * @param path Final application-relative name.
 * @param id Number encoded in that name.
 * @param page Finished scratch rows borrowed until both writes are complete.
 * @param header Current source details. This call fills the checksum.
 */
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

/* A listener can start a fallback song while a cover is converting.
 * Leave room for the shared module (about 2.82 MiB), its 2 MiB heap
 * and a margin for loading and system work. No bytes are allocated here. */
#define ART_RESERVE (6u * 1024 * 1024)

/**
 * @brief Decide whether the PSP can lend enough memory for one picture.
 *
 * The module needs one continuous block for its heap. Budget another
 * MiB for its code and data. Even with 20 MiB free, two separate 10 MiB
 * gaps cannot hold the reader. Query both sizes in bytes before loading.
 *
 * @return One if both the total and the largest gap meet the budget.
 */
static int cover_has_room(void) {
    const unsigned int reader = (ARTWORK_HEAP_KIB + 1024u) * 1024u;
    /* A short total already rules out conversion. Otherwise test the gap. */
    return sceKernelTotalFreeMemSize() >= reader + ART_RESERVE &&
           sceKernelMaxFreeMemSize() >= reader;
}

/**
 * @brief Borrow the image libraries for a single conversion.
 *
 * Only the application folder supplies code. The worker passes paths to
 * the album as data. Like the FLAC reader, this module gives us one
 * function address. Call it on the existing file thread and discard that
 * address before unloading. The player owns the scratch page throughout
 * the call.
 *
 * @param paths Three candidate filenames valid until this function returns.
 * @param[out] page Temporary square owned by the startup walk.
 * @param cancelled Set by main to interrupt a long decode.
 * @return One for a finished square, zero on failure, minus one to wait for RAM.
 */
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

/**
 * @brief Check one album and allow repairs only during the startup walk.
 *
 * For example, replacing cover.png changes its date. A song request then
 * gets an empty square until startup prepares the new rows. A healthy
 * entry takes the same checksum test on both paths. Separate destinations
 * let us check B without changing a single displayed pixel of A.
 *
 * @param folder Borrowed, complete directory name within MUSIC_PATH_SIZE.
 * @param cancelled Main requests an early exit by writing one.
 * @param[out] page Player-owned storage for a 256 × 256 square.
 * @param prepare Only the startup worker passes one and may load the reader.
 * @return One for usable rows, zero for no picture, minus one to retry later.
 */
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

/**
 * @brief Remember which album should be on screen and try its saved rows.
 *
 * After switching from A to B, record B even when B has no cache file.
 * Its picture can then arrive later without changing the title. A second
 * song from a displayed album reuses the same page without another read.
 *
 * @param folder Borrowed directory name already checked by the file worker.
 * @param cancelled Main sets this if another song takes priority.
 * @return The player's borrowed square or NULL for a miss or cancellation.
 */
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

/* The worker keeps only the path down to the current folder. Each child
 * adds at least two bytes ("/a"), so the path limit also bounds depth.
 *
 *     folder = ms0:/MUSIC/Eve/Kaizin
 *     level       [0]     [1]   [2]   depth = 3, next free slot
 *     scratch [0, 256 × 256) colors → cache, or current empty display page
 *
 * One allocation from the existing player heap lasts through the walk.
 * An album with fourteen songs still gets just one conversion attempt. */
static struct cover_scan {
    char folder[MUSIC_PATH_SIZE];
    struct { SceUID dir; int checked; } level[MUSIC_PATH_SIZE / 2];
    int depth;     /* Number of open directories, zero during the demo check. */
    int next;      /* Next sorted album to prepare once discovery finishes. */
    int demo;      /* The optional demo has no row in Playlist. */
    int waiting;   /* Avoid repeating file reads while RAM is scarce. */
    size_t pictures; /* Bound a single pass to the cache's album budget. */
    unsigned short scratch[COVER_TEXTURE_SIZE * COVER_TEXTURE_SIZE];
} *scan;

/**
 * @brief Give back the open directories and temporary colors together.
 *
 * Quitting halfway through Eve/Kaizin closes Kaizin before Eve. At the
 * normal end the last directory has already closed, leaving just the
 * heap block to free. Only the file worker ever touches this pointer.
 */
void cover_scan_close(void) {
    /* An early exit before the first idle turn has nothing to release. */
    if (!scan) return;
    /* Move back one level per close. Zero means no parent remains. */
    while (scan->depth) sceIoDclose(scan->level[--scan->depth].dir);
    free(scan);
    scan = NULL;
}

/**
 * @brief Walk at most 64 names or prepare one album before yielding to Browse.
 *
 * The PSP remembers the next name in each open directory. Descend into
 * Eve, read Kaizin, then close Kaizin and continue with Eve's next name.
 * The first song records its album for the second pass. If a title request interrupts
 * conversion the same folder stays pending, even if it has only one song.
 *
 * @param cancelled Main sets this to let a user request take priority.
 * @param[out] ready Borrowed picture for the current song, otherwise NULL.
 * @return MORE for another turn, WAIT for low RAM, DONE after cleanup.
 */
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

/**
 * @brief Animate the footer indicator only while a reader is preparing art.
 *
 * Eight steps of 125,000 microseconds give one turn each second. The
 * clock may wrap, which can skip one dot without changing the work.
 *
 * @return Zero between conversions, otherwise a position from 1 to 8.
 */
unsigned int cover_spinner(void) {
    /* An idle worker needs no timer query or extra frame. */
    if (!atomic_load_explicit(&converting, memory_order_relaxed)) return 0;
    /* Remainders start at zero. Add one to reserve zero for idle. */
    return 1 + (sceKernelGetSystemTimeLow() / 125000u) % 8;
}
