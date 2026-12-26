/**
 * @file
 * @brief Keep playback order independent of the browser on the UI thread.
 *
 * The queue owns the copied directory, ordered names, selected index and
 * assembled path. It requests audio from mp3_player and display data from
 * track_info. The main loop decides when a finished song should advance.
 */
#include "folder_queue.h"
#include "mp3_player.h"
#include "track_info.h"

#include <stdio.h>
#include <string.h>

/* Store the common path once. The browser reuses its own rows on every open. */
static char directory[MUSIC_PATH_SIZE];
/* Each row owns one terminated name. length counts only populated rows, so
 * a shorter replacement can ignore old bytes beyond that limit. */
static char tracks[FOLDER_CAPACITY][TRACK_NAME_SIZE];
static int length;
/* -1 means no selection. Stop releases the worker and keeps this index,
 * so Cross can replay the same selection after stopping. */
static int current = -1;

/* Keep the selected path after Stop so replay needs no browser lookup. */
static char path[MP3_PATH_SIZE];

/**
 * @brief Prepare one selection and its metadata without starting the worker.
 *        This lets the screen show Ready and 1 of 1 at startup.
 * @return 1 if the demo opened, 0 to fall back to Home.
 */
int folder_queue_prepare_demo(void) {
    /* Return before changing the queue if the file cannot be opened.
     * Missing artwork alone still allows the one-track selection. */
    if (!track_info_load("demo", "demo/track.mp3")) return 0;
    strcpy(directory, "demo");
    strcpy(tracks[0], "track.mp3");
    strcpy(path, "demo/track.mp3");
    /* The first array slot is zero, while the listener will see track one.
     * Success here means ready for input. */
    current = 0;
    length = 1;
    return 1;
}

/**
 * @brief Pass the saved path to the player for a fresh start. Ignore requests
 *        before a track is selected.
 */
void folder_queue_play(void) {
    /* Before a selection the saved path is meaningless. Index zero is a
     * valid first track, so a simple truth test would skip it. */
    if (current >= 0) mp3_play(path);
}

/**
 * @brief Select a known row, start its audio and refresh its display data.
 * @param index Valid zero-based position already checked by the caller.
 *
 * The maximum path needs 1023 directory bytes, one slash, 255 filename
 * bytes and one terminator. mp3_play copies it before this thread reads
 * the tags, allowing decoder startup and metadata loading to overlap.
 */
static void play_track(int index) {
    current = index;
    snprintf(path, sizeof(path), "%s/%s", directory, tracks[index]);
    folder_queue_play();
    track_info_load(directory, path);
}

/**
 * @brief Validate all rows before replacing the saved order and starting the
 *        selection.
 * @param folder Terminated directory path copied into queue storage.
 * @param names Borrowed array of count terminated filenames in browser order.
 * @param count Number of MP3 rows, at most FOLDER_CAPACITY.
 * @param selected Zero-based index among files only.
 * @return 1 if queued, 0 for an invalid count, index or path length. Decoder
 *         errors arrive separately.
 */
int folder_queue_start(const char *folder, const char *const names[], int count, int selected) {
    /* Reject empty or oversized lists and any selection outside the
     * proposed list. No old queue data has been overwritten yet. */
    if (count > FOLDER_CAPACITY || selected < 0 || selected >= count) return 0;
    /* Check the directory once, then each filename. The strict upper bound
     * reserves a byte for the final zero in every destination. */
    if (strlen(folder) >= MUSIC_PATH_SIZE) return 0;
    for (int i = 0; i < count; ++i) {
        if (strlen(names[i]) >= TRACK_NAME_SIZE) return 0;
    }

    /* Validate every name before the first write. Copying just the
     * pointers would leave the queue referring to reused browser rows. */
    strcpy(directory, folder);
    for (int i = 0; i < count; ++i) strcpy(tracks[i], names[i]);
    /* Publish the length only after all names are ours. Success here says
     * the request was accepted, even if decoding later fails. */
    length = count;
    play_track(selected);
    return 1;
}

/**
 * @brief Check the neighboring index before changing the selection.
 * @param direction Signed step of -1 for previous or 1 for next.
 * @return 1 for a requested change, 0 when idle, out of bounds or given a
 *         different step.
 */
int folder_queue_skip(int direction) {
    /* Idle preserves the selection for replay. Only a single signed step
     * during non-idle playback may move it. */
    if (mp3_state() == PLAYBACK_IDLE || (direction != -1 && direction != 1)) return 0;
    /* A signed index can represent -1 at the start of the list. The
     * main loop also reaches this boundary check after the final song. */
    int next = current + direction;
    /* At either boundary leave the current song selected. Returning zero on
     * the last track also tells main that no redraw for a skip is due. */
    if (next < 0 || next >= length) return 0;
    play_track(next);
    return 1;
}

/**
 * @brief Convert the zero-based selection to the number a listener sees.
 * @return Track number starting at 1, or 0 when current is -1.
 */
int folder_queue_position(void) {
    /* Adding one maps the no-selection sentinel -1 to display position
     * zero. */
    return current + 1;
}

/**
 * @brief Read the length of the saved order independently of browser
 *        navigation.
 * @return Number of queued MP3 files, including the selection.
 */
int folder_queue_count(void) {
    /* This count stays unchanged while the user browses another folder. */
    return length;
}
