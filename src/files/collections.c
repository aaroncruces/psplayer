/**
 * @file collections.c
 * @brief Build Playlist from the music you already have on the Memory Stick.
 *
 * Suppose MUSIC contains Eve/01.mp3 and Mix.m3u8. A saved index can
 * show both while the worker checks whether anything changed. The worker
 * reads a few names per turn. Main accepts a complete replacement when
 * no menu borrows the old paths. Only then can cover.c use album numbers.
 * Settings can request a fresh copy even when the filenames match.
 * A failed walk still keeps the old list, and a failed write tells the
 * caller to warn the listener.
 * Playlist shows Mix before Eve without creating a file in Eve.
 * Both the library and artwork use cache_rename() to install finished
 * files under the player directory, even when running over USB. Opening or extending Mix reads one line at
 * a time. A single addition writes just the new path at the end.
 * Adding a group or removing one occurrence prepares a sibling file.
 * For example, removing the second A from A,B,A keeps both earlier
 * paths exactly as written and leaves both audio files intact.
 * A saved shuffle moves a playable path with its preceding EXTINF
 * title. Comments, missing songs and the header stay in their slots.
 * A missing song does not prevent the next song from playing.
 * Album names stay put while the worker prepares thumbnails. Main may
 * edit the separate mix entries after publication. Songs use copies
 * of their paths, so deleting a list leaves playback alone.
 * Song paths belong to their queue slot until the worker reuses it.
 * On Save As the file worker writes the full order to a sibling file
 * before renaming it into place. Existing song files stay untouched.
 */
#ifndef _POSIX_C_SOURCE
/* Ask strict C builds for rand_r, which keeps its seed in the caller. */
#define _POSIX_C_SOURCE 200809L
#endif
#include "collections.h"
#include "lib/music_text.h"
#include "state/session.h"
#include "audio/mp3_player.h"
#include "audio/audio_format.h"
#include <pspiofilemgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

CollectionIndex collections; /* Zero counts until the first match. */
static atomic_uint published; /* Main must never see a half-sorted array. */
/* Allow 96 bytes per item on average. Short names leave space for longer
 * ones without reserving a whole 1 KiB path for every possible album. */
enum { PATH_BUDGET = 96 * COLLECTION_LIMIT };
static size_t used; /* Bytes in the visible list, including each final zero. */

/* A cache contains names only. Keep it outside MUSIC and finish a new
 * file before moving the previous one aside on FAT. */
#define INDEX_PATH "cache/library.dat"
#define INDEX_TEMP "cache/library.new"
#define INDEX_BACKUP "cache/library.bak"

/* The worker owns pending until DONE. Main owns collections throughout.
 * Both lists have their own 96 KiB ceiling. Short names use less.
 *
 *   card or cache -> pending -> main swaps names -> collections
 *   path:    ms0:/MUSIC/Eve/Kaizin
 *   level:       [0]   [1]  [2]   depth = 3, first unused slot
 * Each child consumes at least two bytes ("/a"), so half the path
 * length bounds the number of open directories even for tiny names. */
static CollectionIndex pending;
static size_t pending_bytes;
static int recovered; /* A good backup needs a new primary after a successful walk. */
static struct {
    char folder[MUSIC_PATH_SIZE];
    struct { int dir, checked; } level[MUSIC_PATH_SIZE / 2];
    const char *root; /* Permanent name survives publication of the cached list. */
    int depth, failed;
} walk;

/**
 * @brief Compare the visible names of two items in one section.
 *
 * Sorting only the pointers keeps every string at its original address.
 * For two folders called Live the full paths give a stable tie breaker.
 * @param a Address of the left path pointer, borrowed by qsort.
 * @param b Address of the right path pointer, borrowed by qsort.
 * @return Negative if left comes first, positive if right, zero for a match.
 */
static int compare_collection(const void *a, const void *b) {
    const char *left = *(const char *const *)a, *right = *(const char *const *)b;
    const char *l = strrchr(left, '/'), *r = strrchr(right, '/');
    /* A relative MUSIC root may itself contain songs and have no slash. */
    int order = strcasecmp(l ? l + 1 : left, r ? r + 1 : right);
    return order ? order : strcmp(left, right);
}

/**
 * @brief Copy each discovered path before the directory cursor moves.
 *
 * Keep albums at the front and mixes at the far end while gathering names.
 * That way adding a mix never requires moving hundreds of album pointers.
 * @param folder Current directory from the library walk.
 * @param name Candidate playlist name, or NULL to record an album.
 */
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

/**
 * @brief Free just the names belonging to one list.
 *
 * A mix can be at slot 1023 with no albums at all. Visit the occupied
 * ends separately. The gap can hold stale pointers after deletion.
 * @param list Private staging list or the old visible list during a swap.
 */
static void clear_index(CollectionIndex *list) {
    /* Before sorting, albums is still zero. Derive the left range from
     * the two counts maintained even during an interrupted walk. */
    for (int i = 0; i < list->count - list->mixes; ++i) free((void *)list->paths[i]);
    /* The right range ends just before slot COLLECTION_LIMIT. */
    for (int i = COLLECTION_LIMIT - list->mixes; i < COLLECTION_LIMIT; ++i) free((void *)list->paths[i]);
    *list = (CollectionIndex){0};
}

/**
 * @brief Close an interrupted directory walk, keeping the visible rows.
 *
 * Leaving Eve/Kaizin closes Kaizin first, then Eve and then MUSIC.
 * An edit may already have removed a name from the card, so discard
 * the partly collected names too. The next scan starts at the root.
 */
void collections_discard(void) {
    /* Each close gives back one PSP directory handle down to level zero. */
    while (walk.depth) sceIoDclose(walk.level[--walk.depth].dir);
    walk.failed = 0;
    clear_index(&pending);
    pending_bytes = 0;
}

/**
 * @brief Put a whole section in name order before showing any of it.
 *
 * Albums grow from the left and saved lists from the right. Sorting only
 * occupied slots keeps the gap available for new saved playlists.
 * @verbatim
 *   slot    0      1       2 ... 1021    1022    1023
 *         [Jazz] [Pop]   [   free    ] [Walk]  [Work]
 *   item    2      3                      0       1
 * @endverbatim
 */
static void sort_index(void) {
    pending.albums = pending.count - pending.mixes;
    const char **rows = pending.paths;
    qsort(rows, pending.albums, sizeof(*rows), compare_collection);
    qsort(rows + COLLECTION_LIMIT - pending.mixes, pending.mixes, sizeof(*rows), compare_collection);
}

/**
 * @brief Keep the highlight on the same album even when a mix appears above it.
 *
 * A new mix can turn the second album from row 1 into row 2. Look up
 * the old full path before freeing it. If it disappeared, the caller
 * must leave that song list instead of editing whatever replaced it.
 * @param row Previous ordinary row, or -1 for the current queue.
 * @return Remapped row or -2 if a previously selected item vanished.
 */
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

/* Use the same search order as Browse. Only these permanent strings
 * may become roots. A cache cannot supply an arbitrary destination. */
static const char *const roots[] = {MUSIC_ROOT, PSP_MUSIC_ROOT, "MUSIC"};

/**
 * @brief Read one saved list, or check that a write matches the visible names.
 *
 * Names can reach the Delete command. Accept only paths below the selected
 * music root, with a real playlist extension for every editable row. Stop
 * at the first invalid byte count so a cut file never becomes a shorter list.
 *
 * @verbatim
 * Header [0,24) bytes, least significant byte first in every number
 * [0,4) PSPL  [4,8) version 2 and flags 0   [8,12) root number
 * [12,16) mixes   [16,20) albums   [20,24) sum of path bytes plus one per name
 * Then for each mix, then each album: two length bytes | path without NUL
 * @endverbatim
 * @param filename Fixed cache, backup or temporary path owned by YAPMP.
 * @param root Current music directory, or NULL if none can be opened.
 * @param verify One compares to live names without allocating. Zero builds pending.
 * @return One for a complete list. On zero the caller discards partial rows.
 */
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

/**
 * @brief Give both PSPLink and the Memory Stick the same cache destination.
 *
 * PSPLink interprets a relative destination from the source directory.
 * Moving cache/library.new to cache/library.dat would therefore look for
 * cache/cache/library.dat. Start at the application's full directory so
 * the driver sees, for example, host0:/player/cache/library.dat instead.
 * @param source Existing relative cache name, borrowed for this call.
 * @param target New relative cache name, also borrowed from the worker.
 * @return One for success. Zero leaves cleanup to the calling writer.
 */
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

/**
 * @brief Write one complete list beside the app after a real change.
 *
 * Finish and check a temporary file first. FAT may refuse to replace
 * an existing name, so move the last good copy aside before renaming.
 * Open the installed result once more before retiring that backup.
 * The active list stays usable even if the card fills during a write.
 * @return One after verifying the final file, zero for an incomplete list or save.
 */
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

/**
 * @brief Check the music tree a few names at a time before preparing covers.
 *
 * An album is a folder containing at least one supported song. Finding a
 * second song adds no row, but keep walking for nested albums and mixes.
 * Each open handle remembers the next filename. Returning after 64 reads
 * gives a Play or Browse request a turn without restarting at the root.
 *
 * @param cancelled Flag main sets when it needs a turn or is exiting.
 * @param force Save even an identical complete list for a manual rebuild.
 * @return SCAN for more work, a handoff for a complete list, or DONE
 *         when the visible names already match or a refresh failed.
 */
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

/**
 * @brief Check whether main has installed the first usable list.
 *
 * A count of zero alone is ambiguous. Read the handoff flag once per poll
 * so a screen waiting on an empty Memory Stick can still leave Loading.
 * @return One once cached or fresh rows are available, zero before that.
 */
int collections_ready(void) {
    return atomic_load_explicit(&published, memory_order_acquire);
}

/**
 * @brief Translate display order into a slot without moving album art.
 *
 * With two playlists, row zero starts two places before the end of
 * the array. Row two names the first album, which stays in slot zero.
 * The caller has already excluded headings and the Now Playing shortcut.
 * @param row Valid ordinary item number on the main thread.
 * @return Name borrowed until removal or the next publication.
 */
const char *collections_path(int row) {
    int first = COLLECTION_LIMIT - collections.mixes;
    return collections.paths[row < collections.mixes ? first + row : row - collections.mixes];
}

/**
 * @brief Reserve the name of a new M3U8 before the card can change.
 *
 * The menu supplies just the stem, such as Playlist 01. Always use the
 * directory found by the startup walk. Refuse separators even if another
 * caller later bypasses the keyboard. Save enough heap space now so a
 * successful write always has a place in the visible list.
 * @param name Borrowed, nonempty filename without the extension.
 * @return Owned full path, or NULL for an invalid name or a full catalog.
 */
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

/**
 * @brief Reflect one successful card edit in the Playlist rows.
 *
 * Only main changes this end of the array. To insert between A and C,
 * slide A left into the gap and put B in the old slot for A. Deleting
 * B reverses that move. Album addresses, thumbnails and playing songs
 * are independent of these pointers.
 * @param path New allocated path on creation, NULL on deletion.
 * @param row Index of the confirmed mix on deletion, ignored for creation.
 * @return New highlight, or -1 if the last ordinary row disappeared.
 */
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

/**
 * @brief Resolve one playlist line inside the same music tree.
 *
 * From MUSIC/Mixes/Walk.m3u8, ../Eve/B.mp3 first removes Mixes and then
 * adds Eve and B.mp3. Another .. at MUSIC would escape the collection.
 * Reject that whole line before asking the PSP to open anything.
 * @param[out] path Space for MUSIC_PATH_SIZE bytes including the last zero.
 * @param mix Borrowed full playlist path, including its name.
 * @param line Writable song path without the newline.
 * @return One for a local path with a filename, zero for an unsafe or long path.
 */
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

/**
 * @brief Find the next song that would take up a row when a mix opens.
 *
 * Adding a song and reading a mix must agree on what counts. For example,
 * 127 good lines and three missing tracks still leave room for one song.
 * The worker can count rows without building a second queue in memory.
 * @param file Open playlist, advanced past one usable song or to the end.
 * @param mix Full filename for relative paths, NULL for numbered INI rows.
 * @param path Output of MUSIC_PATH_SIZE bytes for mixes, MP3_PATH_SIZE for the INI.
 * @param cancelled Stop flag checked between lines. An edit leaves it clear.
 * @param offset Optional first byte of the matched line and its adjacent EXTINF.
 * @param separator Set if the last line read lacks its closing newline.
 * @return Audio format on success, zero on end, error or cancellation.
 */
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

/**
 * @brief Spell a local song relative to its destination playlist.
 *
 * A playlist in Mixes needs ../ before Eve/B.mp3. Both adding one
 * song and exporting an entire queue follow this rule. Build the whole
 * line first so a path that would be cut short never reaches the card.
 * @param line Worker scratch space of MUSIC_PATH_SIZE + 2 bytes.
 * @param mix Full destination name, including the M3U or M3U8 suffix.
 * @param song Full local path in the scanned music tree.
 * @param separator One to finish an earlier line that lacked a newline.
 * @return Byte count including newlines, or -1 for an invalid path.
 */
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

/**
 * @brief Write one more path in a form the same player can reopen.
 *
 * For MUSIC/Mixes/Walk.m3u and MUSIC/Eve/B.mp3 the line is ../Eve/B.mp3.
 * Each slash after the root in the mix name contributes one parent step.
 * Keep every old byte, including comments, repeated songs and a UTF-8 mark.
 * The worker opens an existing file for update without truncating it.
 *
 * @param mix Full discovered or freshly created playlist path.
 * @param song Full local song path copied by the menu.
 * @return 1 saved, -3 if the next row would be invisible, -1 on failure.
 */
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

/**
 * @brief Preserve the author's order, including intentional repeats.
 *
 * Read one line at a time. A comment, missing file or broken path consumes
 * no queue space. The PSP still has the same limit as Browse, so stop at
 * the first extra playable song and let the screen show a plus sign.
 * @param folder Empty queue slot whose path names a playlist file.
 * @param cancelled Shared request to yield between lines.
 */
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

/**
 * @brief Preserve a saved mix before adding a whole album.
 *
 * Suppose Walk already has 120 playable lines. A group of nine would
 * overflow the 128 rows, even if the ninth song repeats the first.
 * Count with the ordinary reader. Then rewind and copy the original
 * bytes, including any comments and paths the player could not open.
 * For removal, stop counting at the selected occurrence and copy
 * the ranges before and after its line. In both cases the original
 * remains available until the new file is closed.
 * @param request Operation with the existing filename and optional removal row.
 * @param fd Open scratch file owned and closed by collections_export.
 * @return One on success, -3 if full, -1 on read, write or row mismatch.
 */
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

/**
 * @brief Copy an exact byte range into a temporary playlist.
 *
 * A shuffled row can be longer than the row it replaces. Read from
 * the original file at its own offsets and append to a different file.
 * Comments between songs use the same copy without interpreting text.
 * @param input Worker-owned original. Its cursor moves during this call.
 * @param fd Open scratch file. The caller closes both handles.
 * @param start First byte to keep, counted from zero.
 * @param end First excluded byte. Equal offsets copy nothing.
 * @return One for a complete copy, zero on a bad range or an I/O failure.
 */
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

/**
 * @brief Move song lines and their titles while keeping the rest of a mix.
 *
 * Suppose Walk.m3u contains a header, A, a comment and B. Save the
 * byte positions of A and B, then write the header, B, the comment
 * and A. Keep each slot's final newline in the gap after it. This
 * also works when the original last song has no newline. The caller
 * installs the scratch file only after every byte has reached it.
 * @param request Confirmed file name and seed, copied for this worker.
 * @param fd Scratch output owned by collections_export().
 * @return One on success, -5 with fewer than two songs, -3 if too many,
 *         or -1 after a read, seek, write or close failure.
 */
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

/**
 * @brief Save the playing order, including repeats, without changing its source.
 *
 * Write the complete replacement alongside the original file first.
 * Walk.m3u8 stays usable throughout the copy. On replacement keep its
 * old bytes under .bak until the final rename succeeds. A failed rename
 * attempts to restore that backup. Never take over a preexisting scratch
 * file, which could belong to another application or an interrupted save.
 * @param request Stable menu request. Removal supplies a row and no new songs.
 * @return 1 saved, -5 too few songs, -3 full, -2 name in use, -1 on card or path failure.
 */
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
