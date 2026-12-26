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
 * play_track().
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
 * Changing songs starts a separate request for the labels and picture.
 * Replaying the same selection can keep the ones already on screen.
 *
 * @param refresh_info Nonzero on selection or skip. Replay reuses the labels.
 */
static void play_track(int refresh_info) {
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

    /* The PSP graphics chip has finished drawing the old cover. Clear the
     * screen's address for that picture before another thread changes any
     * pixels. When refresh_info is zero the song is the same, so leave
     * its details in place. */
    if (refresh_info) {
        track_info_defaults(&app_state.track, order->path, path);
        file_worker_track(path);
    }
}

/**
 * @brief Start the selected song again from the beginning.
 *
 * Stop leaves the position unchanged, so Cross can use the same name again.
 * Pass zero to play_track() to keep the current title and cover. Position
 * zero is different. It means there is no song to replay.
 */
void folder_queue_play(void) {
    /* Position zero means no selection. Avoid indexing before row zero. */
    if (app_state.queue.position == 0) return;
    play_track(0);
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

    /* Save the list by address. The expression (QueueSelection){...}
     * builds both display numbers together. Removing the folder rows
     * gives the number of songs. Add one to the position because the
     * listener starts counting at one. */
    order = folder;
    app_state.queue = (QueueSelection){
        .position = selected - folder->directories + 1,
        .count = folder->count - folder->directories
    };
    play_track(1);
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

    /* Commit only a valid neighbor. A successful skip starts playback
     * and updates the displayed track, leaving the browser cursor alone. */
    app_state.queue.position = next;
    play_track(1);
    /* Main can redraw the new position now, even if its tags are still
     * loading. */
    return 1;
}
