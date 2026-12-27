/**
 * @file cover.c
 * @brief Show the same album picture again without decoding it again.
 *
 * Start with track_info_load() on the file worker. A second Kaizin song
 * can use the square already in RAM. After Under Blue has replaced it,
 * cover_load() can read Kaizin's saved colors from the application folder.
 * Only a missing, changed or damaged entry needs codecs/artwork.prx.
 *
 * One worker owns the page below. Main releases its previous reference
 * after drawing finishes, before the worker changes albums. The worker
 * lends the page to the reader, unloads that reader and tells the graphics
 * chip where to find the finished colors. A failed save still leaves the
 * picture usable. A failed read leaves the screen free to show a placeholder.
 * No code here writes to the music folder or runs in the drawing loop.
 */
#include "artwork.h"
#include "files/music_folder.h"
#include "mp3_player.h"

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Reject a build that could place visible texels beyond the end of their
 * storage. The graphics chip requires power-of-two dimensions. */
_Static_assert(COVER_SIZE <= COVER_TEXTURE_SIZE, "The crop must fit the GE page.");

/* An empty cover_folder means we have no complete picture to show. The
 * worker checks the folder name fits before calling us. Its last byte
 * must have room for the zero that ends a C string. */
static char cover_folder[MUSIC_PATH_SIZE];
/* A row has 256 colors, each two bytes. With 256 rows this takes 128 KiB.
 * Start the array on a 64-byte boundary, the size of one group of bytes
 * the PSP processor keeps together in its fast local memory (the cache). */
static unsigned short pixels[COVER_TEXTURE_SIZE * COVER_TEXTURE_SIZE] __attribute__((aligned(64)));
/* cover_page tells the graphics chip where the whole array lives.
 * cover_region picks the square at its top left. The drawing code
 * separately chooses where that square appears on the LCD.
 *
 *   pixels[]      |<────── 256 stored colors per row ──────>|
 *   row 0         [168 sampled colors       ][88 unused     ]
 *   row 1         [168 sampled colors       ][88 unused     ]
 *   ...           ...
 *   row 167       [168 sampled colors       ][88 unused     ]
 *
 * Row 1 begins at pixels[256], byte 512. Using pixels[168] there
 * would make the second row start in the blank end of the first. */
static const TexturePage cover_page = {
    pixels, COVER_TEXTURE_SIZE, COVER_TEXTURE_SIZE, COVER_TEXTURE_SIZE, TEXTURE_RGB565
};
static const TextureRegion cover_region = {&cover_page, 0, 0, COVER_SIZE, COVER_SIZE};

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
 * @return One for a complete match, zero to try the original images.
 */
static int read_cover(const char *path, const CoverKey *key) {
    int file = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* The first visit normally has no saved file. */
    if (file < 0) return 0;
    CoverHeader header; /* Read a complete header before examining its fields. */
    /* Each && stops on failure. In particular a truncated read never mixes
     * the tail of the last album with the beginning of this one. */
    int valid = sceIoRead(file, &header, sizeof(header)) == sizeof(header) &&
                !memcmp(&header.key, key, sizeof(*key)) &&
                sceIoRead(file, pixels, ART_ROWS) == ART_ROWS &&
                header.checksum == cover_hash(pixels, ART_ROWS);
    sceIoClose(file);
    /* Only matching, complete rows let the caller skip the decoder. */
    return valid;
}

/**
 * @brief Save one finished square without touching the music directory.
 *
 * Fill pending.tmp first. A full card can leave a short write. Closing
 * that file and removing it keeps the old entry usable. Even a failed
 * rename leaves the finished page in RAM for the listener.
 *
 * @param path Final application-relative name.
 * @param id Number encoded in that name.
 * @param header Current source details. This call fills the checksum.
 */
static void save_cover(const char *path, unsigned int id, CoverHeader *header) {
    /* Existing directories are fine. Opening the temporary file below
     * is the real test of whether the application folder is writable. */
    sceIoMkdir("cache", 0777);
    sceIoMkdir(ART_DIRECTORY, 0777);
    /* Without a complete listing we cannot enforce the storage budget. */
    if (!index_covers()) return;
    int file = sceIoOpen(ART_PENDING, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0666);
    /* A read-only installation can still display the new square. */
    if (file < 0) return;
    header->checksum = cover_hash(pixels, ART_ROWS);
    /* A short header leaves no usable place for the rows. Always close
     * the handle, even if the first write already failed. */
    int full = sceIoWrite(file, header, sizeof(*header)) == sizeof(*header) &&
               sceIoWrite(file, pixels, ART_ROWS) == ART_ROWS;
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

/**
 * @brief Borrow the image libraries for a single conversion.
 *
 * Only the application folder supplies code. The worker passes paths to
 * the album as data. Like the FLAC reader, this module gives us one
 * function address. Call it on the existing file thread and discard that
 * address before unloading. The player owns pixels throughout the call.
 *
 * @param paths Three candidate filenames valid until this function returns.
 * @param cancelled Set by main to interrupt a long decode.
 * @return One for a complete square, zero if loading or conversion failed.
 */
static int make_cover(const char *const *paths, const atomic_uint *cancelled) {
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
        module = sceKernelLoadModule(path, 0, NULL);
        /* The song remains playable even if the reader is missing. */
        if (module < 0) return 0;
        ArtworkLink link = { ARTWORK_VERSION, &entry };
        int result = sceKernelStartModule(module, sizeof(link), &link, &status, NULL);
        started = result >= 0 && status == 0;
        /* The module can decline a mismatched version. In every case
         * follow the cleanup path below, including a broken JPEG. */
        if (started && entry) complete = entry(paths, cancelled, pixels);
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
 * @brief Find a finished picture in RAM, on disk or in the album itself.
 *
 * Play A, B, A. Before B can overwrite A, erase A's name. If the read
 * fails halfway, neither name can claim the mixed rows. Returning to A
 * checks the saved source sizes and dates and reads its colors directly.
 * Only when those checks fail does the worker need the image libraries.
 *
 * @param folder Nonempty directory name shorter than MUSIC_PATH_SIZE.
 * @param cancelled Main sets this to one when it no longer needs the answer.
 * @return The player's borrowed square, or NULL for cancellation or missing art.
 */
const TextureRegion *cover_load(const char *folder, const atomic_uint *cancelled) {
    /* The worker must leave a superseded request unpublished. */
    if (atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;
    /* A second song in the current album needs no filesystem access here. */
    if (!strcmp(folder, cover_folder)) return &cover_region;
    cover_folder[0] = 0;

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
        if (!getcwd(base, sizeof(base) - 1) || !base[0]) return NULL;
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
    /* Leave the old RAM key empty when no image remains in this album. */
    if (!found || atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;
    unsigned int id = cover_hash(folder, strlen(folder));
    char path[sizeof(ART_DIRECTORY "/00000000.art")];
    snprintf(path, sizeof(path), ART_DIRECTORY "/%08x.art", id);
    /* A hit comes with the correct stride. Only update the order in RAM. */
    if (read_cover(path, &header.key)) {
        /* A failed listing must never hide an otherwise good picture. */
        if (index_covers()) remember_cover(id);
    } else {
        /* A failed decode may leave partial rows. Neither save nor show them. */
        if (!make_cover(paths, cancelled) ||
            atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;
        save_cover(path, id, &header);
    }
    /* Main might have changed songs during a slow Memory Stick operation. */
    if (atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;
    /* The graphics chip reads RAM directly. Flush the 168 complete rows
     * including their padding, then label the page for the next track. */
    sceKernelDcacheWritebackRange(pixels, ART_ROWS);
    strcpy(cover_folder, folder);
    /* The region describes a crop. Returning its address copies no colors. */
    return &cover_region;
}
