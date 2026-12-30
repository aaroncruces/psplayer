/**
 * @file cover.c
 * @brief Show the same album picture again without decoding it again.
 *
 * Start with track_info_load() on the file worker. A second Kaizin song
 * can use the square already in RAM. After Under Blue has replaced it,
 * cover_load() can read Kaizin's saved colors from the application folder.
 * Selecting a song never loads codecs/artwork.prx. At startup cover_step()
 * uses the refreshed album list. It borrows that module for each missing,
 * changed or damaged entry when the PSP has room for it.
 *
 * Force rebuild repeats that walk even for healthy pictures. A listener
 * can keep playing while we write. Hold any replacement for the current
 * song until main receives DONE, so the GPU never sees a half-drawn cover.
 *
 * Protect the brief module startup independently of a song opening.
 * Decoding the JPEG does not keep extending the POWER timer.
 * If no folder picture works, try each MP3's own front cover. The
 * worker reads replacement rows separately so the previous title and
 * picture stay together until main accepts both between frames. The worker
 * lends a separate scratch page to the reader, then unloads the reader.
 * Only a complete result for the selected album can replace a placeholder.
 * A failed save can still supply that album's current picture. A failed
 * read leaves the screen free to show a placeholder.
 * Album slots stay fixed while new playlist files change the visible rows.
 * Playlist requests visible pictures from RAM. Only the worker opens cache files.
 */
#include "lib/package.h"
#include "artwork.h"
#include "audio_format.h"
#include "lib/psp_status.h"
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
 * shared page may be reused for a different song in that same album. */
static char cover_folder[MUSIC_PATH_SIZE];
static char cover_song[MP3_PATH_SIZE]; /* Empty for non-MP3 tracks. */
static int page_valid; /* Both the cache check and the complete read succeeded. */
static int shared;     /* Only a folder picture can follow us to another song. */
/* On a cache hit the worker lends main 168 rows until the next handoff.
 * [previous picture in pixels] -> main accepts -> [incoming replaces pixels]
 * A miss needs no second display buffer. The background walk has its own. */
static unsigned short *incoming;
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
/* Nonzero means a verified thumbnail is available. A folder with only
 * song pictures uses the first one found for its Playlist row. */
static atomic_uint prepared[COLLECTION_LIMIT];
static unsigned int tile_key[COLLECTION_LIMIT]; /* Cache filenames owned by the worker. */
static unsigned char fallback[COLLECTION_LIMIT]; /* A folder image failed actual conversion. */
/* Only the file thread changes these during a walk. A cancelled song
 * request can yield a turn without forgetting an earlier write error. */
static int rebuilding, incomplete;
static int demo_fallback; /* The optional demo has no slot in the album list. */
enum { SONG_ART_VERSION = 3, CHECK_FOLDER = 2 }; /* On disk vs. a pending folder check. */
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
/* Keep the previous complete picture until the new name is in place. */
#define ART_PREVIOUS ART_DIRECTORY "/previous.tmp"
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
 * @brief Check the saved square before showing it or using it as a thumbnail.
 *
 * If someone replaces cover.png, even a correctly sized old texture may
 * show the wrong album art. Compare all three source stamps before reading
 * any colors. A short read or a damaged row leaves the page unpublished.
 *
 * @param path Application-relative name ending in .art.
 * @param key Current folder and picture details, or MP3 name and stamp.
 * @param[out] page Startup scratch storage. Pass NULL to stage a selection for main.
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
 * @return One after installation, zero if a later refresh should try again.
 */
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

/* A listener can start a fallback song while a cover is converting.
 * Leave room for the shared module (about 2.82 MiB), its 2 MiB heap
 * and a margin for loading and system work. No bytes are allocated here. */
#define ART_RESERVE (6u * 1024 * 1024)

/**
 * @brief Decide whether the PSP can lend enough memory for one picture.
 *
 * The reader needs one continuous block for its heap. PPSSPP measured
 * 710.25 KiB more for the loaded module. Allow 800 KiB for that part
 * so a playing MP3 with 18.80 MiB free can still prepare its cover.
 * Two 10 MiB gaps would fail even with enough total memory. After loading,
 * make_cover checks again that the 6 MiB audio margin is really there.
 *
 * @return One if both the total and the largest gap meet the budget.
 */
static int cover_has_room(void) {
    /* Convert both KiB counts to bytes for the kernel memory queries. */
    const unsigned int reader = (ARTWORK_HEAP_KIB + 800u) * 1024u;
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
 * @param slice MP3 picture range, or NULL for ordinary files.
 * @param paths Three candidate filenames valid until this function returns.
 * @param[out] page Temporary square owned by the startup walk.
 * @param cancelled Set by main to interrupt a long decode.
 * @return One for a finished square, zero on failure, minus one to wait for RAM.
 */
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

/**
 * @brief Check one album and allow repairs only during a background walk.
 *
 * For example, replacing cover.png changes its date. A song request then
 * gets an empty square until startup prepares the new rows. A healthy
 * entry takes the same checksum test on both paths. Separate destinations
 * let us check B without changing a single displayed pixel of A.
 *
 * @param folder Full folder or MP3 path. Both must fit the cache header.
 * @param embedded One to use the song itself as the single image source.
 * @param cancelled Main requests an early exit by writing one.
 * @param[out] page Startup scratch page, or NULL to stage cached rows for main.
 * @param prepare One during discovery or rebuild. Zero for playback, even during a rebuild.
 * @return One for a hit, zero for no picture, minus one to wait for RAM.
 *         CHECK_FOLDER means a folder image exists but has no valid cache yet.
 */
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

/**
 * @brief Keep the album picture, or look up this exact song's saved image.
 *
 * With cover.jpg in Piano, tracks A and B share the same pixels. Without
 * it, changing from A to B must check B's own cache file. If a new folder
 * image is waiting to be checked, give it priority over either song.
 *
 * @param folder Directory borrowed from the track request.
 * @param song Full MP3 path, or NULL for other formats.
 * @param cancelled Main requests a newer song by setting this flag.
 * @return The display region for main to publish, or NULL for the placeholder.
 */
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

/**
 * @brief Publish the new colors between frames after the worker has stopped writing.
 *
 * The album may have two different pictures. While the worker was
 * checking B, the graphics chip could still read A. Only main can say
 * that A's last frame has finished and B's title is ready to replace it.
 *
 * @param accept Zero if another selection cancelled the read or the player is exiting.
 */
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

/* The verified library provides album names. During MP3 fallback we
 * need only one directory handle and one temporary image at a time.
 *
 *   [0, 256 x 256) colors -> cache, or the waiting playback page
 * The worker borrows one album folder at a time for this pass. */
static struct cover_scan {
    char folder[MUSIC_PATH_SIZE];
    SceUID directory; /* Open only while checking songs in one uncovered folder. */
    char song[MP3_PATH_SIZE]; /* Keep this exact candidate across cancellation or a RAM wait. */
    int next;      /* Next sorted album to prepare once discovery finishes. */
    int demo;      /* The optional demo has no row in Playlist. */
    int waiting;   /* Avoid repeating file reads while RAM is scarce. */
    size_t pictures; /* Bound a single pass to the cache's album budget. */
    unsigned short scratch[COVER_TEXTURE_SIZE * COVER_TEXTURE_SIZE];
} *scan;

/**
 * @brief Give back the temporary picture after the last album or on exit.
 *
 * A fallback pass can own one open album between turns. Close it on
 * exit or before sleep as well as on reaching the cache budget.
 * Calling free with NULL also handles exiting before artwork starts.
 */
void cover_scan_close(void) {
    /* The worker might be partway through an album at the budget limit. */
    if (scan && scan->directory >= 0) sceIoDclose(scan->directory);
    free(scan);
    scan = NULL;
}

/**
 * @brief Forget album numbers before a new library can reorder the pictures.
 *
 * Suppose the first album changes from Eve to Adele. A positive slot 1
 * would display Eve on Adele's row. Main forgets those eight assignments
 * between worker jobs. Keep the requested rows so a visible Playlist
 * can collect fresh tiles, and leave the playing picture intact.
 */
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

/**
 * @brief Find the next MP3 in the current album without walking subfolders.
 *
 * The directory handle remembers the last row between worker turns.
 * For a folder holding a photo, two songs and another album we inspect
 * just the two songs. Keep their real names, including upper-case .MP3.
 *
 * @param cancelled Stop before the next directory read when the user navigates.
 * @return One for a pending song, zero at the end or on cancellation.
 */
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

/**
 * @brief Prepare a shared album picture first, then individual MP3s only on a miss.
 *
 * A working cover.jpg lets the worker skip every attached picture in
 * Kaizin. Otherwise inspect one MP3 per turn and let Browse interrupt
 * between songs. The first usable song supplies the album miniature.
 * Only the exact playing MP3 may replace a waiting Now Playing image.
 *
 * @param cancelled Main sets this to let a user request take priority.
 * @param[out] ready Borrowed picture for the current song, otherwise NULL.
 * @return MORE for another turn, WAIT for low RAM, DONE after cleanup
 *         or PARTIAL if a manual pass had to skip a picture.
 */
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
