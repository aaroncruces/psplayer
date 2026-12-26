/**
 * @file folder_queue.c
 * @brief Remember which songs belong together when the listener browses
 *        elsewhere.
 *
 * Start song 2 in Piano and open the Jazz folder. Right should play song 3
 * in Piano. We keep the list that supplied song 2 and let Files reuse a
 * second list for Jazz. Only choosing a song in Jazz changes which list we
 * protect.
 *
 * order is the address of the list we are playing. app_state.queue holds
 * just the two numbers you see on screen, such as 2/8. To see how these
 * numbers identify a filename, start at folder_queue_start() and follow
 * play_track(). Within a folder, keep the last complete set of song
 * details on screen until the file thread sends the new set. Choosing a
 * different folder releases the old cover before its pixels can change.
 */
#include "folder_queue.h"
#include "mp3_player.h"
#include "files/file_worker.h"
#include "state/app_state.h"

#include <stdio.h>
#include <string.h>

/* Each MusicFolder already contains exactly the names we would put in a
 * playlist. Keep two of them so we can read the playing list and fill a
 * different one at the same time. order tells us which one to protect. */
static MusicFolder folders[2];
static const MusicFolder *order;

/* These three actions all start sound. They differ in what the listener
 * should see while the new song opens. */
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
 * @brief Choose the list that is safe to overwrite with new filenames.
 *
 * The two arrays have different addresses even when their contents look
 * identical. If order points at the first, return the second. In every other
 * case, including startup when no song is selected, we can use the first.
 *
 * @return Static storage that does not contain the selected tracks.
 */
MusicFolder *folder_queue_scan_target(void) {
    /* The & gives the address of the first list. The question mark asks
     * whether the player is using that address. Choose the other one if
     * it is. */
    return order == &folders[0] ? &folders[1] : &folders[0];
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
    MusicFolder *demo = &folders[0];
    strcpy(demo->path, "demo");
    strcpy(demo->entries[0].name, "track.mp3");
    demo->count = 1;
    order = demo;
    app_state.track = *info;
    app_state.queue = (QueueSelection){.position = 1, .count = 1};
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
    /* Convert the song number to a row only here, when we need a
     * filename. The arrow reads the directories field in the list that
     * order points to. */
    int index = order->directories + app_state.queue.position - 1;
    char path[MP3_PATH_SIZE];
    /* The two %s parts insert the folder and filename on either side of a
     * slash. path disappears when this function returns, so both requests
     * must save their own copies. */
    snprintf(path, sizeof(path), "%s/%s", order->path, order->entries[index].name);
    mp3_play(path);

    /* Replay needs no second read. An outstanding reply for this same
     * selection can still arrive after Stop and Cross. */
    if (change == REPLAY_TRACK) return;

    /* This call only saves the path. Main will hand it to the worker
     * later in file_worker_poll(), after we have decided what to show. */
    int queued = file_worker_track(path);
    /* Release the picture before a different folder can reuse its pixels.
     * A rejected request also needs the filename now because no reply can
     * replace the old title. Otherwise keep the whole record together. */
    if (change == NEW_FOLDER || !queued) {
        track_info_defaults(&app_state.track, order->path, path);
    }
}

/**
 * @brief Start the selected song again from the beginning.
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
 * @brief Make the selected row the current song and keep its folder for
 *        playback.
 *
 * In a list with two folders and five songs, tapping row 4 selects song 3 of
 * 5. We keep the address of the entire list. Copying just the chosen name
 * would leave us without the other four songs when it is time to skip.
 *
 * @param folder One of our two static, worker-sorted listings.
 * @param selected Zero-based row in the full listing.
 * @return 1 on acceptance, 0 without disturbing the previous selection.
 */
int folder_queue_start(const MusicFolder *folder, int selected) {
    /* Only our two lists live as long as the player. A temporary list
     * created inside another function could disappear on return. Refuse
     * to save any other address. */
    if (folder != &folders[0] && folder != &folders[1]) return 0;
    /* Reject malformed counts, directory rows and positions beyond the
     * last file before changing which list supplies the music. */
    if (folder->directories < 0 || folder->count > FOLDER_CAPACITY ||
        selected < folder->directories || selected >= folder->count) return 0;

    /* Reopening Piano can put the same folder in the other list. Compare
     * paths before replacing order. The first selection has no previous
     * list, so && skips the comparison and we start a new folder. */
    enum track_change change = order && strcmp(order->path, folder->path) == 0
        ? SAME_FOLDER : NEW_FOLDER;

    /* Save the list by address. The expression (QueueSelection){...}
     * builds both display numbers together. Removing the folder rows
     * gives the number of songs. Add one to the position because the
     * listener starts counting at one. */
    order = folder;
    app_state.queue = (QueueSelection){
        .position = selected - folder->directories + 1,
        .count = folder->count - folder->directories
    };
    play_track(change);
    /* The request was queued. Sound starts asynchronously, so this value
     * only confirms the selection. */
    return 1;
}

/**
 * @brief Move to the previous or next song if it exists.
 *
 * Calculate the proposed song number before changing anything. At 8 of 8,
 * adding one gives 9. Rejecting 9 leaves the screen at 8 of 8 and lets
 * Finished stay visible. The browser can keep highlighting an unrelated row
 * throughout.
 *
 * @param direction Signed step of -1 for previous or 1 for next.
 * @return 1 for a requested change, 0 when idle, out of bounds or given a
 *         different step.
 */
int folder_queue_skip(int direction) {
    /* Idle preserves the selection for replay. Only a single signed step
     * during non-idle playback may move it. */
    if (mp3_state() == PLAYBACK_IDLE || (direction != -1 && direction != 1)) return 0;
    /* Calculate next locally. Assigning it straight to app_state would
     * let an invalid move put 0 or count + 1 on screen. */
    int next = app_state.queue.position + direction;
    /* Track numbers run from one through count inclusive. No wrapping
     * occurs at either boundary. */
    if (next < 1 || next > app_state.queue.count) return 0;

    /* A valid neighbor always shares this folder. Start the new song
     * without moving the browser cursor or clearing the display labels. */
    app_state.queue.position = next;
    play_track(SAME_FOLDER);
    /* Main can redraw the new position now, even if its tags are still
     * loading. */
    return 1;
}
