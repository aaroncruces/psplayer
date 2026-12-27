/**
 * @file session.c
 * @brief Return to the last song even if its position in the album changed.
 *
 * Suppose you play B.mp3, move the highlight to C.mp3 and quit. Main
 * remembers B when sound starts and adds the active tab on exit. Next
 * launch we check the saved path, ask the file worker for that album
 * and look for B by name. Adding A.mp3 moves B down one row. Removing
 * B sends the listener back to Browse without choosing a substitute.
 *
 * Main alone owns the bookmark. Each open file is closed in the same
 * call. Only the normal exit path writes, always beside the settings,
 * so scrolling, a timer tick and even a song change cost no card writes.
 */
#include "session.h"
#include "app_state.h"
#include "audio/folder_queue.h"
#include "files/file_worker.h"
#include "screens/file_browser_screen.h"
#include <stdio.h>
#include <string.h>

/* Relative to the running game, also when PSPLink serves it from the PC. */
#define BOOKMARK "store/session.bin"

/* The time immediately precedes the path, with a final zero so a short
 * write cannot silently turn a long name into a different valid one.
 *
 *    0   1   2   3   4..7      8                           8 + strlen(path)
 *   [P] [S] [1] [P] [seconds] [ms0:/MUSIC/Piano/B.mp3 ...] [0]   end excluded after 0
 *    version     P for player or B for Browse
 *
 * Keep this byte array on main for the whole run. Only write its used
 * prefix. The final extra byte lets us detect an overlong file on read. */
static char record[8 + MP3_PATH_SIZE + 1];
static char *const song = record + 8;
/* A successful scan still needs a matching MP3 before it is safe to save. */
static int remembered;
/* The PSP and the emulator both store four bytes per unsigned integer. */
_Static_assert(sizeof(unsigned int) == 4, "Bookmark seconds occupy four bytes");

/**
 * @brief Read one complete bookmark and queue a fresh album listing.
 *
 * A saved name is input from a file. Check the exact root and each path
 * boundary before asking the worker to open anything. For example,
 * ms0:/MUSIC2 and ms0:/MUSIC/../PSP must both fail.
 *
 * @return 1 for an outstanding folder request, 0 to start in Browse.
 */
int session_scan(void) {
    /* The first launch normally has no file. No template is needed. */
    FILE *file = fopen(BOOKMARK, "rb");
    /* No file means there is nothing to restore or close. */
    if (!file) return 0;
    /* Reading one byte more than we can use catches oversized records
     * without seeking. Close before inspecting any of the bytes. */
    size_t bytes = fread(record, 1, sizeof(record), file);
    int failed = ferror(file);
    fclose(file);
    /* The shortest possible record needs a header, a name and a zero.
     * Reject extra bytes after any earlier zero as well as missing ends. */
    if (failed || bytes < 10 || bytes == sizeof(record) ||
        memcmp(record, "PS1", 3) || (record[3] != 'P' && record[3] != 'B') ||
        memchr(song, 0, bytes - 8) != record + bytes - 1) return 0;

    /* sizeof counts the root's final zero. That extra byte compares
     * the slash in the longer string too, keeping MUSIC2 out. */
    if (strncmp(song, MUSIC_ROOT "/", sizeof(MUSIC_ROOT)) &&
        strncmp(song, PSP_MUSIC_ROOT "/", sizeof(PSP_MUSIC_ROOT)) &&
        strncmp(song, "MUSIC/", sizeof("MUSIC"))) return 0;
    /* All three roots contain a slash. The scanner skips hidden names,
     * so rejecting a dot immediately after any slash also blocks '..'.
     * Only the already checked device prefix may contain a colon. */
    if (strstr(song, "/.") || strstr(song, "//") || strchr(song, '\\') ||
        strchr(strchr(song, '/'), ':')) return 0;
    char *slash = strrchr(song, '/');
    /* An empty or oversized final name cannot match any browser row. */
    if (!slash[1] || strlen(slash + 1) >= TRACK_NAME_SIZE) return 0;
    /* Temporarily end the path at the last slash. The file worker copies
     * the directory, so we can immediately put the full path back. */
    *slash = 0;
    int queued = file_worker_scan(folder_queue_scan_target(), song);
    *slash = '/';
    /* A rejected path leaves no work to wait for. */
    return queued;
}

/**
 * @brief Turn the saved filename into today's row and song number.
 *
 * The scanner may have fallen back to another MUSIC directory. Even
 * identically named tracks there belong to a different album. Compare
 * the folder first, then search only the MP3 part of its sorted rows.
 *
 * @param album Completed scan from the worker, kept alive by the queue.
 * @return 1 while loading details, 0 if the song could not be recovered.
 */
int session_restore(const MusicFolder *album) {
    /* session_scan checked the slash. Compare exactly the bytes before
     * it so a directory named Piano cannot match PianoLive. */
    const char *slash = strrchr(song, '/');
    size_t length = slash - song;
    /* Reject a failed scan or a fallback to another root. */
    if (album->notice || strlen(album->path) != length ||
        memcmp(album->path, song, length)) return 0;
    /* Start after all directories. Advance one row per mismatch until
     * we reach the first exact name or run out of songs. */
    for (int row = album->directories; row < album->count; ++row) {
        /* Skip other songs even when they occupy the old row. */
        if (strcmp(album->entries[row].name, slash + 1)) continue;
        /* Ask for metadata first. A failed request must leave the queue
         * empty. A completed scan always supplies a queue-owned list. */
        if (!file_worker_track(song) || !folder_queue_select(album, row)) return 0;
        file_browser_accept(album, row);
        app_state.active_screen = record[3] == 'P' ? AUDIO_PLAYER : FILE_BROWSER;
        /* The PSP stores the low byte first. Copy into an unsigned
         * integer rather than treating a byte pointer as an integer
         * pointer. Ignore times beyond a day to keep sample counts safe
         * for normal music and avoid a long scan of a corrupt bookmark. */
        unsigned int seconds;
        memcpy(&seconds, record + 4, sizeof(seconds));
        app_state.resume_seconds = seconds < 86400 ? seconds : 0;
        remembered = 1;
        /* Main waits for the labels so the filename never flashes first. */
        return 1;
    }
    /* Removed or renamed song. Let main open the root instead. */
    return 0;
}

/**
 * @brief Copy a confirmed selection while its album is still pinned.
 *
 * A failed opening never reaches this call. Keep the previous good name
 * until a new song actually plays. The one-song development demo has
 * its own startup path and should leave real listening history alone.
 */
void session_remember(void) {
    /* The queue constructs the full original name even if the listener
     * has navigated elsewhere. Ignore an empty queue or the test demo. */
    folder_queue_path(song);
    remembered = song[0] && strcmp(song, "demo/track.mp3");
}

/**
 * @brief Save the tab the listener left on together with the last song.
 *
 * Only the normal exit path calls this function. One short record is
 * enough to reconstruct the queue without storing any raw addresses,
 * pixels or track labels. An interrupted write lacks its final zero.
 */
void session_save(void) {
    /* Avoid creating a file on a first visit with no music played. */
    if (!remembered) return;
    memcpy(record, "PS1", 3);
    record[3] = app_state.active_screen == AUDIO_PLAYER ? 'P' : 'B';
    /* A running or paused song keeps the last clock the listener saw.
     * Reopening and quitting without pressing Play preserves the original
     * time even on Browse, where the idle clock is hidden. Stop clears
     * resume_seconds. Finished should also replay from the beginning. */
    unsigned int seconds = app_state.resume_seconds;
    /* Only a live or paused worker has a useful running clock. */
    if (app_state.playback == PLAYBACK_PLAYING || app_state.playback == PLAYBACK_PAUSED) {
        seconds = app_state.elapsed;
    }
    memcpy(record + 4, &seconds, sizeof(seconds));
    /* Settings already created store. A read-only installation can
     * still play and exit normally even if this open fails. */
    FILE *file = fopen(BOOKMARK, "wb");
    /* Return to shutdown if the application directory is read-only. */
    if (!file) return;
    /* Eight header bytes plus the name and its terminating zero. Always
     * close, even on a short write. The next launch rejects a cut record. */
    fwrite(record, 1, 8 + strlen(song) + 1, file);
    fclose(file);
}
