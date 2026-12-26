/**
 * @file
 * @brief Keep one folder of rows, a selection and the first visible row.
 *
 * The file worker publishes a sorted folder. Selecting a file pins that
 * folder for playback. Drawing reads only the current list and state.
 */
#include "file_browser_screen.h"

#include <pspctrl.h>
#include "files/file_worker.h"
#include <stdio.h>
#include <string.h>

#include "audio/folder_queue.h"
#include "audio/mp3_player.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"

/* The visible window holds eight rows. The directory itself may have many
 * more entries, up to FOLDER_CAPACITY. */
#define ROWS 8
/* Packed 0xAABBGGRR colors. Blue marks the cursor, ink and muted separate
 * primary and secondary text, and white reverses selected text. */
#define BLUE 0xffd87316
#define INK 0xff453327
#define MUTED 0xff796756
#define WHITE 0xffffffff

/* The UI owns navigation while a scan runs. A NULL listing forbids
 * reads of the buffer being filled. The path still lets Circle go back. */
static const MusicFolder *listing;
static char folder[MUSIC_PATH_SIZE] = "ms0:/MUSIC";
static int selected, first; /* Zero-based cursor and first visible row. */
static const char *notice; /* Borrowed error text, or NULL. */

/**
 * @brief Restore a populated view or request a new listing for an empty one.
 */
void file_browser_resume(void) {
    /* The demo can enter Now Playing before the first directory scan. */
    if (!listing || !listing->count) file_browser_open();
}

/**
 * @brief Release the old view before requesting another scan.
 */
void file_browser_open(void) {
    /* Never retain rows while the worker may write to the same buffer.
     * A startup failure still allows an empty, navigable error screen. */
    listing = NULL;
    selected = first = 0;
    notice = file_worker_scan(folder_queue_scan_target(), folder)
        ? NULL : "Cannot open this folder.";
}

/**
 * @brief Adopt the most recent completed scan on the UI thread.
 * @param result Static listing safe to read until the next open.
 */
void file_browser_accept(const MusicFolder *result) {
    /* The worker may have selected the app-relative MUSIC fallback.
     * Circle and later requests must use that same path. */
    listing = result;
    strcpy(folder, listing->path);
    notice = listing->notice;
}

/**
 * @brief Decide whether Files has a safe view to render.
 * @return 1 for a completed scan or immediate error, 0 while waiting.
 */
int file_browser_ready(void) {
    /* Preserve the last presented frame during a scan. The main loop
     * still processes input, playback and exit on each display tick. */
    return listing != NULL || notice != NULL;
}

/**
 * @brief Route navigation and playback requests from the current browser
 *        selection.
 * @param pressed Bitmask of newly pressed PSP buttons for one UI update.
 * @return 1 for a changed view or a new selection, 0 for no visible action.
 */
int file_browser_screen_update(unsigned int pressed) {
    /* Handle Back first so the user can leave even an empty or unreadable
     * directory. Both the device root and relative MUSIC lead Home. */
    if (pressed & PSP_CTRL_CIRCLE) {
        char *slash = strrchr(folder, '/');
        if (!slash || !strcmp(folder, "ms0:/MUSIC")) {
            /* Reject a root scan that completes after leaving Files. */
            file_worker_cancel_scan();
            app_state.active_screen = HOME;
        } else {
            /* Replacing the last slash with a zero shortens the path in
             * place to its parent. Rebuild the rows for that parent. */
            *slash = 0;
            file_browser_open();
        }
        /* Consume this sample so a simultaneous Cross cannot reopen a
         * child. Both destinations replace the visible listing. */
        return 1;
    }
    /* With no rows there is no cursor. Remember the row before applying
     * both directions so a blocked or cancelled move costs no redraw. */
    if (!listing || !listing->count) return 0;
    int count = listing->count;
    int previous = selected;
    if ((pressed & PSP_CTRL_UP) && selected > 0) selected--;
    if ((pressed & PSP_CTRL_DOWN) && selected + 1 < count) selected++;
    /* Keep the cursor inside [first, first + ROWS). Scrolling down places
     * the selection in the last visible slot. */
    if (selected < first) first = selected;
    if (selected >= first + ROWS) first = selected - ROWS + 1;
    /* Cross acts on the row after movement. Play a file and return before
     * the directory path logic can run. */
    if (pressed & PSP_CTRL_CROSS) {
        const MusicEntry *entry = &listing->entries[selected];
        if (!entry->folder) {
            /* A new file can change the summary even when the previous
             * and new songs both report Playing in the same second. */
            notice = folder_queue_start(listing, selected) ? NULL : "Path too long.";
            return 1;
        }
        /* Build a candidate separately. snprintf counts the bytes it would
         * have written, so equality with capacity already means truncation. */
        char path[sizeof(folder)];
        if (snprintf(path, sizeof(path), "%s/%s", folder, entry->name) >= (int)sizeof(path)) {
            /* Repeating the same rejected open changes only a moved cursor. */
            if (notice && !strcmp(notice, "Path too long.")) return selected != previous;
            notice = "Path too long.";
        } else {
            /* Only a complete path replaces the current one. Opening it
             * also replaces the row that entry points to. */
            strcpy(folder, path);
            file_browser_open();
        }
        /* A new directory or a new warning replaces visible content. */
        return 1;
    }
    /* Moving the highlight also covers any corresponding scroll. */
    return selected != previous;
}

/**
 * @brief Draw the visible rows, selection and playback status from saved
 *        state into the back buffer.
 */
void file_browser_screen_render(void) {
    /* Reuse this scratch line after each draw. The limits below leave room
     * for labels and the terminating zero within 66 bytes. */
    char line[66];
    /* If the worker could not start, render an empty list and the notice. */
    int count = listing ? listing->count : 0;
    int truncated = listing && listing->truncated;
    framebuffer_clear(WHITE);
    framebuffer_fill_rect(0, 0, 480, 30, 0xffeeeae7);
    framebuffer_text(12, 11, "Music", INK);
    snprintf(line, sizeof(line), "%.44s", folder);
    framebuffer_text(75, 11, line, MUTED);
    /* A plus sign indicates the displayed count is a lower bound. */
    snprintf(line, sizeof(line), "%d%s", count, truncated ? "+" : "");
    framebuffer_text(435, 11, line, MUTED);
    /* An empty list has no cursor. Fill its space with instructions. */
    if (!count) {
        framebuffer_text(24, 101, "No MP3s found", INK);
        framebuffer_text(24, 121, "Add MP3 files to MUSIC, then reopen this screen.", MUTED);
    }
    /* Start at the scrolled offset and stop at either the list end or the
     * window edge. Each row occupies 22 pixels below the header. */
    for (int i = first; i < count && i < first + ROWS; i++) {
        int y = 33 + (i - first) * 22;
        /* Only the selected row gets a blue background and white text. The
         * prefix distinguishes folders from playable rows. */
        if (selected == i) framebuffer_fill_rect(0, y, 480, 22, BLUE);
        snprintf(line, sizeof(line), "%s  %.58s", listing->entries[i].folder ? "DIR" : "MP3", listing->entries[i].name);
        framebuffer_text(12, y + 7, line, selected == i ? WHITE : INK);
    }

    /* Use the same status and clock sample that requested this frame.
     * The label order follows the numeric values of PlaybackState. */
    PlaybackState status = app_state.playback;
    const char *labels[] = {"Ready", "Opening", "Playing", "Paused", "Finished", "Cannot play"};
    unsigned int elapsed = app_state.elapsed;
    framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    /* Idle shows just its label. An active or completed attempt also shows
     * the saved queue position and filename, independent of the cursor. */
    if (status == PLAYBACK_IDLE) {
        snprintf(line, sizeof(line), "%s", labels[status]);
    } else {
        snprintf(line, sizeof(line), "%s  %d/%d  %.32s", labels[status],
                 app_state.queue.position, app_state.queue.count, mp3_name());
    }
    /* A directory notice temporarily replaces the playback summary. */
    framebuffer_text(12, 226, notice ? notice : line, INK);
    /* Omit the clock when idle or in error. Division gives full minutes and
     * the remainder gives seconds within the current minute. */
    if (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR) {
        snprintf(line, sizeof(line), "%02u:%02u", elapsed / 60, elapsed % 60);
        framebuffer_text(416, 226, line, BLUE);
    }
    framebuffer_text(12, 250, "X Open/play   <> Skip   Square Pause   Triangle Stop   O Back", MUTED);
}
