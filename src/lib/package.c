/**
 * @file package.c
 * @brief Catch a damaged copy before a song asks the PSP to run it.
 *
 * A FLAC decoder from another build can still have the right filename
 * and byte count. To distinguish it, make records a number calculated
 * from all the bytes, called a checksum. Those numbers travel inside
 * the player. Rebuilding the cache cannot teach it to accept a bad file.
 *
 * Main checks the sizes of modules and fallback sheets before opening
 * music. The file worker then checks every fixed file's contents, including
 * unused decoders, license notices and emergency Classic textures. It
 * remembers successful checks between launches. If FLAC is unloaded
 * and requested again, the sound thread checks its size and date. It
 * reads the bytes only when the earlier result no longer applies.
 * A replacement with the same size and date can go unnoticed until
 * Force rebuild cache. Only the file worker writes the date table.
 * This catches copying mistakes. It does not authenticate the publisher.
 */
#include "package.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Each generated row names a file relative to the folder holding YAPMP.
 * The PSP and the build tool use 32-bit unsigned checksum arithmetic. */
static const struct {
    const char *path;       /* Permanent text suitable for the Settings footer. */
    unsigned bytes, sum;    /* Exact length and POSIX cksum result. */
} files[] = {
#include "package.inc"
};

/* Count rows from their actual size so adding another decoder grows the
 * worker's date table too. No path or checksum comes from a user INI. */
#define FILE_COUNT (sizeof(files) / sizeof(files[0]))

/* Main reads the card once. After startup only the worker touches saved
 * and dirty. Each record occupies eight bytes in cache/package.key. */
static struct { unsigned date, sum; } saved[FILE_COUNT];
static int dirty; /* Set when a scan must replace the table on disk. */
static const char key[] = "cache/package.key";

/* One 32-bit date per file gives each thread a complete answer in a
 * single atomic read. Zero means "read the bytes". The expected checksum
 * never changes within this executable, so no second shared word is needed. */
static atomic_uint verified[FILE_COUNT];

/* Capture the same installation directory as pcm_init on main. The
 * sound thread may have a different working directory. Leave room
 * for one slash and a terminating zero after a 1023-byte path. */
static char base[1025];

/**
 * @brief Restore verification results before the first local service loads.
 *
 * Main calls once before other threads can ask for a decoder. A newer
 * build might contain a different FLAC module with the same date. Only
 * carry a date into RAM if its old checksum agrees with this build.
 * The caller still has to check the actual file's size and date.
 */
void package_begin(void) {
    /* A root such as ms0:/ already ends in a slash. An unknown base
     * disables reuse for absolute paths without preventing a full check. */
    if (getcwd(base, sizeof(base) - 1) && base[0]) {
        /* Include the separator so "game/" never matches "game2/". */
        if (base[strlen(base) - 1] != '/') strcat(base, "/");
    } else {
        /* A failed call may have left a partial path. */
        base[0] = 0;
    }
    FILE *input = fopen(key, "rb");
    /* A missing, cut-off or oversized table cannot prove which rows fit.
     * Short-circuiting skips all reads when the file did not open. */
    dirty = !input || fread(saved, 1, sizeof(saved), input) != sizeof(saved) ||
            fgetc(input) != EOF || ferror(input);
    /* Release even an unreadable table before the worker can replace it. */
    if (input) fclose(input);
    /* Start cold on a first launch or interrupted save. */
    if (dirty) memset(saved, 0, sizeof(saved));
    /* Visit each installed name once. A different build loses only the
     * affected rows, so an unchanged decoder can still start quickly. */
    for (unsigned row = 0; row < FILE_COUNT; ++row)
        atomic_store(&verified[row], saved[row].sum == files[row].sum ? saved[row].date : 0);
}

/**
 * @brief Include one more byte in the build tool's running checksum.
 *
 * POSIX cksum shifts the incoming bits through a 32-bit number. When a
 * one leaves the top, it mixes in 0x04c11db7 using exclusive OR. The
 * 16 constants below give the result for each possible group of four
 * departing bits. Two lookups do the work of eight single-bit steps.
 *
 * @param sum Result so far, beginning at zero for the first byte.
 * @param byte Next file byte, or a byte of the length after the last read.
 * @return The next running value, before the final inversion.
 */
static unsigned include_byte(unsigned sum, unsigned char byte) {
    static const unsigned group[16] = {
        0, 0x04c11db7, 0x09823b6e, 0x0d4326d9,
        0x130476dc, 0x17c56b6b, 0x1a864db2, 0x1e475005,
        0x2608edb8, 0x22c9f00f, 0x2f8ad6d6, 0x2b4bcb61,
        0x350c9b64, 0x31cd86d3, 0x3c8ea00a, 0x384fbdbd
    };
    /* Place the byte at the high end. Shifting right by 28 selects
     * just the four leading bits, always a valid index from 0 to 15. */
    sum ^= (unsigned)byte << 24;
    sum = (sum << 4) ^ group[sum >> 28];
    /* The lower half of the incoming byte has now reached the top. */
    return (sum << 4) ^ group[sum >> 28];
}

/**
 * @brief Read a fixed file without reserving as much RAM as the file occupies.
 *
 * A 4,097-byte file uses one full buffer and one byte of the next fill.
 * The checksum continues across that boundary. Close on a short read,
 * an extra byte or a request to let a song through. Cancellation is
 * separate from failure so a busy card never produces a false warning.
 *
 * @param row Index of the expected length and checksum in files.
 * @param path Borrowed path, exactly the one the caller wants to use.
 * @param cancelled Worker flag, or NULL for a synchronous module load.
 * @return One for a match, zero for damage or I/O failure, minus one to retry.
 */
static int matches_file(unsigned row, const char *path, const atomic_uint *cancelled) {
    FILE *file = fopen(path, "rb");
    /* There is no handle to return if the file cannot be opened. */
    if (!file) return 0;
    /* Private stack space, released even when a load fails.
     * file [0..4095] [4096..8191] ... -> block[0..4095] -> sum */
    unsigned char block[4096];
    unsigned sum = 0, left = files[row].bytes;
    /* Consume exactly the promised bytes, stopping on the first short fill. */
    while (left) {
        /* An urgent request restarts this row later with a fresh handle. */
        if (cancelled && atomic_load(cancelled)) {
            fclose(file);
            return -1; /* Keep the cursor on the interrupted file. */
        }
        size_t count = left < sizeof(block) ? left : sizeof(block);
        /* Never checksum leftover bytes from an earlier fill. */
        if (fread(block, 1, count, file) != count) break;
        /* Visit the occupied prefix in order. The last fill can be short. */
        for (size_t i = 0; i < count; ++i) sum = include_byte(sum, block[i]);
        left -= count;
    }
    /* EOF must be real. A read error or appended data fails this check. */
    int exact = !left && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    /* cksum appends the byte count, lowest byte first. For 4097 that
     * adds 1 and then 16. Stop when no higher bytes remain. */
    for (unsigned n = files[row].bytes; n; n >>= 8) sum = include_byte(sum, n);
    /* The PC flips every bit once at the end, even for an empty file. */
    return exact && ~sum == files[row].sum;
}

/**
 * @brief Share one successful file check between a loader and the scan.
 *
 * Suppose the audio thread reaches FLAC before the scan does. It can
 * publish the date immediately. The worker later copies that date to
 * disk. Neither thread waits for the other to finish a read. If both
 * arrive on a cold row at once, each checks the file independently.
 *
 * @param row Index in the build's list, also the slot for the checked date.
 * @param path Borrowed path to this installation's copy of the file.
 * @param force Nonzero makes the worker ignore a recent loader result.
 * @param cancelled Worker cancellation flag or NULL for an urgent load.
 * @return Two for reuse, one for a fresh match, zero for damage, minus one to retry.
 */
static int verify_file(unsigned row, const char *path, int force, const atomic_uint *cancelled) {
    struct stat info; /* Only use the size and date after a successful lookup. */
    /* A partial copy or directory cannot reuse a previous good result. */
    if (stat(path, &info) || !S_ISREG(info.st_mode) || info.st_size != files[row].bytes) {
        atomic_store(&verified[row], 0);
        return 0; /* The caller must keep this file out of the loader. */
    }
    unsigned date = (unsigned)info.st_mtime; /* Seconds on the card, zero if unknown. */
    /* Even a saved date of zero must never make an undated file a hit. */
    if (!force && date && date == atomic_load(&verified[row])) return 2;
    /* Invalidate before reading. A failed or interrupted check cannot
     * leave an earlier date available to another caller. */
    atomic_store(&verified[row], 0);
    int result = matches_file(row, path, cancelled);
    /* Publish only complete matches. With no date this still leaves zero,
     * so the next request will check the bytes again. */
    if (result == 1) atomic_store(&verified[row], date);
    return result; /* Preserve cancellation as a retry, separate from damage. */
}

/**
 * @brief Inspect a batch of fixed files between requests for music.
 *
 * A date from a successful check can save another long read at launch.
 * On a rebuild clear all dates at the start, including those for decoders
 * later in the list. A song may arrive before we reach its decoder. That
 * load must do its own check until a fresh result becomes available.
 *
 * @param cursor Worker-owned row number. Zero also starts a fresh pass.
 * @param force Nonzero to bypass all saved hints.
 * @param cancelled Shared flag checked between reads for a waiting request.
 * @param problem Receives the first failing path this turn or NULL.
 * @return One when all files have had a turn, zero while more work remains.
 */
int package_step(unsigned *cursor, int force, const atomic_uint *cancelled, const char **problem) {
    *problem = NULL;
    /* Explicit rebuilds always refresh the file, even if every date matches. */
    if (!*cursor && force) {
        dirty = 1;
        /* Reset one shared date at a time through the last installed file. */
        for (unsigned i = 0; i < FILE_COUNT; ++i) atomic_store(&verified[i], 0);
    }
    /* Advance over matching dates together. Yield after one full read
     * or failure, or finish when the last row has been visited. */
    while (*cursor < FILE_COUNT) {
        unsigned row = *cursor; /* Stay on this file until a check completes. */
        int ok = verify_file(row, files[row].path, force, cancelled);
        /* An urgent playback request takes priority. Retry this file later. */
        if (ok < 0) return 0;
        unsigned date = ok ? atomic_load(&verified[row]) : 0;
        /* Only the worker edits the disk copy. This includes checks a
         * decoder finished before the worker reached its row. */
        if (saved[row].date != date || saved[row].sum != files[row].sum) {
            dirty = 1;
            saved[row].date = date;
            saved[row].sum = files[row].sum;
        }
        /* Name just this failure. The next turn inspects the next file. */
        if (!ok) *problem = files[row].path;
        ++*cursor;
        /* Only a cheap date match leaves time for another row this turn. */
        if (ok != 2) break;
    }
    /* The last turn alone may replace the saved hints. A short write is
     * harmless because the next launch requires a full table. */
    if (*cursor < FILE_COUNT) return 0;
    /* A read-only card costs another pass at startup, never a failed song. */
    if (dirty) {
        FILE *output = fopen(key, "wb");
        /* Failure to store an optimization does not invalidate the sources. */
        if (output) {
            fwrite(saved, 1, sizeof(saved), output);
            fclose(output);
            dirty = 0; /* A later forced pass starts its own save. */
        }
    }
    return 1; /* The next scheduled job can start converting theme images. */
}

/**
 * @brief Check the exact path that the module loader will receive.
 *
 * The file worker might still be reading another album when a listener
 * requests FLAC. A cached date belongs to one installation. Check the
 * directory too, so a second folder with a matching name and date
 * cannot borrow a successful check from the running player.
 *
 * @param path Borrowed absolute module path supplied by a player subsystem.
 * @param load PSP or custom firmware loader supplied by the same caller.
 * @return The loader's ID or error, or minus one without loading a bad file.
 */
SceUID package_load(const char *path, PspLoad load) {
    /* Sony supplies the ASF reader in firmware. Its contents can vary
     * across consoles. Only this exact request bypasses the local list. */
    if (!strcmp(path, "flash0:/kd/libasfparser.prx")) return load(path, 0, NULL);
    size_t length = strlen(path);
    /* Look for a whole relative path at the end of the device path.
     * host0:/test/codecs/aac.prx -> codecs/aac.prx */
    for (unsigned row = 0; row < FILE_COUNT; ++row) {
        const char *name = files[row].path;
        size_t size = strlen(name);
        /* Exclude notices, textures and names too long to fit this path. */
        if (strncmp(name, "codecs/", 7) || length < size) continue;
        const char *tail = path + length - size;
        /* A separator prevents othercodecs/aac.prx from matching. */
        if ((tail == path || tail[-1] == '/') && !strcmp(tail, name)) {
            /* A relative path refers to the installation. A different
             * absolute prefix cannot borrow this directory's cached date.
             * Keep the original full check for such a path. */
            if (tail != path && (!base[0] || (size_t)(tail - path) != strlen(base) ||
                                 strncmp(path, base, strlen(base)))) {
                /* A different copy must match the same build byte for byte. */
                if (!matches_file(row, path, NULL)) return -1;
            } else if (verify_file(row, path, 0, NULL) <= 0) {
                /* Neither a fresh match nor a reusable date. */
                return -1;
            }
            return load(path, 0, NULL); /* Start and unload stay with the owner. */
        }
    }
    return -1; /* Unknown modules need a new entry in the build list. */
}

/**
 * @brief Check required files even if the listener never uses their decoder.
 *
 * A warm cache may still hold the right pictures after someone removes
 * the originals. Ask the filesystem for the actual type and byte length
 * of each required file. Reading only this information avoids pulling
 * several megabytes into startup. Before running a module the loader
 * checks its date too and reads the contents if no saved result fits.
 *
 * @return The first missing or incorrectly sized path, or NULL on success.
 */
const char *package_required(void) {
    /* Use the same list as the checksum pass. A new PRX in the build
     * automatically becomes a required file on both launch paths. */
    for (unsigned row = 0; row < FILE_COUNT; ++row) {
        const char *path = files[row].path; /* Permanent name in the player. */
        /* License notices still get their ordinary background check. */
        if (!strncmp(path, "licenses/", 9)) continue;
        struct stat info;
        /* A directory named flac.prx cannot substitute for the module.
         * Short circuiting keeps us from reading info if stat failed. */
        if (stat(path, &info) || !S_ISREG(info.st_mode) || info.st_size != files[row].bytes)
            return path; /* Main can print this name without opening the file. */
    }
    return NULL; /* All modules and packed sheets are present at the expected sizes. */
}
