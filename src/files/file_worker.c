/**
 * @file
 * @brief Enumerate music folders and prepare display data off the UI thread.
 *
 * Only the UI writes pending requests. WORK transfers the active slot to
 * the worker. DONE gives it back. The atomic cancellation bit is the only
 * field that changes during a job. No lock spans a read or an image decode.
 */
#include "file_worker.h"
#include "audio/mp3_player.h"

#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* WORK and QUIT wake the sleeping worker. Only main consumes DONE. */
enum file_event { FILE_WORK = 1, FILE_DONE = 2, FILE_QUIT = 4 };

/* The UI keeps just the latest request of each kind. A NULL destination
 * or an empty track path means that slot is free. */
static MusicFolder *pending_folder;
static char scan_path[MUSIC_PATH_SIZE];
static char track_path[MP3_PATH_SIZE];

/* A job has one immutable input path and one result. The UI remembers
 * whether it sent a scan so cancellation never needs to read live output. */
static char active_path[MP3_PATH_SIZE];
static FileResult result;
static enum file_job { FILE_IDLE, FILE_SCAN, FILE_TRACK } active;
static atomic_uint cancelled;

/* Negative thread ID means no worker. The event flag outlives the thread. */
static SceUID thread = -1;
static SceUID events;

/**
 * @brief Group directories before files and compare names ignoring case.
 * @param a First MusicEntry supplied by qsort.
 * @param b Second MusicEntry supplied by qsort.
 * @return Negative for left first, positive for right first, zero for a tie.
 */
static int compare_entries(const void *a, const void *b) {
    /* Convert the generic sort pointers back to rows. Subtracting in
     * reverse order puts a directory (1) before a track (0). */
    const MusicEntry *left = a, *right = b;
    if (left->folder != right->folder) return right->folder - left->folder;
    return strcasecmp(left->name, right->name);
}

/**
 * @brief Build a listing and its playable suffix in one bounded pass.
 * @param folder Unpublished buffer owned by this job until DONE.
 */
static void scan_folder(MusicFolder *folder) {
    /* Reset only the header. Old names beyond count are never exposed. */
    folder->count = folder->directories = folder->truncated = 0;
    folder->notice = NULL;
    strcpy(folder->path, active_path);

    /* Only the device root may fall back to the app's MUSIC folder.
     * Save the path that worked so later opens and Circle use that root. */
    int dir = sceIoDopen(folder->path);
    if (dir < 0 && !strcmp(folder->path, "ms0:/MUSIC")) {
        dir = sceIoDopen("MUSIC");
        if (dir >= 0) strcpy(folder->path, "MUSIC");
    }
    if (dir < 0) {
        folder->notice = "Cannot open this folder.";
        return;
    }

    /* Stop between reads, including while skipping unrelated files.
     * A negative read retains the partial list and reports a warning. */
    SceIoDirent item = {0};
    while (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
        int read = sceIoDread(dir, &item);
        if (read < 0) folder->notice = "Folder read failed.";
        if (read <= 0) break;
        /* Ignore dot entries. Terminate the reusable SDK name before
         * searching for the last extension. A directory needs no suffix. */
        item.d_name[sizeof(item.d_name) - 1] = 0;
        if (item.d_name[0] == '.') continue;
        int directory = FIO_S_ISDIR(item.d_stat.st_mode) || FIO_SO_ISDIR(item.d_stat.st_attr);
        const char *ext = strrchr(item.d_name, '.');
        if (!directory && (!ext || strcasecmp(ext, ".mp3"))) continue;

        /* The first additional match sets the plus sign without a write
         * past row 127. Count directories now to avoid a second pass. */
        if (folder->count == FOLDER_CAPACITY) {
            folder->truncated = 1;
            break;
        }
        MusicEntry *entry = &folder->entries[folder->count++];
        entry->folder = directory;
        folder->directories += directory;
        memcpy(entry->name, item.d_name, sizeof(entry->name));
        entry->name[sizeof(entry->name) - 1] = 0;
    }
    /* Always close, even on cancellation. Sorting a discarded list
     * would delay the replacement without changing anything on screen. */
    sceIoDclose(dir);
    if (!atomic_load_explicit(&cancelled, memory_order_relaxed)) {
        qsort(folder->entries, folder->count, sizeof(MusicEntry), compare_entries);
    }
}

/**
 * @brief Sleep until a job arrives, then publish one result or exit.
 * @param args Byte count of the optional working directory argument.
 * @param argp Kernel copy of that directory on this worker's stack.
 * @return Zero on shutdown, negative on an event wait failure.
 */
static int file_thread(SceSize args, void *argp) {
    /* PSP threads start without a working directory. Restore the launch
     * directory for demo and MUSIC. Device paths also work without it. */
    if (args) sceIoChdir(argp);
    for (;;) {
        /* Clearing just the requested bits leaves DONE for main. Shutdown
         * wins if a request and exit arrived before our next time slice. */
        u32 bits;
        if (sceKernelWaitEventFlag(events, FILE_WORK | FILE_QUIT,
                PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, &bits, NULL) < 0) return -1;
        if (bits & FILE_QUIT) return 0;

        if (result.folder) {
            scan_folder(result.folder);
        } else {
            /* A track request always ends in /filename. Copy the prefix
             * to local storage so the full path stays intact for fopen. */
            char folder[MUSIC_PATH_SIZE];
            size_t length = strrchr(active_path, '/') - active_path;
            memcpy(folder, active_path, length);
            folder[length] = 0;
            result.opened = track_info_load(&result.track, folder, active_path);
        }
        /* Even a cancelled job returns ownership before another starts. */
        sceKernelSetEventFlag(events, FILE_DONE);
    }
}

/**
 * @brief Create one low-priority worker and its reusable event flag.
 * @return 1 if running, 0 after rolling back failed initialization.
 */
int file_worker_start(void) {
    /* Main checks DONE while the worker waits for WORK on the same flag. */
    events = sceKernelCreateEventFlag("psplayer_files", PSP_EVENT_WAITMULTIPLE, 0, NULL);
    if (events < 0) return 0;
    /* Priority 48 yields to UI (32) and audio (24). Allow 64 KiB for
     * library calls including the existing JPEG and PNG loader. */
    thread = sceKernelCreateThread("psplayer_files", file_thread, 48,
                                   64 * 1024, PSP_THREAD_ATTR_USER, NULL);
    char cwd[MUSIC_PATH_SIZE];
    SceSize bytes = getcwd(cwd, sizeof(cwd)) ? strlen(cwd) + 1 : 0;
    if (thread >= 0 && sceKernelStartThread(thread, bytes, bytes ? cwd : NULL) >= 0) return 1;
    /* A failed start can leave a dormant thread with a valid ID. */
    if (thread >= 0) sceKernelDeleteThread(thread);
    thread = -1;
    sceKernelDeleteEventFlag(events);
    return 0;
}

/**
 * @brief Withdraw a pending scan and invalidate an in-flight scan.
 */
void file_worker_cancel_scan(void) {
    /* A track result belongs to the selection even after leaving Files. */
    pending_folder = NULL;
    if (active == FILE_SCAN) atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
}

/**
 * @brief Replace the waiting scan without writing into an active buffer.
 * @param target Unpinned static listing to fill when the slot is free.
 * @param path Borrowed directory path, including any device prefix.
 * @return 1 for a queued scan, 0 when the worker or path is unavailable.
 */
int file_worker_scan(MusicFolder *target, const char *path) {
    file_worker_cancel_scan();
    if (thread < 0 || strlen(path) >= sizeof(scan_path)) return 0;
    /* On rapid Back presses the next destination may equal the current
     * one. Only the UI's waiting path is safe to change at this point. */
    pending_folder = target;
    strcpy(scan_path, path);
    return 1;
}

/**
 * @brief Keep only the latest track request and invalidate older metadata.
 * @param path Terminated path borrowed until this function returns.
 */
void file_worker_track(const char *path) {
    /* A rejected path must also prevent stale tags from reappearing. */
    if (active == FILE_TRACK) atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    track_path[0] = 0;
    const char *slash = strrchr(path, '/');
    if (thread < 0 || !slash || slash - path >= (int)MUSIC_PATH_SIZE ||
        strlen(path) >= sizeof(track_path)) return;
    strcpy(track_path, path);
}

/**
 * @brief Return accepted work or give the next request to the worker.
 * @return Borrowed completed result until the next poll, otherwise NULL.
 */
const FileResult *file_worker_poll(void) {
    if (thread < 0) return NULL;
    if (active != FILE_IDLE) {
        /* Never read a partially written result. Even a job completed
         * before this frame can be superseded by this frame's input. */
        if (sceKernelPollEventFlag(events, FILE_DONE,
                PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, NULL) < 0) return NULL;
        active = FILE_IDLE;
        if (!atomic_load_explicit(&cancelled, memory_order_relaxed)) return &result;
    }

    /* Prefer a waiting directory so navigation stays responsive. The
     * independent track slot survives until a later poll can serve it. */
    if (pending_folder) {
        active = FILE_SCAN;
        result.folder = pending_folder;
        pending_folder = NULL;
        strcpy(active_path, scan_path);
    } else if (track_path[0]) {
        active = FILE_TRACK;
        result.folder = NULL;
        strcpy(active_path, track_path);
        track_path[0] = 0;
    } else {
        /* No pending work means no kernel call while idle. */
        return NULL;
    }
    atomic_store_explicit(&cancelled, 0, memory_order_relaxed);
    sceKernelSetEventFlag(events, FILE_WORK);
    return NULL;
}

/**
 * @brief Stop accepting work and allow the active file call time to finish.
 */
void file_worker_shutdown(void) {
    if (thread < 0) return;
    /* Interrupt enumeration at the next row or wake the sleeping worker.
     * An in-progress library call may need to finish before observing QUIT. */
    atomic_store_explicit(&cancelled, 1, memory_order_relaxed);
    sceKernelSetEventFlag(events, FILE_QUIT);
    /* A stalled device must not prevent exit indefinitely. Leave resources
     * still in use to process teardown after the half-second deadline. */
    SceUInt timeout = 500000;
    if (sceKernelWaitThreadEnd(thread, &timeout) < 0) return;
    sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
    thread = -1;
}
