/**
 * @file file_worker.c
 * @brief Read files in the background so the buttons still work on a slow
 *        Memory Stick.
 *
 * When you open a folder, the main thread saves a request and goes back to
 * reading buttons. A second thread, called the file worker, reads the
 * directory and puts the rows in order. Browse can show the names before
 * this thread opens any song. It reads the small labels beside the songs
 * in groups of eight, writing its answers separately so the list stays
 * safe to draw. It also reads the title and picture
 * for a selected song. The audio thread reads the music separately.
 *
 * Follow file_worker_poll() and file_thread() together. Main sends WORK when
 * it has a job. The worker writes its answer and sends DONE. Only then may
 * main read the answer. Between jobs the worker sleeps, so an idle player
 * spends no time repeatedly opening files. During startup, idle turns
 * go to a single walk for missing album pictures. A folder or song
 * request interrupts that work. Low RAM postpones only the picture.
 *
 * Try imagining a quick change from album A to album B. The worker may still
 * be reading A. Main can ask it to stop, but must wait for DONE before
 * reusing the place where it was writing. This is why the code keeps a
 * waiting path separate from the path in use. Each song path travels
 * with the length of its folder name, checked before the job can start.
 */
#include "file_worker.h"
#include "audio/mp3_player.h"
#include "audio/cover.h"
#include "audio/audio_format.h"

#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* Think of these as three switches packed into one number. WORK (1) and
 * QUIT (4) wake the worker. DONE (2) tells main an answer is ready.
 * Giving each switch its own bit lets them be on together. */
enum file_event { FILE_WORK = 1, FILE_DONE = 2, FILE_QUIT = 4 };

/* These are the requests main can still change. A folder request has a
 * place to store the rows and a directory name. A track request needs
 * just the song path. An empty string starts with a zero byte. */
static MusicFolder *pending_folder;
static char scan_path[MUSIC_PATH_SIZE];
static char track_path[MP3_PATH_SIZE];
/* Bytes before the last slash in track_path. Main may change this
 * count when a newer song replaces a request that has yet to start. */
static size_t pending_folder_bytes;

/* Once we hand over a job, main leaves active_path and result alone until
 * DONE. active remembers what kind of job it is. The one thing main may
 * change while that job runs is cancelled. An atomic integer lets one
 * thread safely read that number while the other sets it. */
static char active_path[MP3_PATH_SIZE];
/* Only a track job uses this copy. A skip during a slow cover read
 * must never give the old song the new song's folder length. */
static size_t active_folder_bytes;
static FileResult result;
static enum file_job { FILE_IDLE, FILE_SCAN, FILE_TRACK, FILE_BADGES, FILE_ART } active;
/* The worker updates progress before DONE. Main reads it only after DONE.
 * Once the walk finishes it stays finished even when we choose a song. */
static CoverProgress progress = COVER_MORE;
static unsigned int waited_at; /* Microsecond clock at the last low RAM reply. */
static atomic_uint cancelled;

/* Only main changes which album needs labels. next_badge is the first
 * song still waiting. It stays fixed while the reader uses it. A group
 * fits eight Browse rows and takes 32 bytes, independent of album size.
 * The worker writes these answers between WORK and DONE. Only main may
 * copy them into the rows that Browse can see. */
enum { BADGE_GROUP = 8 };
static MusicFolder *badge_folder;
static int next_badge;
static struct { unsigned short rate; unsigned char format, mono; } badges[BADGE_GROUP];

/* thread and events are numbers the PSP assigns to the background thread
 * and its signals. A negative thread number means there is no reader
 * available. */
static SceUID thread = -1;
static SceUID events;

/**
 * @brief Decide which of two rows should appear first in Files.
 *
 * C provides qsort() to move rows into order. It knows how to move bytes but
 * has no idea what a music folder is. It calls this function with two row
 * addresses each time it needs to choose an order. A negative answer puts
 * the first row earlier. A positive answer puts the second row earlier. Zero
 * means either order will do.
 *
 * @param a First MusicEntry supplied by qsort.
 * @param b Second MusicEntry supplied by qsort.
 * @return Negative for left first, positive for right first, zero for a tie.
 */
static int compare_entries(const void *a, const void *b) {
    /* qsort passes plain addresses (void pointers). Giving those
     * addresses the type MusicEntry lets C find fields such as
     * left->name. const says this comparison will not edit the rows. */
    const MusicEntry *left = a, *right = b;
    /* For a directory on the left and a file on the right, 0 minus 1 gives
     * -1. qsort therefore places that directory first. */
    if (left->folder != right->folder) return right->folder - left->folder;
    /* Equal kinds fall back to alphabetical order. Ignore case so upper
     * and lower case extensions sort together. */
    return strcasecmp(left->name, right->name);
}

/**
 * @brief Find the folders and songs in one directory, then put them in
 *        display order.
 *
 * Read one name at a time. A folder becomes a row you can open. A song
 * becomes a row you can play. Other files, such as cover.jpg, take no row.
 * Once we have 128 rows we still look for one more match so Files knows
 * whether to show 128 or 128+.
 *
 * The caller has promised that no screen will read these rows while we fill
 * them. That lets us sort them in the same memory. When the directory is
 * empty a count of zero is enough, even if the array still contains names
 * from an earlier scan.
 *
 * @param folder List the worker fills. Main must wait for DONE before reading it.
 */
static void scan_folder(MusicFolder *folder) {
    /* The chained assignment sets all three numbers to zero. That hides
     * the previous names at once. We overwrite just the rows needed for
     * this folder. */
    folder->count = folder->directories = folder->truncated = 0;
    folder->notice = FOLDER_OK;
    strcpy(folder->path, active_path);

    /* Ask the PSP to open the directory. The returned number goes into
     * later read and close calls. A negative number means we could not
     * open it. */
    int dir = sceIoDopen(folder->path);
    /* Only the first root can fall back. If an album disappears, report
     * that failure instead of showing songs from a different directory. */
    if (dir < 0 && !strcmp(folder->path, MUSIC_ROOT)) {
        /* Try the other Memory Stick layout before looking beside the app.
         * Stop as soon as a directory opens, even if it has no songs. */
        static const char *const alternatives[] = {PSP_MUSIC_ROOT, "MUSIC"};
        /* Divide the array's size by one pointer's size to count paths.
         * Each failed open advances i until we have tried both names. */
        for (size_t i = 0; i < sizeof(alternatives) / sizeof(alternatives[0]); ++i) {
            dir = sceIoDopen(alternatives[i]);
            /* Save the successful path so opening Album later uses the
             * very same parent. The read loop below owns this handle. */
            if (dir >= 0) {
                strcpy(folder->path, alternatives[i]);
                break;
            }
        }
    }
    /* We could not open the directory. Return an empty list
     * with an error code that Browse can translate. Skip the close because there is no valid handle. */
    if (dir < 0) {
        folder->notice = FOLDER_OPEN_ERROR;
        return;
    }

    /* item is a single temporary row filled by the PSP. Start its fields
     * at zero and use it again on each read. */
    SceIoDirent item = {0};
    /* Stop before the next read if main has changed its mind. Otherwise
     * each successful read moves the directory forward by one name. Even
     * a continue below leads to a new name. The atomic check needs just
     * the current yes/no answer, so no other data has to travel with it. */
    while (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
        int read = sceIoDread(dir, &item);
        /* A negative read reports a failure. Zero means a normal end. Both
         * stop iteration, but only the error needs a notice. */
        if (read < 0) folder->notice = FOLDER_READ_ERROR;
        /* Neither end of directory nor an error provides another row. Break
         * to the common close operation before inspecting item. */
        if (read <= 0) break;
        /* The last byte of a C string must be zero. Force it here before
         * using functions that search the name for a dot. */
        item.d_name[sizeof(item.d_name) - 1] = 0;
        /* Skip hidden names and the dot and dot-dot navigation entries.
         * The next iteration obtains a fresh entry. */
        if (item.d_name[0] == '.') continue;
        /* Different PSP file systems can mark a directory in either of
         * two fields. The double vertical bar accepts either indication.
         * Its result is always 1 for a folder or 0 for a file. */
        int directory = FIO_S_ISDIR(item.d_stat.st_mode) || FIO_SO_ISDIR(item.d_stat.st_attr);
        /* Look for the last dot. For live.take.mp3 we want .mp3, even
         * though there is also a dot after live. */
        AudioFormat format = audio_format(item.d_name);
        /* Directories are always navigable. For ordinary files, skip a
         * missing or different suffix before it can consume a row. */
        if (!directory && format == AUDIO_UNKNOWN) continue;

        /* The first additional match sets the plus sign without a write
         * past row 127. Count directories now to avoid a second pass. */
        if (folder->count == FOLDER_CAPACITY) {
            folder->truncated = 1;
            /* The extra matching entry proves the displayed count is a
             * lower bound. Stop before writing past the last slot. */
            break;
        }
        /* Choose the current unused row first. The ++ adds one to count
         * after choosing that index. We can add directory directly to the
         * folder count because it is either 1 or 0. */
        MusicEntry *entry = &folder->entries[folder->count++];
        entry->folder = directory;
        /* Reusing this row must never inherit the last album's speed.
         * The folder and mono bits share one byte beside the format and rate. */
        entry->format = directory ? AUDIO_UNKNOWN : format;
        entry->rate = 0;
        entry->mono = 0; /* No header yet, even if this row used to be mono. */
        /* Publish the names first. Opening even one song here would
         * delay the whole list on a slow Memory Stick. */
        folder->directories += directory;
        memcpy(entry->name, item.d_name, sizeof(entry->name));
        entry->name[sizeof(entry->name) - 1] = 0;
    }
    /* All ways out of the loop meet here. Even if a new request cancelled
     * this one, the PSP still has the old directory open. */
    sceIoDclose(dir);
    /* If a newer scan is already waiting, skip sorting the obsolete rows
     * so the worker can return ownership sooner. */
    if (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
        /* Pass the array, the number of rows, the size of one row in
         * bytes and the function that compares two rows. qsort moves the
         * rows here, without asking us for a second copy of the list. */
        qsort(folder->entries, folder->count, sizeof(MusicEntry), compare_entries);
    }
}

/**
 * @brief Read a group of song headers without changing the visible list.
 *
 * For ten songs with no subfolders the first call reads rows 0 through 7.
 * The next reads 8 and 9. Browse can already play row 9 during the first
 * call. A new song or directory can interrupt us between files.
 *
 * @param folder Sorted list borrowed from main until DONE. Read only.
 */
static void read_badges(const MusicFolder *folder) {
    /* Each slot belongs to the next song. Stop at the group boundary
     * or the last real row, whichever comes first. */
    for (int i = 0; i < BADGE_GROUP && next_badge + i < folder->count; ++i) {
        /* The caller discards an interrupted group. Return before
         * opening another file so a new request can use this thread. */
        if (atomic_load_explicit(&cancelled, memory_order_relaxed)) return;
        const MusicEntry *entry = &folder->entries[next_badge + i];
        /* A missing or damaged song keeps its suffix and no speed.
         * Clear the last group's answer even if this open fails. */
        badges[i].format = entry->format;
        badges[i].rate = 0;
        badges[i].mono = 0; /* Failure must clear the last group's MONO label. */
        char song[MP3_PATH_SIZE];
        int length = snprintf(song, sizeof(song), "%s/%s", folder->path, entry->name);
        /* Skip an incomplete path rather than probe a different song. */
        if (length <= 0 || length >= (int)sizeof(song)) continue;
        FILE *file = fopen(song, "rb");
        /* A missing file cannot tell us its rate. Try the next name. */
        if (!file) continue;
        /* An OMA suffix alone cannot distinguish AT3 from AT3+.
         * Inspect its header and close our own stream after the probe.
         * The audio thread keeps its independent playback position. */
        AtracLayout layout;
        int atrac = entry->format == AUDIO_AT3 || entry->format == AUDIO_AT1;
        AudioHeader header = atrac ? audio_atrac(file, &layout) :
                                     audio_probe(file, entry->format);
        /* Use the recording's rate even before playback. For an Opus
         * song this can be 44,100 while its decoder runs at 48,000. */
        unsigned int hz = audio_badge_rate(header);
        fclose(file);
        /* Only a successful ATRAC probe supplied a usable layout. */
        if (hz && atrac) badges[i].format = layout.format;
        /* Two songs with identical .ogg endings can use different
         * decoders. Copy only a verified Opus or Vorbis choice. */
        if (header.codec) badges[i].format = header.codec;
        /* An Opus song can have a known channel count with no recorded
         * source rate. Keep MONO independent of the two speed pictures. */
        badges[i].mono = header.mono;
        /* Classic has speed symbols for these two rates. */
        if (hz == 44100 || hz == 48000) badges[i].rate = hz;
    }
}

/**
 * @brief Wait for a request, do the file work and tell main when it is safe
 *        to read the answer.
 *
 * The PSP calls this function once when the thread starts. Each trip around
 * the loop handles one job. The thread spends the time between jobs asleep
 * inside sceKernelWaitEventFlag(). Pressing Back can make a result unwanted,
 * but we still owe main a DONE signal so it knows we have stopped writing.
 *
 * @param args Byte count of the optional working directory argument.
 * @param argp Copy of that directory kept by the PSP while this thread runs.
 * @return Zero on shutdown, negative on an event wait failure.
 */
static int file_thread(SceSize args, void *argp) {
    /* A new PSP thread starts without main's current folder. When main
     * sent a folder name, switch to it so relative paths work here too. */
    if (args) sceIoChdir(argp);
    /* There is no counting condition in for (;;). Each pass waits for a
     * signal, serves one request, then waits again. QUIT and failed waits
     * are its two exits. */
    for (;;) {
        /* bits receives the reason we woke up. WORK and QUIT concern this
         * thread. Leave DONE for the main thread to read. */
        u32 bits;
        /* WAITOR lets either request wake us. WAITCLEAR turns off the
         * signal we just received so we cannot accidentally repeat the
         * same job. If the PSP reports a failed wait, return -1 instead
         * of reading an unknown value. */
        if (sceKernelWaitEventFlag(events, FILE_WORK | FILE_QUIT,
                PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, &bits, NULL) < 0) {
            cover_scan_close();
            return -1;
        }
        /* Exit wins over waiting jobs. Release even a paused directory
         * walk before main deletes this thread. */
        if (bits & FILE_QUIT) {
            cover_scan_close();
            return 0;
        }

        /* Each job owns different fields of the reply until DONE.
         * Artwork preparation never needs a writable Browse list. */
        if (active == FILE_ART) {
            /* Only the picture field can change on this turn. */
            progress = cover_step(&cancelled, &result.track.cover);
        } else if (active == FILE_BADGES) {
            /* The list itself stays available for navigation. */
            read_badges(result.folder);
        } else if (result.folder) {
            /* Only a fresh directory request owns a writable list. */
            scan_folder(result.folder);
        } else {
            /* For demo/track.mp3, main already checked that the slash
             * is at byte 4. Copy "demo" and add a zero for the cover
             * search. Leave the full path intact for the song itself.
             * Searching again and subtracting a missing slash from a
             * pointer could give memcpy a huge, invalid byte count. */
            char folder[MUSIC_PATH_SIZE];
            memcpy(folder, active_path, active_folder_bytes);
            folder[active_folder_bytes] = 0;
            result.opened = track_info_load(&result.track, folder, active_path, &cancelled);
        }
        /* Even a cancelled job returns ownership before another starts. */
        sceKernelSetEventFlag(events, FILE_DONE);
    }
}

/**
 * @brief Start the background reader used by Files and Now Playing.
 *
 * Set up a place for the WORK, DONE and QUIT signals before running the new
 * thread. Then give it the directory where YAPMP started. Otherwise a
 * relative filename like demo/track.mp3 might work on the main thread and
 * fail on the file thread.
 *
 * @return 1 if running, 0 after rolling back failed initialization.
 */
int file_worker_start(void) {
    /* Main checks DONE while the worker waits for WORK on the same flag. */
    events = sceKernelCreateEventFlag("psplayer_files", PSP_EVENT_WAITMULTIPLE, 0, NULL);
    /* Without the event there is no safe way to publish a request. Return
     * before allocating a worker. */
    if (events < 0) return 0;
    /* The PSP runs lower priority numbers first. At 48 a cover can wait
     * behind the controls at 32 and sound at 24. Reserve 64 KiB for the
     * thread's local variables and the functions it calls while reading a
     * picture. */
    thread = sceKernelCreateThread("psplayer_files", file_thread, 48,
                                   64 * 1024, PSP_THREAD_ATTR_USER, NULL);
    char cwd[MUSIC_PATH_SIZE];
    /* Send the folder including its final zero if we found it. If getcwd
     * failed, send zero bytes. Paths beginning with a device name can
     * still work. */
    SceSize bytes = getcwd(cwd, sizeof(cwd)) ? strlen(cwd) + 1 : 0;
    /* A negative ID skips StartThread through short circuit evaluation.
     * Only a successful start transfers responsibility to shutdown. */
    if (thread >= 0 && sceKernelStartThread(thread, bytes, bytes ? cwd : NULL) >= 0) return 1;
    /* Even a thread that never started uses PSP memory. Delete it only if
     * creation actually returned a valid ID. */
    if (thread >= 0) sceKernelDeleteThread(thread);
    thread = -1;
    sceKernelDeleteEventFlag(events);
    /* Main can continue without this service and display the browser's
     * error notice. */
    return 0;
}

/**
 * @brief Tell the background reader that we have left the requested folder.
 *
 * Forget both the waiting directory and any labels still to read.
 * If the worker is already busy, ask it to stop after its current name
 * or song header. The selected song still needs its title and picture.
 */
void file_worker_cancel_scan(void) {
    /* Stop scheduling headers for the old list. An active reader
     * still owns its separate result.folder pointer until DONE. */
    pending_folder = badge_folder = NULL;
    /* Cancel both phases of a listing. A selected song still needs
     * its cover and title even when the listener browses elsewhere. */
    if (active == FILE_SCAN || active == FILE_BADGES)
        atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
}

/**
 * @brief Remember which folder to list and where to put its rows.
 *
 * Press Back twice quickly and two directories might be requested before the
 * first read finishes. Only the latest directory needs to reach the screen.
 * Replace the waiting name, but leave the name the worker is currently
 * reading alone.
 *
 * @param target List from folder_queue_scan_target() that playback is not using.
 * @param path Folder name to copy, including the device name if present.
 * @return 1 for a queued scan, 0 when the worker or path is unavailable.
 */
int file_worker_scan(MusicFolder *target, const char *path) {
    file_worker_cancel_scan();
    /* A missing worker or a path without room for its terminator cannot
     * produce a complete listing. */
    if (thread < 0 || strlen(path) >= sizeof(scan_path)) return 0;
    /* On rapid Back presses the next destination may equal the current
     * one. Only the main thread's waiting path is safe to change at this point. */
    /* Let a slow image yield at the next row. Its folder stays pending. */
    if (active == FILE_ART) atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    pending_folder = target;
    strcpy(scan_path, path);
    /* This confirms that a request is waiting. Only a later poll can
     * confirm whether the directory opened. */
    return 1;
}

/**
 * @brief Ask for the title, artist, album and picture of the selected song.
 *
 * Suppose a slow cover for the previous song arrives just after a skip.
 * Cancel that job even if the new path is invalid. Otherwise the previous
 * artist could appear beside the new filename. Only the newest valid path
 * should be left waiting.
 *
 * @param path Full song path. The function copies it before returning.
 * @return 1 if a reply can follow, 0 when the caller must supply its own labels.
 */
int file_worker_track(const char *path) {
    /* Replace stale tags and let the new title go ahead of optional
     * header reads. The interrupted group can restart at next_badge. */
    if (active == FILE_TRACK || active == FILE_BADGES || active == FILE_ART)
        atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    track_path[0] = 0;
    const char *slash = strrchr(path, '/');
    /* C checks these conditions from left to right. A missing slash
     * stops the test before we subtract the two addresses. Both arrays
     * need one byte for a final zero. A rejected request leaves
     * track_path empty so the worker cannot use an old length. */
    if (thread < 0 || !slash || slash - path >= (int)MUSIC_PATH_SIZE ||
        strlen(path) >= sizeof(track_path)) return 0;
    /* The distance in bytes stays valid when we copy the path. A
     * pointer to the slash would still refer to the caller's string. */
    pending_folder_bytes = slash - path;
    strcpy(track_path, path);
    /* Only the path is ready. Even an unreadable song will produce a
     * reply with its filename once the worker tries to open it. */
    return 1;
}

/**
 * @brief Check for an answer and start the next job when the reader is free.
 *
 * This function serves both sides of a request. On the first call it hands
 * work to the reader and returns NULL. Later calls check DONE without
 * waiting. When an answer is ready, return it and leave the memory untouched
 * until main calls us again.
 *
 * Why return before starting another job? Both jobs would use the same
 * answer. Starting the second one could overwrite the first while the screen
 * was reading it. A cancelled answer is safe to skip, so we can start the
 * next job immediately in that case. When a scan finishes, remember
 * the first song needing a label. Handle the selected song before
 * reading those labels, so a large folder cannot hold up its cover.
 *
 * @return Address of the reply until the next poll, or NULL if none is ready.
 */
const FileResult *file_worker_poll(void) {
    /* There is one reply area. For a skip from song A to song B, the
     * order below prevents a late A from replacing B's details.
     *
     *   Main thread                        File thread
     *   send A ─────────── WORK ─────────→ read A
     *   save B, cancel A                   finish or abandon A
     *   release A's slot ← DONE ────────── stop writing the reply
     *   discard A, send B ── WORK ───────→ read B
     *   accept B         ← DONE ────────── stop writing the reply
     *
     * If DONE is absent, return to the controls. A cancellation asks
     * for an early stop. Only DONE gives the reply area back to main. */
    /* A failed startup leaves no event to poll. Main already has its
     * fallback state. */
    if (thread < 0) return NULL;
    /* If we sent a job, we must hear back before touching its answer.
     * When no job is running we can go straight to the waiting requests. */
    if (active != FILE_IDLE) {
        /* Check DONE and return immediately if it is still off. WAITCLEAR
         * makes sure we accept a reply only once. Only after a successful
         * check may we read what the worker wrote. */
        if (sceKernelPollEventFlag(events, FILE_DONE,
                PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, NULL) < 0) return NULL;
        /* Save which job ended before releasing the single reply slot.
         * A cancelled group may be incomplete. Skip the entire answer
         * and schedule the newer request below in that case. */
        enum file_job finished = active;
        active = FILE_IDLE;
        /* A walk step may finish without producing any screen update. */
        if (finished == FILE_ART) {
            /* Time only a memory shortage. Ordinary steps can continue now. */
            if (progress == COVER_WAIT) waited_at = sceKernelGetSystemTimeLow();
            /* Browsing elsewhere keeps the playing song. A queued track,
             * however, needs its own picture, so discard this late reply. */
            /* An unreadable song skipped its cache lookup. In that case
             * the worker may still remember the last readable album. */
            if (result.track.cover && result.opened && !track_path[0]) return &result;
        } else if (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
            /* Main owns all visible rows again. Copy the small answers
             * only now so a frame cannot see half a label. */
            if (finished == FILE_BADGES) {
                /* Advance one song per slot. A short final group ends
                 * at count, before any unused slot could be copied. */
                for (int i = 0; i < BADGE_GROUP && next_badge < badge_folder->count; ++i) {
                    MusicEntry *entry = &badge_folder->entries[next_badge++];
                    entry->format = badges[i].format;
                    entry->rate = badges[i].rate;
                    entry->mono = badges[i].mono; /* Publish with the matching codec. */
                }
            } else if (finished == FILE_SCAN) {
                /* Publish the sorted names immediately. Subfolders
                 * come first and never need an audio header. */
                badge_folder = result.folder;
                next_badge = badge_folder->directories;
            }
            /* A badge reply updates existing rows. Main must keep the
             * highlight and scroll position where the listener put them. */
            result.badges_only = finished == FILE_BADGES;
            return &result;
        }
    }

    /* When both requests are waiting, show the folder first so the
     * listener can browse. Leave track_path alone. We will still find
     * that song request here after the folder is ready. */
    if (pending_folder) {
        active = FILE_SCAN;
        result.folder = pending_folder;
        pending_folder = NULL;
        strcpy(active_path, scan_path);
    } else if (track_path[0]) {
        /* Give a new decoder the first turn. In PPSSPP, starting the
         * Vorbis module while the file thread split the song path
         * caused invalid memory accesses. Leave the request intact
         * until playback starts, fails or stops. Main keeps reading
         * buttons and a newer selection can still replace this one. */
        if (mp3_state() == PLAYBACK_LOADING) return NULL;
        /* Consume the path once. Clearing its first byte after copying
         * tells the next poll that no song is waiting. */
        active = FILE_TRACK;
        result.folder = NULL;
        /* Publish both parts of this song before sending WORK. They
         * remain together until DONE, even if another song is queued. */
        active_folder_bytes = pending_folder_bytes;
        strcpy(active_path, track_path);
        track_path[0] = 0;
    } else if (badge_folder && next_badge < badge_folder->count) {
        /* A selected track and a new directory both take priority.
         * Borrow this list for reading until the next DONE. */
        active = FILE_BADGES;
        result.folder = badge_folder;
    } else if (progress != COVER_DONE && mp3_state() != PLAYBACK_LOADING) {
        /* Give sound first use of memory. A shortage costs one check per
         * second. Unsigned subtraction works across a clock wrap too. */
        if (progress == COVER_WAIT && sceKernelGetSystemTimeLow() - waited_at < 1000000u)
            return NULL;
        active = FILE_ART;
        result.folder = NULL;
    } else {
        /* There is no file to read. Let the reader stay asleep. */
        return NULL;
    }
    /* A picture arriving later must never replace the playing title. */
    result.art_only = active == FILE_ART;
    /* The worker is free. Reset the cancellation flag
     * before waking the worker, otherwise it would immediately abandon
     * this new job too. */
    atomic_store_explicit(&cancelled, 0, memory_order_relaxed);
    sceKernelSetEventFlag(events, FILE_WORK);
    /* The worker may be writing its answer right now. Wait for DONE
     * before reading it. */
    return NULL;
}

/**
 * @brief Give the reader a chance to finish and leave its loop before the
 *        player exits.
 *
 * A busy worker needs to see cancellation. A sleeping worker needs a signal
 * to wake up. Send both, then give the PSP up to half a second to confirm
 * the thread has ended. If it is still using the signals, deleting them
 * underneath it could leave the last file operation with nowhere to send
 * DONE.
 */
void file_worker_shutdown(void) {
    /* A failed start or previous shutdown leaves nothing to join. */
    if (thread < 0) return;
    /* Interrupt enumeration at the next row or wake the sleeping worker.
     * An in-progress library call may need to finish before observing QUIT. */
    atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    sceKernelSetEventFlag(events, FILE_QUIT);
    /* A stalled device must not prevent exit indefinitely. Leave resources
     * still in use to process teardown after the half-second deadline. */
    SceUInt timeout = 500000;
    /* A timeout means the worker may still touch its event. Return without
     * deleting resources out from under it. */
    if (sceKernelWaitThreadEnd(thread, &timeout) < 0) return;
    sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
    thread = -1;
}
