/**
 * @file folder_queue.c
 * Shuffle changes only the private order. If song B is playing, it
 * becomes song 1 without reopening the audio channel. On a natural
 * ending, Repeat song keeps this row and Repeat playlist wraps at the end.
 *
 * @brief Remember which songs belong together when the listener browses
 *        elsewhere.
 *
 * When Ready or paused on song 2, Right selects song 3 in silence.
 * Only the file worker reads its labels and cover. Cross can then start
 * song 3 at zero. At the end of the list even a pause keeps its place.
 *
 * Unsupported rows still count. Going from song 4 past four of them
 * lands on song 9. Browse and Now Playing agree on the number.
 * Start song 2 in Piano and browse Jazz. Back in Now Playing, Right starts
 * song 3 in Piano. We keep the list that supplied song 2 and let Files reuse a
 * second list for Jazz. Only choosing a song in Jazz changes which list we
 * protect. Adding to Now Playing takes a private copy of these rows
 * on the first edit. The source folder or saved mix retains its order. After the last song
 * ends, main releases the order unless a repeat mode keeps it alive.
 *
 * order is the address of the list we are playing. app_state.queue holds
 * just the two numbers you see on screen, such as 2/8. To see how these
 * numbers identify a filename, start at folder_queue_start() and follow
 * play_track(). Within a folder, keep the last complete set of song
 * details on screen until the file thread sends the new set. Choosing a
 * different folder releases the old cover before its pixels can change.
 */
#ifndef _POSIX_C_SOURCE
/* Keep the shuffle seed local to this call even in strict C builds. */
#define _POSIX_C_SOURCE 200809L
#endif
#include "folder_queue.h"
#include "audio_format.h"
#include "mp3_player.h"
#include "files/file_worker.h"
#include "state/app_state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Each MusicFolder already contains exactly the names we would put in a
 * playlist. Keep three of them so we can read the playing list and fill a
 * different one at the same time. order tells us which one to protect. */
/* A single album works without any allocation. Borrow additional slots
 * from the player heap only when another reader actually needs one.
 * All slots stay valid until player shutdown, including while paused. */
static MusicFolder initial;
static MusicFolder *folders[3] = {&initial};
static const MusicFolder *order;
/* Allocate this fourth slot only when an album order changes. Normal
 * scans never borrow it. Keep the allocation for reuse until shutdown. */
static MusicFolder *personal;

/* These choices control the picture and labels independently of sound.
 * A silent skip needs the same cover as a playing skip. */
enum track_change {
    REPLAY_TRACK,   /* Keep the current details without requesting them again. */
    SAME_FOLDER,    /* Keep them until main receives the next complete set. */
    NEW_FOLDER      /* Release the old picture and show the new filename. */
};

/* Each array size already includes one final zero. Joining a directory
 * and a name replaces the directory's zero with a slash. The filename
 * still supplies the final zero. _Static_assert stops compilation if the
 * destination ever becomes too small. */
_Static_assert(MP3_PATH_SIZE >= MUSIC_PATH_SIZE + TRACK_NAME_SIZE,
               "The player must accept the longest queue path");

/**
 * @brief Find the album or mix behind Now Playing, even after Stop.
 *
 * On the main thread, use this list together with app_state.queue.position.
 * If the first and third lines of a mix name Dawn, position 3 identifies
 * the second copy. Looking up Dawn by filename would lose that distinction.
 * The list stays protected while it supplies playback. A tab keeping it
 * open after a song change must pass it to folder_queue_scan_target()
 * when the other tab opens a folder.
 * @return Borrowed rows, or NULL before a song is selected or restored, or after the final song.
 */
const MusicFolder *folder_queue_current(void) {
    /* Stop closes the decoder but leaves the song number intact. A
     * zero position means there is no song for the shortcut to open. */
    return app_state.queue.position ? order : NULL;
}

/**
 * @brief Find writable rows while the other tab and playback keep theirs.
 *
 * With Jazz playing and Browse open on Piano, opening a mix requires a
 * third slot. If Browse is already showing Jazz, only one slot is busy.
 * Call before each scan and wait for the file worker to finish writing.
 * @param other List retained by the other tab, or NULL at startup.
 * @return A reusable slot, or NULL on allocation failure.
 */
MusicFolder *folder_queue_scan_target(const MusicFolder *other) {
    /* At most two slots are reserved. Stop at the first free address. */
    for (int i = 0; i < 3; ++i) {
        /* Allocate only on the first visit. A failed allocation gives
         * the caller NULL and leaves every existing reader untouched. */
        if (!folders[i]) folders[i] = calloc(1, sizeof(*folders[i]));
        /* Neither reader can see changes made to this list. */
        if (!folders[i] || (order != folders[i] && other != folders[i])) return folders[i];
    }
    /* Defensive failure if a later change reduces the number of slots. */
    return NULL;
}

/**
 * @brief Make the startup demo look like an ordinary one-song folder.
 *
 * The worker already opened demo/track.mp3 and read its details. Fill row
 * zero with that name, then set the listener's position to 1 of 1. Nothing
 * calls the audio thread yet. That is why Ready is silent until Cross.
 *
 * @param info Demo details from the file thread. Copy them before polling again.
 */
void folder_queue_prepare_demo(const TrackInfo *info) {
    /* This is the first list we create. C set the unused fields of these
     * long-lived arrays to zero before main() ran. In particular there
     * are no directory rows before this one song. */
    MusicFolder *demo = folders[0];
    strcpy(demo->path, "demo");
    strcpy(demo->entries[0].name, "track.mp3");
    demo->count = 1;
    order = demo;
    app_state.track = *info;
    app_state.queue = (QueueSelection){.position = 1, .count = 1};
}

/**
 * @brief Copy the exact filename of the song in Now Playing.
 *
 * With two folder rows before the songs, song 2 lives at row 3.
 * Use the list that started playback even if Browse now shows Jazz.
 * Both the audio request and the exit bookmark use this calculation.
 *
 * @param[out] path Caller storage for MP3_PATH_SIZE bytes, empty without a song.
 */
void folder_queue_path(char *path) {
    /* An empty string lets the caller skip saving a first launch. */
    if (!order || !app_state.queue.position) {
        path[0] = 0;
        return;
    }
    /* Each name already has room for a terminating zero. Joining two
     * names replaces the first zero with the slash. The size assertion
     * above guarantees room for the second zero at the end. */
    int index = order->directories + app_state.queue.position - 1;
    snprintf(path, MP3_PATH_SIZE, "%s/%s", order->parents[index] ? order->parents[index] : order->path,
             order->entries[index].name);
}

/**
 * @brief Ask for the selected song's title and cover without starting sound.
 *
 * Right from track 7 to 8 needs fresh tags even when the speakers are
 * silent. Keep the cover if both songs belong to the same folder. In a
 * mixed playlist the next folder may reuse that picture's memory, so
 * release the old reference before giving the file worker another turn.
 * @param path Borrowed full filename. The worker copies it during this call.
 * @param change SAME_FOLDER to keep the cover or NEW_FOLDER to release it.
 */
static void request_details(const char *path, enum track_change change) {
    /* This call only saves the path. Main will hand it to the worker
     * later in file_worker_poll(), after we have decided what to show. */
    int queued = file_worker_track(path);
    /* Release the picture before a different folder can reuse its pixels.
     * A rejected request also needs the filename now because no reply can
     * replace the old title. Otherwise keep the whole record together. */
    if (change == NEW_FOLDER || !queued) {
        /* The album is the directory containing the song. A playlist
         * file may live in another folder entirely. */
        int row = order->directories + app_state.queue.position - 1;
        track_info_defaults(&app_state.track, order->parents[row] ? order->parents[row] : order->path, path);
    }
}

/**
 * @brief Look up the chosen filename and ask the audio thread to play it.
 *
 * Suppose rows 0 and 1 are folders. Song 1 is row 2 and song 3 is row 4. We
 * add the two folders and subtract one because the display counts songs from
 * one. Now we can join that row's name to the saved directory.
 *
 * When moving from song 2 to 3, start the sound request immediately.
 * The file thread builds song 3's labels separately. Leave song 2's
 * labels together until main replaces them in one assignment. Otherwise
 * the listener briefly sees a filename and "Unknown artist" between
 * two perfectly good titles.
 *
 * @param change Whether we are replaying, staying in this folder or leaving it.
 */
static void play_track(enum track_change change) {
    /* With two folders before the music, selecting the second song
     * gives index = 2 + 2 - 1 = 3. Both workers need the same name.
     *
     *   row in order      0        1        2        3        4
     *                   [Live]  [Bonus]  [A.mp3]  [B.mp3]  [C.mp3]
     *   song number                         1        2        3
     *                                                ↓
     *                                      folder/B.mp3
     *                                    ↙              ↘
     *                          audio request           file request
     *                          play samples            read tags and art
     *
     * On replay we only take the left path. Browsing another folder
     * can change the highlighted row without changing this list. */
    /* Both requests copy this temporary name before the call ends. */
    char path[MP3_PATH_SIZE];
    folder_queue_path(path);
    /* New requests always start at 00:00. Ordinary Pause keeps the live
     * worker, so resuming it never comes through this path. */
    mp3_play(path, 0);

    /* Replay needs no second read. An outstanding reply for this same
     * selection can still arrive after Stop and Cross. */
    if (change == REPLAY_TRACK) return;

    request_details(path, change);
}

/**
 * @brief Play the selected song, starting at zero on every attempt.
 *
 * Stop leaves the position unchanged, so Cross can use the same name again.
 * Pass REPLAY_TRACK to keep the current title and cover. Position
 * zero is different. It means there is no song to replay.
 */
void folder_queue_play(void) {
    /* Position zero means no selection. Avoid indexing before row zero. */
    if (app_state.queue.position == 0) return;
    play_track(REPLAY_TRACK);
}

/**
 * @brief Recognize the same file after the listener leaves and reopens an album.
 *
 * Two versions of Kaizin can have the same row number and filename.
 * Check the folder first, then compare the complete names including the
 * extension. A fresh scan can place a song at a different row in memory.
 *
 * @param folder Borrowed completed listing, or NULL while waiting.
 * @param selected Zero-based highlighted row, including any directories.
 * @return 1 for the song in the queue, 0 for a different or missing row.
 */
int folder_queue_matches(const MusicFolder *folder, int selected) {
    /* The queue uses one-based song numbers. Zero means no selection,
     * so subtracting one would address memory before the first song. */
    if (!order || !app_state.queue.position || !folder) return 0;
    /* Skip folders and out-of-range rows before reading a filename. */
    if (selected < folder->directories || selected >= folder->count) return 0;
    /* Two directories before song 1 put it at index 2 + 1 - 1 = 2.
     * A zero from strcmp means all the bytes match. Neither listing
     * changes ownership and the audio worker keeps its current block. */
    int current = order->directories + app_state.queue.position - 1;
    /* A repeated track in a mix still has a distinct Next song. Starting
     * the same track from Browse must also switch to album order. */
    if (folder->kind == CUSTOM_LIST || order->kind == CUSTOM_LIST ||
        folder->kind == RAM_QUEUE || order->kind == RAM_QUEUE) {
        /* Two saved orders can both put 01.mp3 first after a replacement.
         * Compare the real parent too, so a different artist starts playing. */
        const char *a = order->parents[current] ? order->parents[current] : order->path;
        const char *b = folder->parents[selected] ? folder->parents[selected] : folder->path;
        return current == selected && !strcmp(order->path, folder->path) &&
               !strcmp(a, b) && !strcmp(order->entries[current].name, folder->entries[selected].name);
    }
    return !strcmp(order->path, folder->path) &&
           !strcmp(order->entries[current].name, folder->entries[selected].name);
}

/**
 * @brief Make the selected row the current song and keep its folder for
 *        playback.
 *
 * In a list with two folders and five songs, tapping row 4 selects song 3 of
 * 5. We keep the address of the entire list. Copying just the chosen name
 * would leave us without the other four songs when it is time to skip.
 *
 * @param folder A player-owned scan slot or private order.
 * @param selected Zero-based row in the full listing.
 * @return 1 on acceptance, 0 without disturbing the previous selection.
 */
int folder_queue_select(const MusicFolder *folder, int selected) {
    /* Only our three scan slots and the private order live as long as the player. A temporary list
     * created inside another function could disappear on return. Refuse
     * to save any other address. */
    if (!folder || (folder != folders[0] && folder != folders[1] && folder != folders[2] && folder != personal)) return 0;
    /* Reject malformed counts, directory rows and positions beyond the
     * last file before changing which list supplies the music. */
    if (folder->directories < 0 || folder->count > FOLDER_CAPACITY ||
        selected < folder->directories || selected >= folder->count) return 0;

    /* Refuse a known unsupported bookmark before replacing a good
     * queue. The bounds check above must happen before reading this row. */
    if (folder->entries[selected].format == AUDIO_UNSUPPORTED) return 0;
    /* Save the list by address. The expression (QueueSelection){...}
     * builds both display numbers together. Removing the folder rows
     * gives the number of songs. Add one to the position because the
     * listener starts counting at one. */
    /* A selection inside the same order keeps its loop. Starting a
     * different album or mix must not inherit the old queue's repeat. */
    if (order != folder) app_state.repeat = REPEAT_OFF;
    order = folder;
    app_state.queue = (QueueSelection){
        .position = selected - folder->directories + 1,
        .count = folder->count - folder->directories
    };
    /* The caller chooses whether to play now or restore silently. */
    return 1;
}

/**
 * @brief Play the row the listener confirmed in Browse.
 *
 * A restored selection uses the same row calculation but stays quiet.
 * Only a deliberate press takes this path and starts the audio worker.
 *
 * @param folder Completed listing from Browse.
 * @param selected Row counting from zero, including directories.
 * @return 1 for a queued song, 0 if the old song should continue.
 */
int folder_queue_start(const MusicFolder *folder, int selected) {
    /* Keep the old address across selection so we can compare the two
     * album names after the new address passes the ownership checks. */
    const MusicFolder *previous = order;
    /* Save the old row before selection changes the shared position. */
    int old = previous && app_state.queue.position
              ? previous->directories + app_state.queue.position - 1 : 0;
    /* Nothing changes if the highlighted row cannot start a queue. */
    if (!folder_queue_select(folder, selected)) return 0;
    /* Reopening Piano can put the same folder in the other list. Compare
     * paths after choosing the new order. The first selection has no previous
     * list, so && skips the comparison and we start a new folder. */
    /* Compare the real album paths even when both rows came from one mix. */
    enum track_change change = previous && !strcmp(
        previous->parents[old] ? previous->parents[old] : previous->path,
        folder->parents[selected] ? folder->parents[selected] : folder->path)
        ? SAME_FOLDER : NEW_FOLDER;

    play_track(change);
    /* The request was queued. Sound starts asynchronously, so this value
     * only confirms the selection. */
    return 1;
}

/**
 * @brief Move to the previous or next song if it exists.
 *
 * From Ready or Pause, move silently. A valid move leaves the next
 * song ready at zero. Wait to close a paused song until we know there
 * is a next row, so a blocked tap still lets Cross resume at its old time.
 * Calculate the proposed song number before changing anything. At 8 of 8,
 * adding one gives 9. A manual Right leaves the selection at 8 of 8.
 * After a natural end, Repeat playlist wraps from 8 to 1. Repeat song
 * starts 8 again, keeping its cover and metadata. Main clears the
 * selection only when no track follows and repeat is off.
 *
 * @param direction Signed step of -1 for previous or 1 for next.
 * @return One if the selection or playback changes, zero at a manual
 *         boundary, without a selection or for an invalid step.
 */
int folder_queue_skip(int direction) {
    /* No current row means there is no previous path or cover to compare.
     * Accept only single steps from the D-pad or the end of a song. */
    if (!order || !app_state.queue.position || (direction != -1 && direction != 1)) return 0;
    PlaybackState state = mp3_state(); /* Keep the intent from before a possible Stop. */
    /* Calculate next locally. Assigning it straight to app_state would
     * let an invalid move put 0 or count + 1 on screen. */
    int previous = app_state.queue.position;
    int next = previous + direction;
    /* Only a clean end can loop. Never turn a decoder failure or a
     * manual skip into another attempt at the same broken song. */
    if (direction == 1 && state == PLAYBACK_FINISHED) {
        /* Replaying row 2 of A, B, B keeps the first B selected. Reuse
         * its tags and cover while restarting at 00:00. */
        if (app_state.repeat == REPEAT_ONE && previous > 0) {
            folder_queue_play();
            /* Main now has a successor and must keep the queue alive. */
            return 1;
        }
    }
    /* A skipped row still has its original song number. Try each song
     * at most once so a repeating list with no playable rows can end.
     * Use only the worker's published results. No file opens on input. */
    int wrap = state == PLAYBACK_FINISHED && direction == 1 &&
               app_state.repeat == REPEAT_PLAYLIST;
    int remaining = app_state.queue.count;
    while (remaining > 0) {
        /* Only a natural end may loop past the last unsupported row. */
        if (wrap && next > app_state.queue.count) next = 1;
        /* A manual move past either end leaves the current song alone. */
        if (next < 1 || next > app_state.queue.count) return 0;
        /* The first usable candidate wins. Add back any folder rows
         * because position 1 refers to the first song, not the first folder. */
        if (order->entries[order->directories + next - 1].format != AUDIO_UNSUPPORTED) break;
        next += direction;
        --remaining;
    }
    /* No candidate survived one complete pass. Main can clear the queue. */
    if (!remaining) return 0;

    /* Move playback without moving either tab’s highlight. */
    app_state.queue.position = next;
    /* A mix can cross into another album. Release the old texture
     * before the worker replaces its colors. A normal folder never crosses. */
    int row = order->directories + next - 1;
    /* On a wrap the old row is the final song, not row minus one.
     * Keep its real index so a mixed queue can reload the correct cover. */
    int old = order->directories + previous - 1;
    int changed = (order->kind == CUSTOM_LIST || order->kind == RAM_QUEUE) &&
                  strcmp(order->parents[row], order->parents[old]);
    enum track_change change = changed ? NEW_FOLDER : SAME_FOLDER;
    /* Ready has no sound to replace. Pause still owns the old song.
     * Stop releases it asynchronously and makes Cross start the selected
     * file at zero instead of resuming the previous recording. */
    if (state == PLAYBACK_IDLE || state == PLAYBACK_PAUSED) {
        /* Repeated taps in Ready need no further audio commands. */
        if (state == PLAYBACK_PAUSED) mp3_stop();
        char path[MP3_PATH_SIZE]; /* The file request copies this local name. */
        folder_queue_path(path);
        request_details(path, change);
    } else {
        /* Continue an active play request or advance after a natural end. */
        play_track(change);
    }
    /* Main can redraw the new position now, even if its tags are still
     * loading. */
    return 1;
}

/**
 * @brief Leave Now Playing empty when the last song runs out.
 *
 * Use this at the natural end or when removing the playing final row. Stop still
 * needs these rows for replay. Release the queue's claim on the list
 * without erasing its entries, since Browse can still be reading them.
 * The tabs protect their own open lists when asking for more rows.
 */
void folder_queue_clear(void) {
    /* With no order or song number, Play cannot reuse the old filename.
     * A zeroed TrackInfo drops our borrowed cover and empties every
     * label. The file worker continues to own the actual pixels. */
    order = NULL;
    app_state.repeat = REPEAT_OFF; /* An empty player has nothing to repeat. */
    app_state.queue = (QueueSelection){0};
    app_state.track = (TrackInfo){0};
}

/**
 * @brief Give an album its own editable order without changing its rows.
 *
 * Browse might show Live/ followed by A and B. If B is playing it is
 * already song 2. Copy only A and B into slots 0 and 1 and leave that
 * number alone. Each copy needs its real directory because a later C
 * can come from a different album. Reuse this private space for edits.
 * @return One for an editable queue, zero on low RAM, or no queue.
 */
static int private_order(void) {
    /* The last song may have ended while the destination menu was open. */
    if (!order) return 0;
    /* A second edit already has the correct private order. */
    if (order == personal) return 1;
    /* A restored snapshot may still be receiving badge reads. Copy
     * from its visible rows instead of changing a worker's list size. */
    if (!personal) personal = calloc(1, sizeof(*personal));
    /* A failed allocation leaves playback on the original order. */
    if (!personal) return 0;
    /* Retire each parent left by an earlier edited queue. A failed
     * copy below also leaves an exact count for this cleanup. */
    for (int i = 0; i < personal->count; ++i) free(personal->parents[i]);
    personal->count = 0;
    personal->kind = RAM_QUEUE;
    strcpy(personal->path, order->path);
    /* Each source song fills the next free slot. Skip directory rows
     * and stop before the first unused entry in the original list. */
    for (int i = order->directories; i < order->count; ++i) {
        const char *parent = order->parents[i] ? order->parents[i] : order->path;
        int row = personal->count;
        personal->parents[row] = malloc(strlen(parent) + 1);
        /* Publish nothing until every song can be replayed by full path. */
        if (!personal->parents[row]) return 0;
        strcpy(personal->parents[row], parent);
        personal->entries[row] = order->entries[i];
        ++personal->count;
    }
    /* The same position now points at the same file in private storage. */
    order = personal;
    return 1;
}

/**
 * @brief Add one highlighted song to an album queue in RAM.
 *
 * A folder supplies the original order but never receives a playlist
 * file. Reserve the new parent before switching lists. That way an
 * unsuccessful addition leaves both the original album and cursor intact.
 * @param path Full local name, including the slash before the filename.
 * @param entry Captured song name and badges, copied before returning.
 * @return 1 on success, -3 when full, -1 if the copy could not be made.
 */
int folder_queue_add_local(const char *path, const MusicEntry *entry) {
    /* Count songs only. A folder row never uses an editable slot. */
    if (app_state.queue.count >= FOLDER_CAPACITY) return -3;
    size_t length = strrchr(path, '/') - path;
    char *parent = malloc(length + 1);
    /* Release the proposed path on any failure, including the first
     * private copy. There is no worker or card write to wait for. */
    if (!parent || !private_order()) {
        free(parent);
        return -1;
    }
    memcpy(parent, path, length);
    parent[length] = 0;
    int row = personal->count;
    personal->parents[row] = parent;
    personal->entries[row] = *entry;
    app_state.queue.count = ++personal->count;
    /* Only the upper limit changed. Neither Play nor Next has run. */
    return 1;
}

/**
 * @brief Put a complete folder or mix after the current last song.
 *
 * With two songs playing and three incoming, slots 2 through 4 will
 * belong to the private order. Prepare every directory string before
 * publishing even the first song. If memory runs short, the caller
 * can free the entire incoming group and the listener still sees two.
 * @param group Temporary rows from the worker. Success takes their parent strings.
 * @return One after transfer, -3 for lack of slots, -1 for memory or no queue.
 */
int folder_queue_extend(MusicFolder *group) {
    /* Reject an oversized group before reserving any directory names. */
    if (group->count > FOLDER_CAPACITY - app_state.queue.count) return -3;
    /* Albums share a directory. Give each song its own copy so it
     * can move independently. Mix rows already own their parents. */
    for (int i = 0; i < group->count; ++i) {
        /* Keep the real directory for songs that came from a mix. */
        if (group->parents[i]) continue;
        size_t bytes = strlen(group->path) + 1; /* Include the final zero. */
        group->parents[i] = malloc(bytes);
        /* Caller releases earlier allocations too on failure. */
        if (!group->parents[i]) return -1;
        memcpy(group->parents[i], group->path, bytes);
    }
    /* Playback can finish while the worker reads the group. */
    if (!private_order()) return -1;
    /* All storage is ready. Each pass transfers one song in order and
     * clears the old pointer so cleanup cannot free a live directory. */
    for (int i = 0; i < group->count; ++i) {
        int row = personal->count++;
        personal->entries[row] = group->entries[i];
        personal->parents[row] = group->parents[i];
        group->parents[i] = NULL;
    }
    app_state.queue.count = personal->count;
    /* Neither the current position nor the decoder changed. */
    return 1;
}

/**
 * @brief Remove one occurrence, keeping the correct song on the speakers.
 *
 * In A, B, A with B playing, removing the first A changes the display
 * to 1 of 2 but leaves the audio clock alone. Removing B moves the last
 * A into its slot and starts that song. Removing a playing final song
 * tells the menu to run the player's ordinary end-of-queue cleanup.
 * @param row Zero-based song index, excluding directories.
 * @return One for an edit, two for end of queue, zero on failure.
 */
int folder_queue_remove(int row) {
    int current = app_state.queue.position - 1; /* Display numbers start at one. */
    /* The player may have reached the end while the menu was open. */
    if (!order || row < 0 || row >= app_state.queue.count) return 0;
    /* Without a successor the caller stops sound and releases the order. */
    if (row == current && row + 1 == app_state.queue.count) return 2;
    /* A failed private copy must leave the full original order intact. */
    if (!private_order()) return 0;
    int tail = personal->count - row - 1; /* Rows following the chosen song. */
    int changed = row == current && strcmp(personal->parents[row], personal->parents[row + 1]);
    free(personal->parents[row]); /* Only this occurrence loses its path. */
    /* Shift each later song one slot left along with its real album.
     * Clear the unused pointer so only the new slot owns the string. */
    for (int i = row; i < row + tail; ++i) {
        personal->parents[i] = personal->parents[i + 1];
        personal->entries[i] = personal->entries[i + 1];
    }
    app_state.queue.count = --personal->count;
    personal->parents[personal->count] = NULL;
    /* Earlier removals move the same playing occurrence one row up. */
    if (row < current) --app_state.queue.position;
    /* Later removals leave the decoder alone. Only the current row
     * needs a new request, always from the start of the successor. */
    if (row == current) {
        play_track(changed ? NEW_FOLDER : SAME_FOLDER);
    }
    /* Main can now redraw using the new count and position. */
    return 1;
}

/**
 * @brief Exchange two songs together with their directory names.
 *
 * Two albums can each have a song called 01.mp3. Moving only the name
 * would play the wrong recording. The parent pointers trade owners
 * along with the entries, so each directory will still be freed once.
 * @param a First zero-based row of the private queue.
 * @param b Second valid row. Exchanging a row with itself is harmless.
 */
static void swap_songs(int a, int b) {
    MusicEntry entry = personal->entries[a]; /* Name and badges travel together. */
    char *parent = personal->parents[a]; /* Hold on to A before B takes its place. */
    personal->entries[a] = personal->entries[b];
    personal->parents[a] = personal->parents[b];
    personal->entries[b] = entry;
    personal->parents[b] = parent;
}

/**
 * @brief Put the current occurrence first and randomize the rest in RAM.
 *
 * For A, B, C, D with C paused, first make C, B, A, D. Fill the last
 * slot from positions 1 through 3 in C, then slot 2 from 1 through 2.
 * This is the Fisher-Yates shuffle. Row zero stays out of every draw.
 * The decoder already has its own filename, so its clock keeps running.
 * @param seed Low bits of the button press time, local to this shuffle.
 * @return One when the order is ready, zero if the queue ended or could not be copied.
 */
int folder_queue_shuffle(unsigned int seed) {
    /* Do not touch an album or its highlight if a private copy fails. */
    if (!order || !private_order()) return 0;
    int current = app_state.queue.position - 1; /* Position 3 means row 2. */
    swap_songs(0, current);
    app_state.queue.position = 1;
    /* Each pass fixes one more tail row. A single remaining song has
     * only one possible slot. With one or two songs no draw is needed. */
    for (int i = personal->count - 1; i > 1; --i) {
        /* Remainders 0 through i-1 become rows 1 through i. */
        int other = 1 + rand_r(&seed) % i;
        swap_songs(i, other);
    }
    /* Keep the cover and the live playback or pause state intact. */
    return 1;
}
