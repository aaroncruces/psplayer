/**
 * @file session.c
 * @brief Return to the last song even if its position in the album changed.
 *
 * Suppose you play B.mp3, move the highlight to C.mp3 and quit. Main
 * remembers B when sound starts and saves its time on exit. Next
 * launch we check the saved path, ask the file worker for that album
 * and look for B by name. Adding A.mp3 moves B down one row. Removing
 * B leaves Now Playing empty. Browse can still show the music root.
 *
 * For example, 01:58 becomes seconds=118 under [session] alongside
 * path=ms0:/MUSIC/Piano/B.mp3. The path uses the same filename bytes
 * as the card, even if the current font cannot display the title.
 * On the first launch after an upgrade, an old binary bookmark can
 * supply both values. The next normal exit completes the conversion.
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
#include "lib/store.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

/* Both paths are relative to the application. PSPLink keeps its own
 * store on the host. Only the INI file receives new bookmarks. */
#define BOOKMARK "store/session.ini"
#define OLD_BOOKMARK "store/session.bin"

/* The caller borrows no strings from a closed file. Keep the selected
 * name until exit, even while Browse lists a different album.
 *
 *   path=       album + slash + filename       CR LF   end
 *   5 bytes     up to 1,279 bytes              2       1 zero in RAM
 */
_Static_assert(STORE_LINE_MAX >= MP3_PATH_SIZE + 7, "INI line must fit a complete song path");
static char song[MP3_PATH_SIZE];
static unsigned int saved_seconds; /* Startup time for the song, before playback advances. */
static int remembered;  /* Only a matching row or actual playback permits saving. */
static int imported;    /* Keep the old file until the new one closes successfully. */
static int played;      /* A confirmed start can change the song even at the same time. */

/**
 * @brief Recover the two lines that identify the song and its position.
 *
 * Look up the path first. Rewind the same stream so either order of
 * the two lines works. In seconds=118, the digits build up 1, then
 * 11, then 118. Five digits cover every supported time below a day
 * and cannot overflow the unsigned counter.
 *
 * @param file Open INI stream borrowed from session_scan().
 * @return 1 for a path and a decimal time, 0 for incomplete or invalid text.
 */
static int read_session_ini(FILE *file) {
    /* Keep spaces and equals signs inside the name. The shared reader
     * rejects a value too long for the same buffer used by playback. */
    if (!storeReadString(file, "session", "path", song, sizeof(song))) return 0;
    /* A failed seek cannot safely search the portion already read. */
    if (fseek(file, 0, SEEK_SET) != 0) return 0;
    char text[6]; /* Five digits and the C string terminator. */
    /* An empty time is different from an explicit zero after Stop. */
    if (!storeReadString(file, "session", "seconds", text, sizeof(text)) || !text[0]) return 0;
    saved_seconds = 0;
    /* Advance by one decimal place until the end of the value. */
    for (int i = 0; text[i]; ++i) {
        /* Reject a sign or suffix instead of resuming at a guessed time. */
        if (text[i] < '0' || text[i] > '9') return 0;
        saved_seconds = saved_seconds * 10 + (unsigned int)(text[i] - '0');
    }
    /* The caller still has to check the folder and find this song. */
    return 1;
}

/**
 * @brief Import a bookmark from a player that saved a binary record.
 *
 * The first eight bytes were PS1P or PS1B followed by four bytes of
 * time. Both versions reopen silently in Now Playing. For 300 seconds,
 * the first time byte is 44 and the second contributes 1 × 256.
 * The PSP stores these bytes in exactly the order used by unsigned int.
 *
 * @param file Old stream at its first byte. The caller closes it.
 * @return 1 for one complete old record, 0 for a wrong or cut file.
 */
static int read_old_session(FILE *file) {
    unsigned char header[8]; /* Four identifying bytes and four time bytes. */
    _Static_assert(sizeof(saved_seconds) == 4, "Legacy PSP clock uses four bytes");
    /* A short header or another version gives no reliable path offset. */
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        (memcmp(header, "PS1P", 4) && memcmp(header, "PS1B", 4))) return 0;
    size_t bytes = fread(song, 1, sizeof(song), file);
    /* Require one zero at the very end. Probe one more byte because a
     * full buffer alone cannot distinguish a perfect fit from overflow. */
    if (bytes < 2 || memchr(song, 0, bytes) != song + bytes - 1 ||
        fgetc(file) != EOF || ferror(file)) return 0;
    memcpy(&saved_seconds, header + 4, sizeof(saved_seconds));
    /* Leave the original file in place until the new save succeeds. */
    return 1;
}

/**
 * @brief Read a bookmark at startup and ask for a fresh album listing.
 *
 * An existing session.ini always wins. An invalid edit must not bring
 * back some other song from an older file. Both readers use the same
 * checks on the complete path before the worker opens a directory.
 * For example, ms0:/MUSIC2 and ms0:/MUSIC/../PSP must both fail.
 *
 * @return 1 for an outstanding folder request, 0 to prepare Browse at the root.
 */
int session_scan(void) {
    /* No song is eligible for an exit save until the scan confirms it. */
    remembered = imported = played = 0;
    int legacy = 0; /* Only mark an import after the old path passes validation. */
    FILE *file = fopen(BOOKMARK, "rb");
    /* Only a missing INI calls for migration. Leave an inaccessible
     * file alone, even if an older bookmark still exists. */
    if (!file && errno == ENOENT) {
        file = fopen(OLD_BOOKMARK, "rb");
        legacy = file != NULL;
    }
    /* A new installation has no listening history to restore. */
    if (!file) return 0;
    int valid = legacy ? read_old_session(file) : read_session_ini(file);
    fclose(file);
    /* A partial path or an extra line inside a name is never a song. */
    if (!valid || strpbrk(song, "\r\n")) return 0;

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
    /* Both parts must fit their own browser fields, including the final
     * zero. A trailing slash would leave an empty track name. */
    if (slash - song >= MUSIC_PATH_SIZE || !slash[1] ||
        strlen(slash + 1) >= TRACK_NAME_SIZE) return 0;
    imported = legacy;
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
 * the folder first, then search only the song part of its sorted rows.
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
        /* Position Browse behind the silent player. As before, an
         * implausible time at or beyond one day starts at zero. */
        file_browser_accept(album, row);
        app_state.resume_seconds = saved_seconds < 86400 ? saved_seconds : 0;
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
    /* Exit must record this path even if both songs stopped at 00:00. */
    played = remembered;
}

/**
 * @brief Save the last song and its position for the next silent launch.
 *
 * Main calls this only on normal exit. Leaving the selection untouched
 * needs no write unless this is the first conversion from session.bin.
 * A stopped song starts at zero. A pause at 01:58 saves seconds=118.
 */
void session_save(void) {
    /* An empty selection has no path. A line break would turn a single
     * filename into extra INI lines, so leave the old bookmark alone. */
    if (!remembered || strpbrk(song, "\r\n")) return;
    /* A running or paused song keeps the last clock the listener saw.
     * Reopening and quitting without pressing Play preserves the original
     * time even on Browse, where the idle clock is hidden. Stop clears
     * resume_seconds. Finished should also replay from the beginning. */
    unsigned int seconds = app_state.resume_seconds;
    /* Only a live or paused worker has a useful running clock. */
    if (app_state.playback == PLAYBACK_PLAYING || app_state.playback == PLAYBACK_PAUSED) {
        seconds = app_state.elapsed;
    }
    /* A silent visit can still change the time, for example when a
     * shorter replacement track resets the saved position to zero. */
    if (!imported && !played && seconds == saved_seconds) return;

    FILE *file = fopen(BOOKMARK, "wb");
    /* A read-only installation must still be able to close the player. */
    if (!file) return;
    /* The path is data for %s, so a percent sign in a title is literal.
     * Write only the two facts needed to rebuild the queue on launch. */
    int written = fprintf(file, "[session]\npath=%s\nseconds=%u\n", song, seconds);
    /* Close even on a short write. During migration, remove an incomplete
     * new file so the old bookmark can be tried again next time. */
    if (fclose(file) != 0 || written < 0) {
        /* Only a migration started with no existing INI to preserve. */
        if (imported) remove(BOOKMARK);
        return;
    }
    /* A successful import leaves one live bookmark. If the card refuses
     * deletion, startup still gives the new INI priority. */
    if (imported) remove(OLD_BOOKMARK);
}
