/**
 * @file file_worker.c
 *
 * A theme change is one job. Audio keeps its channel while this reader
 * prepares eight pages in RAM. Main replaces them together or keeps the
 * whole previous design. The worker never draws into either framebuffer.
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
 * Inspecting a song from START uses the same reader with a separate
 * answer. That way reading song B cannot rename the playing song A.
 *
 * Follow file_worker_poll() and file_thread() together. Main sends WORK when
 * it has a job. The worker writes its answer and sends DONE. Only then may
 * main read the answer. Between jobs the worker sleeps, so an idle player
 * spends no time repeatedly opening files. During startup, idle turns
 * load cached names, walk the library and finally check album pictures.
 * The menu can browse the prior list while we collect the next one.
 * Settings requests a new walk through the same scheduler. Main waits
 * for the current reply, then tells the worker to close the previous
 * walk. Even unchanged names and covers get a fresh copy on that pass.
 * Before packing the first PNG, check the dictionaries, button map,
 * preferences, font, theme definition and fixed package files. A new
 * song can interrupt the checksum of a large decoder between reads.
 * Main owns the warning text. A damaged decoder blocks its own load
 * while other formats stay available.
 * Japanese album names, song rows and tags can also bring back a
 * checked font. Only main publishes it, between completed jobs.
 * A folder or song request interrupts that work. Low RAM postpones only the picture.
 *
 * The Playlist menu also hands over a playlist path and sometimes a song. Once
 * scheduled, the worker reports that edit even if a new track arrives.
 * Only main changes the on-screen catalog when it receives the result.
 *
 * Try imagining a quick change from album A to album B. The worker may still
 * be reading A. Main can ask it to stop, but must wait for DONE before
 * reusing the place where it was writing. This is why the code keeps a
 * waiting path separate from the path in use. Each song path travels
 * with the length of its folder name, checked before the job can start.
 */
#include "lib/package.h"
#include "file_worker.h"
#include "input/controls.h"
#include "state/language.h"
#include "state/settings.h"
#include "lib/psp_status.h"
#include "lib/music_text.h"
#include "collections.h"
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
static FolderKind pending_kind; /* Apply only after the previous scan releases its slot. */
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
static enum file_job { FILE_IDLE, FILE_SCAN, FILE_TRACK, FILE_BADGES, FILE_ART, FILE_TILE, FILE_EDIT, FILE_INFO, FILE_LIBRARY, FILE_REBUILD, FILE_VERIFY, FILE_THEME, FILE_DESIGN } active;
/* Main reserves a row when Confirm is pressed. Do not change it until
 * DONE. The worker can safely borrow the corresponding permanent name. */
static int requested_design = -1;
/* One thread owns the next step at a time.
 * Main -> WORK -> load or scan 64 names -> DONE -> main swaps lists.
 * During a menu the worker can service other requests without moving
 * any names. Only main reads and writes the footer flag. */
static LibraryStep library = LIBRARY_SCAN;
static int indexing;
/* Main alone updates these two. The worker never inspects a request
 * until main has handed it the special FILE_REBUILD job. */
static CacheStatus cache_status;
static int rebuild_pending;
/* The worker owns these between WORK and DONE. Keep a failure across
 * all the small directory, save and cover turns of one manual pass. */
static int force_cache, cache_failed;
/* The worker advances once per completed sheet. Main sees the next
 * number only after DONE. A cancelled page keeps its place. */
static ThemeSheet next_sheet;
/* One background job at a time. The file thread fills problem. After
 * DONE, main copies only the first bad name to the stable footer buffer.
 *    WORK -> problem[96] -> DONE -> warning[96] -> Settings
 * Both fit a compiled theme path including the terminating zero. */
static char problem[96], warning[96];
static enum { CHECK_EN, CHECK_ES, CHECK_CONTROLS, CHECK_SETTINGS,
              CHECK_FONT, CHECK_THEME, CHECK_PACKAGE, CHECK_DONE } checking;
static unsigned package_row; /* Next installed file, owned by the file worker. */
static int edited_names; /* A creation during discovery still needs to reach disk. */
/* Main owns the pending name. The worker writes only the separate reply.
 * main: details_path -> active_path | WORK -> read -> DONE | main: details
 * A newer pending name at DONE means the old reply is already obsolete. */
static char details_path[MP3_PATH_SIZE];
static SongDetails details;
static int details_ready; /* Main alone sets this after observing DONE. */
/* The open menu pins this name until DONE. Main cannot submit another
 * edit or free the name while the worker holds it. */
static PlaylistRequest edit; /* A NULL destination means the slot is free. */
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
/* Switching from a half-labelled album to a mix should not lose the
 * remaining badges. Main retains at most one other tab's reading position. */
static MusicFolder *deferred;
static int deferred_row;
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
 * @param path New folder name or NULL for a group with its own source path.
 * @param folder List the worker fills. Main must wait for DONE before reading it.
 */
static void scan_folder(MusicFolder *folder, const char *path) {
    /* The chained assignment sets all three numbers to zero. That hides
     * the previous names at once. We overwrite just the rows needed for
     * this folder. */
    /* The queue handed us an unused slot. Release the old mix's parents
     * one by one before losing its count. free(NULL) is safe on album rows. */
    for (int i = 0; i < folder->count; ++i) {
        free(folder->parents[i]);
        folder->parents[i] = NULL;
    }
    folder->count = folder->directories = folder->truncated = 0;
    folder->notice = FOLDER_OK;
    /* Ordinary scans receive a copied path. A group already owns its
     * source path, which must stay separate from the destination. */
    if (path) strcpy(folder->path, path);
    /* Saved mixes and private session rows both preserve line order. */
    if (folder->kind == CUSTOM_LIST || folder->kind == RAM_QUEUE) {
        collections_read_mix(folder, &cancelled);
        return;
    }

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
        /* Browse keeps subfolders. Playlist shows only this album's
         * own songs. Both views skip unsupported filenames. */
        if (directory ? folder->kind == ALBUM_FOLDER : format == AUDIO_UNKNOWN) continue;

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
 * @param start First song to inspect in this group of up to eight.
 * @param folder Sorted list borrowed from main until DONE. Read only.
 */
static void read_badges(const MusicFolder *folder, int start) {
    /* Each slot belongs to the next song. Stop at the group boundary
     * or the last real row, whichever comes first. */
    for (int i = 0; i < BADGE_GROUP && start + i < folder->count; ++i) {
        /* The caller discards an interrupted group. Return before
         * opening another file so a new request can use this thread. */
        if (atomic_load_explicit(&cancelled, memory_order_relaxed)) return;
        const MusicEntry *entry = &folder->entries[start + i];
        /* A missing or damaged song keeps its suffix and no speed.
         * Clear the last group's answer even if this open fails. */
        badges[i].format = entry->format;
        badges[i].rate = 0;
        badges[i].mono = 0; /* Failure must clear the last group's MONO label. */
        char song[MP3_PATH_SIZE];
        /* A custom row can point at a different album than its neighbor. */
        const char *parent = folder->parents[start + i];
        int length = snprintf(song, sizeof(song), "%s/%s", parent ? parent : folder->path, entry->name);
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
 * @brief Collect an album, edit saved entries or delete a confirmed mix.
 *
 * Add a folder to Now Playing and this job returns its songs and badges
 * to main. Add that folder to Walk instead and the worker finishes writing
 * the file before main releases the temporary rows.
 *
 * Only this worker edits playlists. Recheck the destination just before
 * creating it in case another program supplied that name after discovery.
 * Create from the root writes just a header. Create from a song also
 * writes the first entry. Only that brand new file can be removed if
 * the first entry fails. An existing mix always takes the earlier path.
 * @return 1 saved or collected, -5 too few songs to shuffle, -4 empty group, -3 full, -2 name already used, -1 card or path error.
 */
static int write_playlist(void) {
    /* The menu accepts only discovered mix paths for deletion. A folder
     * or the Now Playing shortcut can never provide this request. */
    if (edit.kind == PLAYLIST_DELETE) return sceIoRemove(edit.path) == 0 ? 1 : -1;
    /* A whole folder or mix gets its own short-lived scan. Read it
     * completely before opening the destination, even for A into A. */
    if (edit.group) {
        scan_folder(edit.group, NULL);
        /* Reject read errors and partial albums instead of saving a prefix. */
        if (edit.group->notice != FOLDER_OK) return -1;
        /* The 129th song would disappear after saving. Reject the group. */
        if (edit.group->truncated) return -3;
        /* No playable files means no insertion and no empty creation. */
        if (!edit.group->count) return -4;
        /* Existing files keep their bytes before the new entries. A
         * fresh name gets a header. Neither case touches playback. */
        if (edit.kind != PLAYLIST_EXTEND) {
            return collections_export(edit);
        }
        /* A private queue has no later browser scan. Read its labels
         * in groups of eight without advancing either tab's cursor. */
        for (int start = 0; start < edit.group->count; start += BADGE_GROUP) {
            read_badges(edit.group, start);
            /* Copy only slots filled by this pass, including a short tail. */
            for (int i = 0; i < BADGE_GROUP && start + i < edit.group->count; ++i) {
                MusicEntry *entry = &edit.group->entries[start + i];
                entry->format = badges[i].format;
                entry->mono = badges[i].mono;
                entry->rate = badges[i].rate;
            }
        }
        /* Main owns the actual queue and can now accept or reject the group. */
        return 1;
    }
    /* Finish an append here, away from the cleanup for new files below. */
    if (edit.kind == PLAYLIST_APPEND) return collections_append(edit.path, edit.song);
    /* Export builds a separate replacement before touching an old file. */
    if (edit.kind == PLAYLIST_COPY || edit.kind == PLAYLIST_REPLACE ||
        edit.kind == PLAYLIST_REMOVE || edit.kind == PLAYLIST_SHUFFLE)
        return collections_export(edit);
    SceIoStat info = {0};
    /* Some emulators do not enforce exclusive creation. Never truncate
     * an existing file, including a name missing from a full index. */
    if (sceIoGetstat(edit.path, &info) >= 0) return -2;
    /* EXCL asks the driver to reject a competing creation. No TRUNC
     * flag is used. The new file accepts only this one header write. */
    int fd = sceIoOpen(edit.path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_EXCL, 0666);
    /* No file belongs to this request on an open failure. */
    if (fd < 0) return -1;
    static const char header[] = "#EXTM3U\n";
    int bytes = sizeof(header) - 1; /* Leave the C terminator out of the file. */
    int written = sceIoWrite(fd, header, bytes);
    /* Close even after a short write. Only our newly created file may
     * need removing when the Memory Stick runs out of space. The final
     * check runs only if the header is safely closed and a first song
     * was requested. A failed first entry must not leave an empty mix. */
    if (sceIoClose(fd) < 0 || written != bytes ||
        (edit.song && collections_append(edit.path, edit.song) != 1)) {
        sceIoRemove(edit.path);
        return -1;
    }
    return 1;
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
            collections_discard();
            cover_scan_close();
            return -1;
        }
        /* Exit wins over waiting jobs. Release even a paused directory
         * walk before main deletes this thread. */
        if (bits & FILE_QUIT) {
            collections_discard();
            cover_scan_close();
            return 0;
        }

        /* Each job owns different fields of the reply until DONE.
         * Artwork preparation never needs a writable Browse list. */
        if (active == FILE_EDIT) {
            /* This job touches a single playlist file. It never opens a
             * referenced song. Main keeps the path alive until DONE. */
            result.edit = write_playlist();
            /* A new filename or deletion invalidates a partial directory
             * walk. Appending a track leaves the indexed paths unchanged. */
            if (result.edit == 1 && (edit.kind == PLAYLIST_CREATE || edit.kind == PLAYLIST_COPY ||
                                     edit.kind == PLAYLIST_DELETE)) {
                /* Main will apply the edit before it sends the next WORK. */
                if (library == LIBRARY_DONE || library == LIBRARY_SAVE) library = LIBRARY_SAVE;
                else {
                    /* Discard even a completed walk waiting on the menu.
                     * A later publication must never undo this edit. */
                    collections_discard();
                    library = LIBRARY_SCAN;
                    edited_names = 1;
                }
            }
        } else if (active == FILE_REBUILD) {
            /* A previous scan can still own directory handles. Close
             * them here so Settings never waits on the Memory Stick. */
            collections_discard();
            cover_scan_close();
            checking = CHECK_EN; /* Recheck even resources already in memory. */
            next_sheet = THEME_BUTTONS;
            force_cache = 1;
            cache_failed = 0;
            library = LIBRARY_SCAN;
            progress = COVER_MORE;
        } else if (active == FILE_LIBRARY) {
            /* A save is a separate idle job. Playback can start between
             * accepting a new list and writing its cache. */
            if (library == LIBRARY_SAVE) {
                /* A full card leaves the RAM library available. Keep going
                 * so one failure cannot prevent other repairs. */
                if (!collections_save()) cache_failed = 1;
                library = LIBRARY_DONE;
                edited_names = 0;
            } else {
                /* A matching scan can finish without a swap. If an earlier
                 * edit changed RAM, the old disk copy still needs updating. */
                library = collections_scan(&cancelled, force_cache);
                /* A complete forced walk always requests a save. A missing
                 * root or truncated walk must keep the old index intact. */
                if (force_cache && library == LIBRARY_DONE) cache_failed = 1;
                /* An edit still needs saving after the restarted walk. */
                if (library == LIBRARY_DONE && edited_names && !force_cache) library = LIBRARY_SAVE;
            }
        } else if (active == FILE_VERIFY) {
            /* Keep going after each error. Only an invalid theme definition
             * prevents packing, since those conversion rules are ambiguous. */
            const char *bad = NULL;
            /* Each case reads one resource or the small settings group.
             * Break hands its result back to the common copy below. */
            switch (checking) {
            case CHECK_EN:
            case CHECK_ES:
                /* Both must fit, even when the listener uses only English. */
                if (!language_check(checking == CHECK_ES))
                    bad = checking == CHECK_ES ? "language/dictionary/es.ini" : "language/dictionary/en.ini";
                break;
            case CHECK_CONTROLS:
                /* An invalid group still has working default buttons. */
                if (!controls_check()) bad = "store/controls.ini";
                break;
            case CHECK_SETTINGS:
                bad = settings_check(NULL); /* Inspect disk without applying it. */
                break;
            case CHECK_FONT:
                /* Keep Japanese tables off the heap for Latin-only titles. */
                if (!music_font_check(force_cache)) bad = "language/fonts/shinonome14.bin";
                break;
            case CHECK_THEME:
                bad = settings_check(settings_themes[settings_theme]);
                /* Preserve the last good sheets if the INI cannot be trusted. */
                if (bad) next_sheet = THEME_COUNT;
                package_row = 0; /* Begin a new installation pass, including on rebuild. */
                break;
            case CHECK_PACKAGE:
                /* Another turn is needed after a large read or cancellation.
                 * Keep the current stage until the last row has finished. */
                if (package_step(&package_row, force_cache, &cancelled, &bad)) checking = CHECK_DONE;
                break;
            case CHECK_DONE:
                break; /* No resource beyond the last check. */
            }
            strcpy(problem, bad ? bad : "");
            /* The package can take many turns. Earlier checks take one each. */
            if (checking < CHECK_PACKAGE) ++checking;
        } else if (active == FILE_DESIGN) {
            /* No other image initialization runs on this worker at the
             * same time. Keep its guard through main's final upload. */
            psp_status_guard(0, GUARD_ART);
            result.design = theme_cache_stage(settings_themes[requested_design], result.pages) ? 1 : -1;
        } else if (active == FILE_THEME) {
            /* A whole sheet is the unit stored in the cache. A cancelled
             * conversion has no valid pixels and gets another turn later. */
            result.sheet = next_sheet;
            int saved = theme_cache_step(next_sheet, force_cache, &cancelled, &result.theme_data, problem);
            /* Skip failures as well as successes to avoid a retry loop. */
            if (saved >= 0) ++next_sheet;
            /* Keep going after an invalid PNG but warn at the end. */
            if (!saved) cache_failed = 1;
        } else if (active == FILE_TILE) {
            /* Copy only a requested miniature into private reply storage. */
            cover_read_tile();
        } else if (active == FILE_ART) {
            /* Only the picture field can change on this turn. */
            progress = cover_step(&cancelled, &result.track.cover);
        } else if (active == FILE_BADGES) {
            /* The list itself stays available for navigation. */
            read_badges(result.folder, next_badge);
        } else if (result.folder) {
            /* Only a fresh directory request owns a writable list. */
            scan_folder(result.folder, active_path);
            /* THE BOOK 3 uses Latin letters but some of its tracks use
             * kana. Check the rows we actually kept, including mix entries.
             * A cancelled job need not inspect any further names. */
            for (int i = 0; i < result.folder->count && !atomic_load(&cancelled); ++i) {
                /* One attempt serves all remaining rows for this run. */
                if (music_font_prepare(result.folder->entries[i].name)) break;
            }
        } else {
            /* For demo/track.mp3, main already checked that the slash
             * is at byte 4. Copy "demo" and add a zero for the cover
             * search. Leave the full path intact for the song itself.
             * Searching again and subtracting a missing slash from a
             * pointer could give memcpy a huge, invalid byte count. */
            char folder[MUSIC_PATH_SIZE];
            memcpy(folder, active_path, active_folder_bytes);
            folder[active_folder_bytes] = 0;
            /* Inspection owns no artwork. Only a playback job can replace
             * the title and picture that main reads through result. */
            if (active == FILE_INFO) {
                details.opened = track_info_load(&details.track, folder, active_path,
                                                 &cancelled, &details.properties);
            } else {
                /* A normal song request still looks up its album cover. */
                result.opened = track_info_load(&result.track, folder, active_path, &cancelled, NULL);
            }
        }
        /* Even a cancelled job returns ownership before another starts. */
        sceKernelSetEventFlag(events, FILE_DONE);
    }
}

/**
 * @brief Hand the file thread one confirmed playlist name.
 *
 * A cover can yield between image rows. Let an earlier song request
 * finish normally. The open menu owns the pending name until the
 * worker has closed the file and the main loop receives the reply.
 * @param request Command copied by value. Main retains the borrowed paths and rows.
 * @return One if queued, zero for a busy worker or incomplete request.
 */
int file_worker_edit(PlaylistRequest request) {
    /* Never replace a command already promised to the listener. */
    if (thread < 0 || edit.path || !request.path) return 0;
    PlaylistEdit kind = request.kind;
    /* A single removal must identify a song, even with a valid filename. */
    if (kind == PLAYLIST_REMOVE && (!request.song || request.row < 0)) return 0;
    /* Appending an empty request could otherwise create a blank line. */
    if (kind == PLAYLIST_APPEND && !request.song && !request.group) return 0;
    /* A RAM addition needs scratch space. Other commands must not
     * accidentally treat that scratch space as a list to export. */
    if ((!request.group && kind == PLAYLIST_EXTEND) ||
        (request.group && kind != PLAYLIST_EXTEND && kind != PLAYLIST_CREATE && kind != PLAYLIST_APPEND)) return 0;
    /* The last song could have ended while the keyboard was open. */
    if ((kind == PLAYLIST_COPY || kind == PLAYLIST_REPLACE) && !request.queue) return 0;
    edit = request;
    /* A long checksum or image read can resume after the playlist edit. */
    if (active == FILE_ART || active == FILE_THEME || active == FILE_LIBRARY || active == FILE_VERIFY) atomic_store(&cancelled, 1);
    return 1;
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
    if (thread >= 0 && sceKernelStartThread(thread, bytes, bytes ? cwd : NULL) >= 0) {
        /* Only a running thread can eventually clear the scan indicator. */
        indexing = 1;
        return 1;
    }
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
 * @param kind Choose Browse directories, album songs or a playlist file.
 * @param target List from folder_queue_scan_target() that playback is not using.
 * @param path Folder name to copy, including the device name if present.
 * @return 1 for a queued scan, 0 when the worker or path is unavailable.
 */
int file_worker_scan(MusicFolder *target, const char *path, FolderKind kind) {
    /* Forget work from the tab being replaced. The other tab still
     * owns its rows and may need more labels when we come back. */
    if (deferred && (deferred->kind == BROWSE_FOLDER) == (kind == BROWSE_FOLDER))
        deferred = NULL;
    /* Save the first unread group only when changing tabs. The worker
     * reads next_badge until DONE, so do not change that number here. */
    if (badge_folder && next_badge < badge_folder->count &&
        (badge_folder->kind == BROWSE_FOLDER) != (kind == BROWSE_FOLDER)) {
        deferred = badge_folder;
        deferred_row = next_badge;
    }
    /* Back may already have released the other tab's rows. When the
     * queue lends us that exact slot, its old badge position is obsolete. */
    if (deferred == target) deferred = NULL;
    file_worker_cancel_scan();
    /* A missing worker or a path without room for its terminator cannot
     * produce a complete listing. */
    if (!target || thread < 0 || strlen(path) >= sizeof(scan_path)) return 0;
    /* On rapid Back presses the next destination may equal the current
     * one. Only the main thread's waiting path is safe to change at this point. */
    /* Let a checksum yield after a block or a slow image after a row. */
    if (active == FILE_ART || active == FILE_THEME || active == FILE_LIBRARY || active == FILE_VERIFY) atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    pending_folder = target;
    pending_kind = kind;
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
     * header reads. A checksum restarts at the interrupted file. */
    if (active == FILE_TRACK || active == FILE_BADGES || active == FILE_ART || active == FILE_THEME || active == FILE_LIBRARY || active == FILE_VERIFY)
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
 * @brief Reserve the next menu read without interrupting playback.
 *
 * The listener can go back and select another song before this file
 * opens. Keep the latest name in main's slot. A read already in progress
 * uses active_path so its filename cannot change underneath it.
 *
 * @param path Borrowed path of the highlighted song.
 * @return One when queued, zero when no reader or the path cannot fit.
 */
int file_worker_inspect(const char *path) {
    const char *slash = strrchr(path, '/'); /* Last slash ends the folder part. */
    /* Both the whole name and the shorter folder copy need a final zero.
     * Reject a missing separator before subtracting the addresses. */
    if (thread < 0 || !slash || slash - path >= (int)MUSIC_PATH_SIZE ||
        strlen(path) >= sizeof(details_path)) return 0;
    strcpy(details_path, path);
    details_ready = 0;
    /* From here on, the menu can release its copy without stranding the job. */
    return 1;
}

/**
 * @brief Offer only a finished, current answer to the menu.
 *
 * Checking the flag avoids touching a partially written title. For example,
 * a slow read can span several frames with the menu still showing Loading.
 *
 * @return A borrowed answer until another request, or NULL while waiting.
 */
const SongDetails *file_worker_information(void) {
    /* Even a failed open is a finished answer with opened set to zero. */
    return details_ready ? &details : NULL;
}

/**
 * @brief Hand a complete library to the screen between file jobs.
 *
 * Main skips this call while a menu owns a name. A cached answer resumes
 * the walk with the root still open. A refreshed answer releases artwork
 * only after the new order is safely installed and scheduled for saving.
 * @param row In/out position of the highlighted collection, -1 for the queue.
 * @return Zero for no change, one for a handoff, two for a vanished selection.
 */
int file_worker_publish(int *row) {
    /* Before DONE the file thread can still be changing library. Test
     * active first so main never reads the worker's half of a job. */
    if (active != FILE_IDLE || (library != LIBRARY_CACHED && library != LIBRARY_REFRESHED)) return 0;
    int next = collections_publish(*row);
    library = library == LIBRARY_CACHED ? LIBRARY_SCAN : LIBRARY_SAVE;
    /* A missing item sends Playlist back to the first ordinary entry.
     * Preserve -1 when the listener was looking at the independent queue. */
    *row = next == -2 ? 0 : next;
    return next == -2 ? 2 : 1;
}

/**
 * @brief Tell the footer whether discovery is still in progress.
 *
 * Each worker turn can finish in the middle of a frame. Use the last
 * state main accepted so the dots and label always describe the same job.
 * @return One during library discovery, zero before startup or after the walk.
 */
int file_worker_indexing(void) {
    /* This copy is independent of library while the worker is writing. */
    return indexing;
}

/**
 * @brief Reserve a single switch without waiting for an ongoing read.
 *
 * The theme names stay alive across the entire run. Keep just the row
 * while waiting for more urgent song work. Avoid changing designs in
 * the middle of a manual rebuild of the previous one.
 * @param row Index from the installed theme picker.
 * @return One when queued or zero if busy or unavailable.
 */
int file_worker_theme(int row) {
    /* Refuse a missing worker, duplicate or out-of-range request before
     * the input can claim a row that will never receive a reply. */
    if (thread < 0 || requested_design >= 0 || cache_status == CACHE_BUSY ||
        row < 0 || row >= settings_theme_count) return 0;
    requested_design = row;
    return 1; /* The next idle poll can dispatch this request. */
}

/**
 * @brief Record a request now and leave the current reader alone.
 *
 * The listener can confirm during a write. Setting a pending flag
 * lets that write close normally. A second request adds no work and
 * a missing thread reports failure without leaving a permanent spinner.
 */
void file_worker_rebuild(void) {
    /* One pending or active pass already covers every album. */
    if (cache_status == CACHE_BUSY) return;
    rebuild_pending = thread >= 0;
    cache_status = rebuild_pending ? CACHE_BUSY : CACHE_INCOMPLETE;
}

/**
 * @brief Tell Settings which message belongs beside the highlighted action.
 *
 * The file worker can be halfway through a JPEG when the listener
 * opens Settings. Reading only main's copy avoids looking into that job.
 * @return Last status accepted by the main loop, including a queued run.
 */
CacheStatus file_worker_cache_status(void) {
    /* Only main reads or changes this value, even during playback. */
    return cache_status;
}

/**
 * @brief Give Settings a stable path for the first broken installed file.
 *
 * Main keeps this short name after the worker reuses its own buffer.
 * For example, a broken Spanish translation remains visible even after
 * a successful English check and a whole pass over the covers.
 * @return Main-owned text until the next rebuild, or NULL for no warning.
 */
const char *file_worker_problem(void) {
    return warning[0] ? warning : NULL; /* A zero first byte means no issue. */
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
        /* Let a finished font accompany the first matching row. Even
         * a cancelled selection may have prepared useful shared letters. */
        music_font_publish();
        /* A second MP3 in the same folder can have a different picture.
         * Accept its colors only after the GPU has finished the prior frame. */
        if (finished == FILE_TRACK) cover_publish(!atomic_load_explicit(&cancelled, memory_order_relaxed));
        /* The worker has released its temporary name. Report only the
         * first file to fix. A cancelled page will get another turn. */
        if (finished == FILE_VERIFY || finished == FILE_THEME) {
            /* An urgent song can interrupt the PNG reader. It does not
             * establish that the image is bad. A check always finishes. */
            if (!warning[0] && problem[0] && (finished == FILE_VERIFY || !atomic_load(&cancelled)))
                strcpy(warning, problem);
            /* The verification reply carries no track or image data. */
            if (finished == FILE_VERIFY) return NULL;
        }
        /* The switch is one indivisible reply. Main uploads it before
         * another poll can start converting the new folder's PNGs. */
        if (finished == FILE_DESIGN) {
            /* Only a complete set changes the visible and saved row. */
            if (result.design > 0) {
                settings_theme = requested_design;
                next_sheet = THEME_BUTTONS;
                /* Retire only a previous theme warning. Other installation
                 * issues still need their own repair or full recheck. */
                if (!strncmp(warning, "themes/", 7)) warning[0] = 0;
            }
            requested_design = -1;
            return &result; /* Main ends the guard on both paths. */
        }
        /* A theme reply owns one whole sheet. Give main a turn to
         * install it between frames before another job can reuse result. */
        if (finished == FILE_THEME) {
            /* A hit gives main no new pixels. Never treat this result as
             * track metadata or let a subsequent request reuse its pointer. */
            return result.theme_data ? &result : NULL;
        }
        /* A rebuild starts with a private reset, before the first new walk. */
        if (finished == FILE_REBUILD) {
            /* The old walk has closed. No job owns album numbers now.
             * Reset the eight visible tile assignments before scanning. */
            warning[0] = 0; /* A repaired file deserves a fresh check. */
            cover_rebuild();
            indexing = 1;
            return NULL;
        }
        /* A library handoff must wait for any menu borrowing its names. */
        if (finished == FILE_LIBRARY) {
            indexing = library == LIBRARY_SCAN || library == LIBRARY_CACHED;
            return NULL;
        }
        /* A queued replacement makes this answer stale. In both cases
         * keep it out of the playback reply path. Only the menu reads it. */
        if (finished == FILE_INFO) {
            details_ready = !details_path[0];
            return NULL;
        }
        /* A completed write hands the destination back to the menu. */
        if (finished == FILE_EDIT) {
            /* A name change can have restarted an unfinished walk. */
            indexing = library == LIBRARY_SCAN || library == LIBRARY_CACHED;
            edit = (PlaylistRequest){0};
            return &result;
        }
        /* A walk step may finish without producing any screen update. */
        if (finished == FILE_TILE) {
            /* The last frame is finished. It is safe to replace one square. */
            cover_accept_tile();
            return &result;
        } else if (finished == FILE_ART) {
            /* Time only a memory shortage. Ordinary steps can continue now. */
            if (progress == COVER_WAIT) waited_at = sceKernelGetSystemTimeLow();
            /* A failed save ends the walk too. Never retry the entire
             * library on every frame or carry the override into startup. */
            if (progress == COVER_DONE || progress == COVER_PARTIAL) {
                /* Only a manual pass changes the Settings message. */
                if (force_cache) {
                    cache_status = warning[0] || cache_failed || progress == COVER_PARTIAL ?
                                   CACHE_INCOMPLETE : CACHE_COMPLETE;
                    force_cache = 0;
                }
                progress = COVER_DONE;
            }
            /* An unreadable song or a pending selection cannot inherit
             * an earlier song's image. Free rejected colors here too. */
            int accept = result.opened && !track_path[0];
            cover_publish(accept);
            /* Only a complete, current picture changes Now Playing. */
            if (result.track.cover && accept) return &result;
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
                /* Publish the names in album or playlist order. Subfolders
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

    /* Only resume the other tab once a fresh scan and all its badge
     * groups have finished. The old cursor remains in its own screen. */
    if (deferred && !pending_folder && (!badge_folder || next_badge >= badge_folder->count)) {
        badge_folder = deferred;
        next_badge = deferred_row;
        deferred = NULL;
    }
    /* When both requests are waiting, show the folder first so the
     * listener can browse. Leave track_path alone. We will still find
     * that song request here after the folder is ready. */
    if (pending_folder) {
        active = FILE_SCAN;
        result.folder = pending_folder;
        result.folder->kind = pending_kind;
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
    } else if (edit.path) {
        /* Finish confirmed edits before optional badges and artwork. */
        active = FILE_EDIT;
        result.folder = NULL;
    } else if (details_path[0]) {
        /* Main validated the last slash when accepting the request.
         * Copy before clearing so a second selection can wait separately. */
        active = FILE_INFO;
        result.folder = NULL;
        strcpy(active_path, details_path);
        active_folder_bytes = strrchr(active_path, '/') - active_path;
        details_path[0] = 0;
    } else if (requested_design >= 0 && mp3_state() != PLAYBACK_LOADING) {
        /* Let a song open first. Once it has its decoder the file
         * worker can borrow enough memory for the replacement set. */
        active = FILE_DESIGN;
        result.folder = NULL;
    } else if (rebuild_pending && mp3_state() != PLAYBACK_LOADING) {
        /* Song requests, playlist edits and inspection all go first.
         * Hand off just once, after receiving the previous job's DONE. */
        rebuild_pending = 0;
        active = FILE_REBUILD;
        result.folder = NULL;
    /* Wait during decoder startup. Once names are visible, let the
     * current folder finish its badges before another library step. */
    } else if ((library == LIBRARY_SCAN || library == LIBRARY_SAVE) &&
               mp3_state() != PLAYBACK_LOADING && (!collections_ready() || !badge_folder ||
                                                   next_badge >= badge_folder->count)) {
        /* Show the cached library promptly on startup. Once it is visible,
         * finish a newly opened folder's badge requests between scan steps. */
        active = FILE_LIBRARY;
        result.folder = NULL;
    } else if (badge_folder && next_badge < badge_folder->count) {
        /* A selected track and a new directory both take priority.
         * Borrow this list for reading until the next DONE. */
        active = FILE_BADGES;
        result.folder = badge_folder;
    } else if (cover_request_tile()) {
        /* Give visible art priority over converting the next album. */
        active = FILE_TILE;
        result.folder = NULL;
    } else if (library == LIBRARY_DONE && checking < CHECK_DONE && mp3_state() != PLAYBACK_LOADING) {
        /* A folder, track or visible tile always gets its turn first. */
        active = FILE_VERIFY;
        result.folder = NULL;
    } else if (library == LIBRARY_DONE && next_sheet < THEME_COUNT && mp3_state() != PLAYBACK_LOADING) {
        /* Check one sheet between other jobs. Finish the small PNG
         * converter before considering the album reader's larger heap. */
        active = FILE_THEME;
        result.folder = NULL;
    } else if (library == LIBRARY_DONE && progress != COVER_DONE && mp3_state() != PLAYBACK_LOADING) {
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
    result.design = 0; /* Old page pointers no longer belong to this job. */
    result.theme_data = NULL; /* Main consumed any previous page before polling again. */
    result.edit = 0; /* Never repeat the previous write on a song reply. */
    result.tile_only = active == FILE_TILE;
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
 * @brief Let the current file operation finish before requesting sleep.
 *
 * A playlist save may already be halfway through a line. Main stops
 * submitting jobs while it handles POWER. Leave DONE set so the next
 * normal poll can still deliver that save's result. An unfinished walk
 * can own directory handles between jobs. Drop only its unpublished
 * rows and start again from the root after wake.
 *
 * @return One when the worker is quiet, zero if it still owns the result.
 */
int file_worker_prepare_sleep(void) {
    /* A failed startup has no files or worker signals to wait for. */
    if (thread < 0) return 1;
    SceUInt timeout = 250000; /* A quarter second after the audio wait. */
    /* Only a submitted job owes DONE. Never take its reply on timeout
     * or clear the bit that file_worker_poll() needs after wake. */
    if (active != FILE_IDLE &&
        sceKernelWaitEventFlag(events, FILE_DONE, PSP_EVENT_WAITOR, NULL, &timeout) < 0)
        return 0;
    /* A cached list awaiting publication also has a root directory open.
     * The visible list and any queued edits remain owned by main. */
    if (library == LIBRARY_SCAN || library == LIBRARY_CACHED) {
        collections_discard();
        library = LIBRARY_SCAN;
    }
    /* The MP3 fallback can have a directory open between songs. Release
     * it now. A remaining artwork job starts a fresh walk after wake. */
    cover_scan_close();
    /* No more reads start until main resumes calling file_worker_poll(). */
    return 1;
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
    /* A track could have finished just before QUIT with nobody left
     * to display it. The stopped worker cannot touch those rows now. */
    cover_publish(0);
    /* A finished but unclaimed theme reply still belongs to the worker.
     * Once main accepts a page, active no longer names FILE_THEME. */
    if (active == FILE_THEME) free(result.theme_data);
    /* A switch can finish just as Exit closes the player. Only
     * complete, unclaimed sets still own all eight allocations. */
    if (active == FILE_DESIGN && result.design > 0) {
        /* Free each page once after the worker has stopped writing. */
        for (int i = 0; i < THEME_COUNT; ++i) free(result.pages[i]);
    }
    sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
    thread = -1;
}
