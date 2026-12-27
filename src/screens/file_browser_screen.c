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
 * thread for a new list. On the current song Cross pauses or resumes.
 * Choosing another song starts it and keeps Files open.
 * file_browser_screen_render() draws the new picture,
 * including the playing song at the bottom. Main handles the shoulder
 * buttons that take you to Now Playing. The tab labeled Browse is this
 * screen. It can start at MUSIC or PSP/MUSIC on the Memory Stick.
 * The key shapes come from the Classic sheets loaded at startup. Only
 * their positions and the actions they describe belong to this screen.
 * The same renderer owns the blue selection picture. Scrolling changes
 * only its LCD row. A selected folder chooses a second drawing from the
 * symbol sheet. Songs have separate notes, formats, rate and CPU
 * warning images. The packer supplies the base drawing when a selected one is
 * missing. No cursor change reads files or changes the playing order.
 */
#include "file_browser_screen.h"
#include "tab_bar.h"
#include "song_badges.h"

#include "files/file_worker.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "audio/folder_queue.h"
#include "audio/mp3_player.h"
#include "lib/graphics/framebuffer.h"
#include "state/app_state.h"

/* The visible window holds eight rows. The directory itself may have many
 * more entries, up to FOLDER_CAPACITY. */
#define ROWS 8
/* Below the tabs and folder name, eight 20-pixel rows fill LCD lines
 * 51 through 210. The playback strip starts two lines below them. */
#define LIST_TOP 51
#define ROW_HEIGHT 20
/* Use the colors loaded at startup for live text. In Classic the
 * selected row has white text on blue. The folder images carry their
 * own colors, so changing a text role never alters either picture. */
#define ACCENT theme_colors[COLOR_BROWSE_ACCENT]
#define INK theme_colors[COLOR_BROWSE_INK]
#define MUTED theme_colors[COLOR_BROWSE_MUTED]
#define SELECTED_TEXT theme_colors[COLOR_BROWSE_SELECTED]

/* folder is our own copy of the directory name. listing is just the
 * address of the completed rows. When that memory goes back to the reader
 * we set listing to NULL so no button can accidentally use old rows. */
static const MusicFolder *listing;
static char folder[MUSIC_PATH_SIZE] = MUSIC_ROOT;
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
 * ms0:/PSP/MUSIC. Copy the path that really worked. Otherwise pressing
 * Cross on a file could look for it in the wrong directory.
 *
 * @param row Valid restored row or zero for a fresh or empty folder.
 * @param result Static listing safe to read until the next open.
 */
void file_browser_accept(const MusicFolder *result, int row) {
    /* The worker may have found the albums under a different root.
     * Circle and later requests must use that same path. */
    /* Put a restored row back inside the eight visible slots. Row 9
     * needs rows 2 through 9. A normal scan always starts on row 0. */
    selected = row;
    first = row < ROWS ? 0 : row - ROWS + 1;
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
 * @brief Decide whether Cross can control the song already open.
 *
 * Both the key handler and its on-screen hint use this rule. Moving to
 * the next row changes Cross back to Open. Returning to the paused song
 * brings back Resume even if we have left and reopened its folder.
 *
 * @param status Playback state for this input or drawing pass.
 * @return 1 to toggle pause, 0 to open the row normally.
 */
static int can_toggle_selected(PlaybackState status) {
    /* A stopped song still has a name, but its decoder has closed.
     * Only compare the highlighted file when sound can pause or resume. */
    return (status == PLAYBACK_PLAYING || status == PLAYBACK_PAUSED) &&
           folder_queue_matches(listing, selected);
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
 * so a shoulder press cannot move the highlight at the same time.
 *
 * @param actions Requests for this turn. Several InputAction bits can be set.
 * @return 1 for a changed view or a new selection, 0 for no visible action.
 */
int file_browser_screen_update(unsigned int actions) {
    /* Handle Circle before looking at the rows. Even a slow or empty
     * folder has a path we can use to find its parent. */
    if (actions & ACTION_BACK) {
        char *slash = strrchr(folder, '/');
        /* Both Memory Stick roots contain slashes. At either root or
         * the local MUSIC directory, keep the current list and any scan
         * in flight. Otherwise we could leave the user on a blank screen. */
        if (!slash || !strcmp(folder, MUSIC_ROOT) || !strcmp(folder, PSP_MUSIC_ROOT)) {
            return 0;
        }
        /* Cut off only the album name. For MUSIC/Jazz, replacing the slash
         * with zero leaves MUSIC. Stop here so a simultaneous Cross cannot
         * open another folder before the parent list arrives. */
        *slash = 0;
        file_browser_open();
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
         * so this branch handles music. Only directories reach the
         * path-building code below. */
        if (!entry->folder) {
            /* A second Cross on the same file should leave its decoder
             * and playback position intact. Stopped, finished and failed
             * selections must still be able to start normally below. */
            if (can_toggle_selected(mp3_state())) {
                mp3_toggle_pause();
                notice = NULL;
                /* Redraw the status and key legend without reloading tags. */
                return 1;
            }
            /* Give the queue the whole list and the selected row. Success
             * clears any old message. Failure displays the browser's
             * existing warning. */
            notice = folder_queue_start(listing, selected) ? NULL : "Path too long.";
            /* Stay in Files and request a redraw of the playback summary.
             * Return here so the code below cannot mistake the song for a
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
 * zero. Multiply by the 20-pixel row height and add the top margin to place
 * each line.
 *
 * For a song named Dawn.mp3, draw the number, a pair of notes, Dawn
 * and the speed and MP3 badges. Keep the extension in the actual list so Cross can
 * still open the file. The cursor chooses these images independently of
 * which song is playing.
 *
 * Use the queue's name for the bottom line. The highlighted filename may
 * belong to a completely different album.
 */
void file_browser_screen_render(void) {
    /* Follow the y coordinates from the tabs to the bottom hints.
     * The list occupies the same space even when only one row is live.
     *
     *     0 ┌───────────────────────┬───────────────────────┐
     *       │      Browse           │  Now Playing    L  R  │
     *    27 ├───────────────────────┴───────────────────────┤
     *       │  Folder                         Up Down  6/12 │
     *    51 ├───────────────────────────────────────────────┤
     *       │  slot 0 = entries[first]                      │
     *    71 │  slot 1                 each row is 20 high   │
     *       │   ...                                         │
     *   191 │  slot 7 ends at y = 210                       │
     *   213 ├───────────────────────────────────────────────┤
     *   226 │  Current song                           00:47 │
     *   255 │  Open    Up    Pause    Stop    Skip    Exit  │
     *   271 └───────────────────────────────────────────────┘
     *
     * The counter follows the highlighted row. The bottom song comes
     * from the playing list even when the two lists are different. */
    /* line is a temporary string. The drawing code reads it immediately
     * and saves the letters' positions. We can therefore reuse the same
     * 66 bytes for the next row. */
    char line[66];
    /* If the worker could not start, render an empty list and the notice. */
    int count = listing ? listing->count : 0;
    int truncated = listing && listing->truncated;
    /* The three fixed regions and eight row pictures cover all 272
     * lines. When the page is missing, start with a white screen and
     * rebuild the tabs and footer. Both paths erase the previous list.
     *
     *    [0,27) tabs   [27,51) folder    [51,211) rows   [211,272) footer
     *                                      8 × 20          2 + 59
     */
    int themed = tab_bar_render();
    /* All the regions share one page, so one successful draw tells
     * us the other backgrounds are available as well. */
    if (themed) {
        framebuffer_background(BACKGROUND_BROWSE_FOLDER, 0, 27);
        framebuffer_background(BACKGROUND_BROWSE_FOOTER, 0, 211);
        /* Paint even vacant rows so a shorter album cannot leave stale
         * names. Each pass advances one slot, stopping after slot seven. */
        for (int slot = 0; slot < ROWS; ++slot) {
            /* With no entries there is no selection, even in slot zero. */
            int active = count && first + slot == selected;
            ThemeBackground row = active ? BACKGROUND_BROWSE_SELECTION : BACKGROUND_BROWSE_NORMAL;
            framebuffer_background(row, 0, LIST_TOP + slot * ROW_HEIGHT);
        }
    } else {
        /* The common bar already cleared the screen and drew both
         * tabs. Paint only the gray area behind our playback summary. */
        framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    }

    /* Show the last folder name even on a deeply nested path. A local
     * MUSIC has no slash. Keep the full path intact for playback. */
    const char *slash = strrchr(folder, '/');
    /* Keep the last 118 pixels for the two direction keys and counter. */
    snprintf(line, sizeof(line), "%.49s", slash ? slash + 1 : folder);
    framebuffer_text(12, 35, line, INK);
    /* Up and Down only have a job when there is another row to reach. */
    if (count > 1) {
        framebuffer_icon(ICON_UP, 371, 39);
        framebuffer_icon(ICON_DOWN, 390, 39);
    }
    /* The listener counts from one. An empty list has no first item.
     * Leave room for 128/128+ when more entries exist than we can keep. */
    snprintf(line, sizeof(line), "%d/%d%s", count ? selected + 1 : 0, count, truncated ? "+" : "");
    framebuffer_text(468 - 7 * (int)strlen(line), 35, line, MUTED);
    /* An empty list has no cursor. Fill its space with instructions. */
    if (!count) {
        framebuffer_text(24, 101, "No songs found", INK);
        framebuffer_text(24, 121, "Add songs to MUSIC or PSP/MUSIC, then restart.", MUTED);
    }
    /* Start at first. Stop when we either run out of entries or have
     * drawn eight rows. On each turn subtract first to turn a list index
     * into a screen position. */
    for (int i = first; i < count && i < first + ROWS; i++) {
        int y = LIST_TOP + (i - first) * ROW_HEIGHT;
        const MusicEntry *entry = &listing->entries[i];
        /* Compare list positions, so scrolling down leaves one active row. */
        int active = selected == i;
        /* The normal path already painted the selection. Only the
         * fallback needs a blue rectangle behind the selected name. */
        if (!themed && active) {
            framebuffer_fill_rect(0, y, 480, ROW_HEIGHT, ACCENT);
        }
        /* A folder uses the full label area and ends in an arrow.
         * A song reserves space for its number, notes and format. */
        if (entry->folder) {
            /* At most 58 letters fit before the arrow. Preserve dots in
             * folder names, even when a folder itself ends in .mp3. */
            framebuffer_icon(active ? ICON_FOLDER_SELECTED : ICON_FOLDER, 20, y + 10);
            snprintf(line, sizeof(line), "%.58s", entry->name);
            framebuffer_text(40, y + 6, line, active ? SELECTED_TEXT : INK);
            framebuffer_text(460, y + 6, ">", active ? SELECTED_TEXT : ACCENT);
        } else {
            /* LCD coordinates for one 20-pixel song row. The right
             * edge of each interval belongs to the gap after it.
             *
             *     [12,34)   [36,52)    [60,404)        [412,468)
             *        128       ♫       First song       ! 48k FLAC
             *     text y+6  y..y+19    49 letters      y+5..y+14
             *
             * Remove the folder count so the first song is always 01.
             * The same space fits the last possible song, number 128. */
            snprintf(line, sizeof(line), "%02d", i - listing->directories + 1);
            framebuffer_text(12, y + 6, line, active ? SELECTED_TEXT : MUTED);
            framebuffer_icon(active ? ICON_SONG_SELECTED : ICON_SONG, 44, y + 10);
            /* In Live.2026.FLAC only the last dot starts the suffix.
             * Keep every byte in the queue so Cross can still open it. */
            const char *dot = strrchr(entry->name, '.');
            int limit = 49; /* 49 letters × 7 pixels stop before column 412. */
            if (dot && dot - entry->name < limit) {
                /* Subtracting these two pointers counts bytes in the stem. */
                limit = (int)(dot - entry->name);
            }
            song_badges(audio_format(entry->name), entry->rate, active, 412, y + 10);
            /* The star in %.*s takes the byte limit from the next argument. */
            snprintf(line, sizeof(line), "%.*s", limit, entry->name);
            framebuffer_text(60, y + 6, line, active ? SELECTED_TEXT : INK);
        }
    }

    /* The playback states are numbered from zero. Use that number to pick
     * the matching word in labels. Changing the order of the enum would
     * also require changing this list. */
    PlaybackState status = app_state.playback;
    const char *labels[] = {"Ready", "Opening", "Playing", "Paused", "Finished", "Cannot play"};
    unsigned int elapsed = app_state.elapsed;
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
        framebuffer_text(416, 226, line, ACCENT);
    }
    /* The six groups share one center line at y = 255. The D-pad pair
     * and the wider SELECT key need more room than the round buttons.
     * Cross follows the selected row. Square always controls playback. */
    framebuffer_icon(ICON_CROSS, 21, 255);
    framebuffer_icon(ICON_CIRCLE, 92, 255);
    framebuffer_icon(ICON_SQUARE, 152, 255);
    framebuffer_icon(ICON_TRIANGLE, 233, 255);
    framebuffer_icon(ICON_LEFT, 306, 255);
    framebuffer_icon(ICON_RIGHT, 326, 255);
    framebuffer_icon(ICON_SELECT, 422, 255);
    /* Keep the legend in step with the input rule. Resume is six letters
     * wide, ending before the Circle key. Other rows still say Open. */
    const char *confirm = "Open";
    if (can_toggle_selected(status)) {
        /* Name the action the listener can take next. */
        confirm = status == PLAYBACK_PLAYING ? "Pause" : "Resume";
    }
    framebuffer_text(36, 251, confirm, MUTED);
    framebuffer_text(107, 251, "Up", MUTED);
    framebuffer_text(167, 251, status == PLAYBACK_PAUSED ? "Resume" : "Pause", MUTED);
    framebuffer_text(248, 251, "Stop", MUTED);
    framebuffer_text(341, 251, "Skip", MUTED);
    framebuffer_text(442, 251, "Exit", MUTED);
}
