/**
 * @file session.c
 * @brief Return to the last song even if its position in the album changed.
 *
 * Suppose you play B.mp3, highlight C.mp3 in Browse and quit. Main
 * remembers B when sound starts and saves its path on exit. Next
 * launch, opening without a playlist skips the bookmark entirely.
 * Otherwise we check the path, ask the file worker for that album
 * and look for B by name. Adding A.mp3 moves B down one row. Removing
 * B or finishing the queue leaves Now Playing empty. A silent step to
 * C in Now Playing deliberately changes the saved selection to C.
 *
 * For example, leave song 19 at 01:58. A new launch can select song 19
 * or the first song at 00:00, or open without a playlist. The old time
 * no longer affects playback. The path uses the same filename bytes
 * as the card, even if the current font cannot display the title.
 * On the first launch after an upgrade, an old binary bookmark can
 * supply the song path. The next normal exit completes the conversion.
 *
 * If you added C from another album, the bookmark also holds the order
 * under [queue]. In [session], loop=1 repeats the list and loop=one repeats the song.
 * Old saves without it play through just once. The worker reads those numbered rows into a fresh list.
 * Position 3 distinguishes the second A in A, B, A. Only a successful
 * scan can make that position visible.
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
#define BOOKMARK SESSION_FILE
#define OLD_BOOKMARK "store/session.bin"

/* The caller borrows no strings from a closed file. Keep the selected
 * name until exit, even while Browse lists a different album.
 *
 *   path=       album + slash + filename       CR LF   end
 *   5 bytes     up to 1,279 bytes              2       1 zero in RAM
 */
_Static_assert(STORE_LINE_MAX >= MP3_PATH_SIZE + 7, "INI line must fit a complete song path");
static char song[MP3_PATH_SIZE];
static RepeatMode saved_loop; /* Becomes live only after finding the bookmarked queue. */
static int saved_row; /* Zero for ordinary bookmarks, otherwise a one-based queue position. */
static int remembered;  /* Only a matching row or actual playback permits saving. */
static int imported;    /* Keep the old file until the new one closes successfully. */
static int had_bookmark; /* Only a previous path needs clearing on disk. */
static int played;      /* A confirmed start can change the song even at the same time. */

/**
 * @brief Recover the song name from a current or older bookmark.
 *
 * Older files can include seconds=118. Only the path identifies the
 * song. Ignoring that key lets every decoder start from the beginning.
 *
 * @param file Open INI stream borrowed from session_scan().
 * @return One if the path fits, zero if missing or too long.
 */
static int read_session_ini(FILE *file) {
    /* Copy into permanent storage before the caller closes the stream.
     * The caller will still reject paths outside the music folders. */
    return storeReadString(file, "session", "path", song, sizeof(song));
}

/**
 * @brief Import a bookmark from a player that saved a binary record.
 *
 * The first eight bytes were PS1P or PS1B followed by four bytes of
 * time. Both versions reopen silently in Now Playing. Read all eight
 * bytes to reach the filename, even though we discard the old clock.
 *
 * @param file Old stream at its first byte. The caller closes it.
 * @return 1 for one complete old record, 0 for a wrong or cut file.
 */
static int read_old_session(FILE *file) {
    unsigned char header[8]; /* Four identifying bytes and four time bytes. */
    /* A short header or another version gives no reliable path offset. */
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        (memcmp(header, "PS1P", 4) && memcmp(header, "PS1B", 4))) return 0;
    size_t bytes = fread(song, 1, sizeof(song), file);
    /* Require one zero at the very end. Probe one more byte because a
     * full buffer alone cannot distinguish a perfect fit from overflow. */
    if (bytes < 2 || memchr(song, 0, bytes) != song + bytes - 1 ||
        fgetc(file) != EOF || ferror(file)) return 0;
    /* Leave the original file in place until the new save succeeds. */
    return 1;
}

/**
 * @brief Apply the same local path limits to the bookmark and every extra row.
 *
 * A string can begin with MUSIC but still escape it through a parent
 * component. Check each boundary before even testing whether a file exists.
 * @param path Untrusted INI value or legacy filename, valid during this call.
 * @return One for a permitted song name, zero for a malformed path.
 */
int session_music_path(const char *path) {
    /* A line break could start another key the next time we save. */
    if (strpbrk(path, "\r\n")) return 0;
    /* sizeof counts the root's final zero. That extra byte compares
     * the slash in the longer string too, keeping MUSIC2 out. */
    if (strncmp(path, MUSIC_ROOT "/", sizeof(MUSIC_ROOT)) &&
        strncmp(path, PSP_MUSIC_ROOT "/", sizeof(PSP_MUSIC_ROOT)) &&
        strncmp(path, "MUSIC/", sizeof("MUSIC"))) return 0;
    /* All three roots contain a slash. The scanner skips hidden names,
     * so rejecting a dot immediately after any slash also blocks '..'.
     * Only the already checked device prefix may contain a colon. */
    if (strstr(path, "/.") || strstr(path, "//") || strchr(path, '\\') ||
        strchr(strchr(path, '/'), ':')) return 0;
    const char *slash = strrchr(path, '/');
    /* Both parts must fit their own browser fields, including the final
     * zero. A trailing slash would leave an empty track name. */
    if (slash - path >= MUSIC_PATH_SIZE || !slash[1] ||
        strlen(slash + 1) >= TRACK_NAME_SIZE) return 0;
    /* Both halves fit the queue and refer to the same local music tree. */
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
    remembered = imported = played = had_bookmark = 0;
    /* Opening without a playlist skips even the playlist scan. Keep any previous
     * file on a quiet visit. If a new queue finishes, clear the old
     * entry so it cannot return when the preference changes again. */
    if (app_state.startup == START_EMPTY) {
        had_bookmark = 1;
        return 0;
    }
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
    char origin[MUSIC_PATH_SIZE]; /* Label retained for the Now Playing shortcut. */
    /* Keep one spare letter beyond "one" and its terminator, so a longer
     * value such as "ones" cannot be shortened into a valid setting. */
    char loop[5];
    saved_loop = REPEAT_OFF;
    /* Binary saves predate repeat. Missing or unknown words leave it off. */
    if (valid && !legacy && !fseek(file, 0, SEEK_SET) &&
        storeReadString(file, "session", "loop", loop, sizeof(loop))) {
        /* Keep reading the original playlist switch on older cards. */
        if (!strcmp(loop, "1")) saved_loop = REPEAT_PLAYLIST;
        /* Only this exact word can keep a single song playing indefinitely. */
        else if (!strcmp(loop, "one")) saved_loop = REPEAT_ONE;
    }
    saved_row = 0;
    /* Older saves have only a path and seconds. An optional queue
     * identifies which occurrence to choose if that path repeats. */
    if (valid && !legacy && !fseek(file, 0, SEEK_SET) &&
        storeReadString(file, "queue", "origin", origin, sizeof(origin))) {
        char number[4]; /* 128 plus the string terminator. */
        /* Three decimal digits cannot overflow the position counter. */
        if (!fseek(file, 0, SEEK_SET) &&
            storeReadString(file, "queue", "position", number, sizeof(number))) {
            /* Accumulate one digit per pass until the value ends. */
            for (int i = 0; number[i]; ++i) {
                /* Malformed positions fall back to the ordinary album. */
                if (number[i] < '0' || number[i] > '9') {
                    saved_row = 0;
                    break;
                }
                saved_row = saved_row * 10 + number[i] - '0';
            }
        }
    }
    fclose(file);
    /* A partial path or an extra line inside a name is never a song. */
    if (!valid || strpbrk(song, "\r\n")) return 0;

    /* All paths must be safe before starting any directory or queue scan. */
    if (!session_music_path(song)) return 0;
    char *slash = strrchr(song, '/');
    /* A stored path could reappear on restart after the final song. */
    had_bookmark = 1;
    imported = legacy;
    /* RAM_QUEUE reads only the fixed session file. The origin is a
     * label for this order and can never redirect the worker to a file. */
    if (saved_row > 0 && saved_row <= FOLDER_CAPACITY && origin[0])
        return file_worker_scan(folder_queue_scan_target(NULL), origin, RAM_QUEUE);
    /* Temporarily end the path at the last slash. The file worker copies
     * the directory, so we can immediately put the full path back. */
    *slash = 0;
    int queued = file_worker_scan(folder_queue_scan_target(NULL), song, BROWSE_FOLDER);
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
 * Restarting a playlist uses the first playable row instead. In a
 * saved mix that row may belong to a completely different album.
 * Read its own path so the cover, title and sound all agree.
 *
 * @param album Completed scan from the worker, kept alive by the queue.
 * @return 1 while loading details, 0 if the song could not be recovered.
 */
int session_restore(const MusicFolder *album) {
    /* session_scan checked the slash. Compare exactly the bytes before
     * it so a directory named Piano cannot match PianoLive. */
    const char *slash = strrchr(song, '/');
    size_t length = slash - song;
    /* Match the complete path even for two albums containing 01.mp3.
     * On a private queue prefer the saved occurrence. If a missing song
     * shifted later entries, fall back to the first matching full path. */
    if (album->notice) return 0;
    int match = -1; /* No row found yet. Row zero is a legitimate match. */
    /* Inspect each playable row once, stopping at the desired occurrence. */
    for (int row = album->directories; row < album->count; ++row) {
        const char *parent = album->parents[row] ? album->parents[row] : album->path;
        /* The loop starts after all subfolders. Its first pass is song 1.
         * A folder scan can fall back to the music root when an album
         * disappears. Never pick an unrelated song there. A saved queue
         * already has its own order and may span several folders. */
        if (app_state.startup == START_FIRST) {
            /* Only a plain folder must match the old song's directory. */
            if (album->kind != RAM_QUEUE &&
                (strlen(parent) != length || memcmp(parent, song, length))) return 0;
            /* The old path has served its purpose. Reuse that storage
             * for the selected track, including its own parent directory.
             * A truncated path could name a different file, so reject it. */
            int size = snprintf(song, sizeof(song), "%s/%s", parent, album->entries[row].name);
            /* Leave the queue empty if the complete name did not fit. */
            if (size < 0 || (size_t)size >= sizeof(song)) return 0;
            match = row;
            /* No later occurrence can be the first playable song. */
            break;
        }
        /* A filename alone cannot identify a track from another album. */
        if (strlen(parent) != length || memcmp(parent, song, length) ||
            strcmp(album->entries[row].name, slash + 1)) continue;
        /* Keep the earliest fallback unless we found the exact saved row. */
        if (match < 0) match = row;
        /* A normal folder has unique filenames and needs no tie breaker. */
        if (album->kind != RAM_QUEUE || row + 1 == saved_row) {
            match = row;
            break;
        }
    }
    /* A missing track leaves both the speakers and the player empty. */
    if (match >= 0) {
        /* Ask for metadata first. A failed request must leave the queue
         * empty. A completed scan always supplies a queue-owned list. */
        if (!file_worker_track(song) || !folder_queue_select(album, match)) return 0;
        /* A mixed queue is never a directory. Browse will ask for
         * its own listing when the listener opens that tab. */
        if (album->kind == BROWSE_FOLDER) file_browser_accept(album, match);
        /* Only this successfully reopened queue owns the saved flag.
         * A missing folder must not turn looping on for the next album. */
        app_state.repeat = saved_loop;
        remembered = 1;
        /* Main waits for the labels so the filename never flashes first. */
        return 1;
    }
    /* Removed or renamed song. Let main open the root instead. */
    return 0;
}

/**
 * @brief Remember a confirmed start, an explicit queue edit or the end of the list.
 *
 * A failed opening never reaches this call. A silent step in Now Playing
 * counts as an explicit choice. The one-song development demo has
 * its own startup path and should leave real listening history alone.
 */
void session_remember(void) {
    /* Main also calls here after clearing a completed queue. Leave
     * played set even after removing a restored song before pressing Play.
     * This lets exit distinguish an intentionally cleared queue from a quiet
     * launch. If a new song fails to open, the old one stays forgotten. */
    if (!app_state.queue.count) {
        played = 1;
        remembered = 0;
        return;
    }
    /* The queue constructs the full original name even if the listener
     * has navigated elsewhere. Ignore the development demo. */
    folder_queue_path(song);
    remembered = song[0] && strcmp(song, "demo/track.mp3");
    /* Exit must record this path even if both songs stopped at 00:00. */
    played = remembered;
}

/**
 * @brief Save the last song and its queue for the next silent launch.
 *
 * Main calls this only on normal exit. Leaving the selection untouched
 * needs no write unless this is the first conversion from session.bin.
 * Even if you quit while paused at 01:58, the next Play starts at zero.
 * Repeat adds loop=1 for the list or loop=one for this song. Off causes
 * this section to be rewritten without the line on normal exit.
 */
void session_save(void) {
    /* After the final song, replace an existing bookmark with an empty
     * section. A missing path opens the empty player and the INI keeps
     * any older binary save from taking priority. Opening without a playlist skipped
     * the read, so it assumes an old path might exist. In that mode a
     * new queue reaching its end also writes the empty heading. Stop
     * keeps remembered set for replay. */
    int clear = played && !remembered && had_bookmark;
    /* A line break in a real path would introduce unintended INI keys. */
    if (!clear && (!remembered || strpbrk(song, "\r\n"))) return;
    /* A visit without playback or edits leaves even a legacy clock
     * untouched. A pending binary import still needs its first text save. */
    if (!imported && !played) return;

    FILE *file = fopen(BOOKMARK, "wb");
    /* A read-only installation must still be able to close the player. */
    if (!file) return;
    /* The path is data for %s, so a percent sign in a title is literal.
     * Keep seconds=0 so older players can still read the same selection. */
    int written = clear ? fputs("[session]\n", file) : fprintf(file, "[session]\npath=%s\nseconds=0\n", song);
    const MusicFolder *queue = folder_queue_current();
    /* Write loop only for the queue that actually supplied this song.
     * Absence means off, so older bookmarks keep their original shape. */
    if (!clear && written >= 0 && queue && app_state.repeat != REPEAT_OFF) {
        char current[MP3_PATH_SIZE]; /* Full name distinguishes equal titles in different albums. */
        folder_queue_path(current);
        /* A failed change of album can leave an older confirmed bookmark. */
        if (!strcmp(current, song)) {
            /* Keep the old playlist value readable by existing installations. */
            const char *line = app_state.repeat == REPEAT_ONE ? "loop=one\n" : "loop=1\n";
            written = fputs(line, file);
        }
    }
    /* After a failed Play the last confirmed song might belong to
     * another list. Only attach rows for the song that actually started. */
    if (written >= 0 && !clear && queue &&
        (queue->kind == RAM_QUEUE || queue->kind == CUSTOM_LIST)) {
        char current[MP3_PATH_SIZE];
        folder_queue_path(current);
        /* Save only complete rows matching this bookmark. Keep repeat
         * positions, even when multiple entries have identical paths. */
        if (!strcmp(current, song)) {
            written = fprintf(file, "[queue]\norigin=%s\nposition=%d\n", queue->path, app_state.queue.position);
            /* Stream one numbered row at a time and stop on a short write.
             * Each private or custom row owns its real album directory. */
            for (int i = 0; written >= 0 && i < queue->count; ++i)
                written = fprintf(file, "item%03d=%s/%s\n", i + 1, queue->parents[i], queue->entries[i].name);
        }
    }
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
