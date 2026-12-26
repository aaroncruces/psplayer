/**
 * @file file_browser_screen.c
 * @brief Let the listener browse folders and choose songs without
 *        interrupting playback.
 *
 * Open Files and think of three different positions. selected is the row
 * under the blue highlight. first is the row at the top of the visible list.
 * app_state.queue.position is the song playing, possibly in a different
 * folder. Moving the highlight should change only the first two numbers.
 *
 * file_browser_screen_update() handles a press. On a folder it asks the file
 * thread for a new list. On an MP3 it asks the queue to play that row and
 * keeps Files open. file_browser_screen_render() draws the new picture,
 * including the playing song at the bottom. Main handles the shoulder
 * buttons that take you to Now Playing.
 */
#include "file_browser_screen.h"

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

/* folder is our own copy of the directory name. listing is just the
 * address of the completed rows. When that memory goes back to the reader
 * we set listing to NULL so no button can accidentally use old rows. */
static const MusicFolder *listing;
static char folder[MUSIC_PATH_SIZE] = "ms0:/MUSIC";
static int selected, first; /* Zero-based cursor and first visible row. */
static const char *notice; /* Borrowed error text, or NULL. */

/**
 * @brief Return to the folder the listener was browsing.
 *
 * Normally the previous rows are still here, so doing nothing also preserves
 * the highlight. Starting directly on the demo is different. There may never
 * have been a list. Ask for one in that case and refresh an empty list in
 * case files were added.
 */
void file_browser_resume(void) {
    /* The demo can enter Now Playing before the first directory scan. */
    if (!listing || !listing->count) file_browser_open();
}

/**
 * @brief Ask for a fresh list of the current directory.
 *
 * Forget the old rows before the background thread can reuse their memory.
 * Set both the highlight and the top of the window to row zero. If we cannot
 * even request a scan, save a message so there is still something to draw.
 */
void file_browser_open(void) {
    /* While the scan is running both listing and notice are NULL. The
     * question mark below chooses what to show if the request itself
     * failed. A saved error message allows file_browser_ready() to return
     * true right away. */
    listing = NULL;
    selected = first = 0;
    notice = file_worker_scan(folder_queue_scan_target(), folder)
        ? NULL : "Cannot open this folder.";
}

/**
 * @brief Start using the list the background reader just finished.
 *
 * The first request might have asked for ms0:/MUSIC and succeeded only in
 * MUSIC beside the app. Copy the path that really worked. Otherwise pressing
 * Cross on a file could look for it in the wrong directory.
 *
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
 * @brief Tell main whether Files has something safe to draw.
 *
 * An empty directory has a real list with a count of zero. A scan still
 * running has no list at all. We also want to show a message if the scan
 * could not start. That explains why either a list or a notice is enough.
 *
 * @return 1 for a completed scan or immediate error, 0 while waiting.
 */
int file_browser_ready(void) {
    /* Either a completed list or a message is enough. The double vertical
     * bar means "or". With neither one ready, the previous picture stays
     * on the LCD. */
    return listing != NULL || notice != NULL;
}

/**
 * @brief Move the highlight, go back, open a folder or start a song.
 *
 * Read this in the order a press takes effect. Circle works even while we
 * are waiting for rows. With a list, Up and Down move the highlight first.
 * If it would leave the window, move the window just enough to keep it
 * visible. Cross then acts on the resulting row.
 *
 * Choosing a song leaves Files open. The bottom line changes to show what is
 * playing. Main handles the request to show that song before calling us,
 * so the same request works from Home too.
 *
 * @param actions Requests for this turn. Several InputAction bits can be set.
 * @return 1 for a changed view or a new selection, 0 for no visible action.
 */
int file_browser_screen_update(unsigned int actions) {
    /* Handle Circle before looking at the rows. Even a slow or empty
     * folder has a path we can use to find its parent. */
    if (actions & ACTION_BACK) {
        char *slash = strrchr(folder, '/');
        /* The Memory Stick music root and a local path with no parent both
         * lead back to Home. Do not navigate above either root. */
        if (!slash || !strcmp(folder, "ms0:/MUSIC")) {
            /* A reply from this scan could arrive after Home opens.
             * Cancel it so it cannot later replace the list for a
             * different visit. */
            file_worker_cancel_scan();
            app_state.active_screen = HOME;
        } else {
            /* Replacing the last slash with a zero shortens the path in
             * place to its parent. Rebuild the rows for that parent. */
            *slash = 0;
            file_browser_open();
        }
        /* Return after going back. Otherwise a Cross pressed at the same
         * time could immediately open the highlighted folder again. */
        return 1;
    }
    /* A missing or empty list has no row zero to select. For a real list
     * keep the old selection in previous so we can tell main if the blue
     * highlight moved. */
    if (!listing || !listing->count) return 0;
    int count = listing->count;
    int previous = selected;
    /* At row zero there is no row above. Only subtract one when we are
     * below the top. */
    if ((actions & ACTION_UP) && selected > 0) selected--;
    /* Moving down is valid only when the next row exists. count is one past
     * the final valid index. */
    if ((actions & ACTION_DOWN) && selected + 1 < count) selected++;
    /* Keep the cursor inside [first, first + ROWS). Scrolling down places
     * the selection in the last visible slot. */
    if (selected < first) first = selected;
    /* With first at 0, the eight visible rows are 0 through 7. Moving to
     * row 8 should make first equal to 1. The +1 is what keeps the newly
     * selected row inside the window. */
    if (selected >= first + ROWS) first = selected - ROWS + 1;
    /* Cross acts on the row after movement. Play a file and return before
     * the directory path logic can run. */
    if (actions & ACTION_CONFIRM) {
        const MusicEntry *entry = &listing->entries[selected];
        /* The folder field is zero for a song. The ! flips that to true,
         * so this branch starts music. Only directories reach the
         * path-building code below. */
        if (!entry->folder) {
            /* Give the queue the whole list and the selected row. Success
             * clears any old message. Failure displays the browser's
             * existing warning. */
            notice = folder_queue_start(listing, selected) ? NULL : "Path too long.";
            /* Stay in Files and request a redraw of the playback summary.
             * Return here so the code below cannot mistake the MP3 for a
             * folder. */
            return 1;
        }
        /* Try the longer folder name in a temporary array. The original
         * name still works if the child folder's name is too long. */
        char path[sizeof(folder)];
        /* snprintf needs one more byte than its return count for the final
         * zero. Keep the old path on overflow. */
        if (snprintf(path, sizeof(path), "%s/%s", folder, entry->name) >= (int)sizeof(path)) {
            /* If the warning is already on screen, the only reason to
             * draw again is that Up or Down moved the highlight. */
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
 * @brief Draw the folder name, up to eight rows and the playback summary.
 *
 * When first is 5, list row 5 should sit in the top slot, row 6 in the
 * second and so on. Subtracting first gives the slot number starting at
 * zero. Multiply by the 22-pixel row height and add the top margin to place
 * each line.
 *
 * Use the queue's name for the bottom line. The highlighted filename may
 * belong to a completely different album.
 */
void file_browser_screen_render(void) {
    /* line is a temporary string. The drawing code reads it immediately
     * and saves the letters' positions. We can therefore reuse the same
     * 66 bytes for the next row. */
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
    /* Start at first. Stop when we either run out of entries or have
     * drawn eight rows. On each turn subtract first to turn a list index
     * into a screen position. */
    for (int i = first; i < count && i < first + ROWS; i++) {
        int y = 33 + (i - first) * 22;
        /* Only the selected row gets a blue background and white text. The
         * prefix distinguishes folders from playable rows. */
        if (selected == i) framebuffer_fill_rect(0, y, 480, 22, BLUE);
        snprintf(line, sizeof(line), "%s  %.58s", listing->entries[i].folder ? "DIR" : "MP3", listing->entries[i].name);
        framebuffer_text(12, y + 7, line, selected == i ? WHITE : INK);
    }

    /* The playback states are numbered from zero. Use that number to pick
     * the matching word in labels. Changing the order of the enum would
     * also require changing this list. */
    PlaybackState status = app_state.playback;
    const char *labels[] = {"Ready", "Opening", "Playing", "Paused", "Finished", "Cannot play"};
    unsigned int elapsed = app_state.elapsed;
    framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    /* Idle shows just its label. An active or completed attempt also shows
     * the saved queue position and filename, independent of the cursor. */
    if (status == PLAYBACK_IDLE) {
        snprintf(line, sizeof(line), "%s", labels[status]);
    } else {
        /* Once playback has a state to report, use the queue's saved filename.
         * The highlighted row may belong to another folder entirely. */
        snprintf(line, sizeof(line), "%s  %d/%d  %.32s", labels[status],
                 app_state.queue.position, app_state.queue.count, mp3_name());
    }
    /* A directory notice temporarily replaces the playback summary. */
    framebuffer_text(12, 226, notice ? notice : line, INK);
    /* An error or Ready has no useful time to show. Otherwise 94 divided
     * by 60 gives 1 minute and 94 % 60 gives 34 seconds. The 02 in %02u
     * puts a zero before a single digit, giving 01:34. */
    if (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR) {
        snprintf(line, sizeof(line), "%02u:%02u", elapsed / 60, elapsed % 60);
        framebuffer_text(416, 226, line, BLUE);
    }
    framebuffer_text(12, 250, "X Open/play   <> Skip   Square Pause   Triangle Stop   O Back", MUTED);
}
