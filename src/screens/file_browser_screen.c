/**
 * @file
 * @brief Keep one folder of rows, a selection and the first visible row.
 *
 * Opening a folder replaces the rows. Selecting a file copies playback
 * order into the queue. Drawing reads only the current list and state.
 */
#include "file_browser_screen.h"

#include <pspctrl.h>
#include <pspiofilemgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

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

/** A browser row owns its name because the next directory read reuses the SDK buffer. */
typedef struct entry {
    char name[TRACK_NAME_SIZE]; /**< Terminated filename without the parent path. */
    int folder;                 /**< Nonzero for a directory, zero for an MP3. */
} Entry;

/* Keep the rows and current directory across frames. Opening another
 * directory reuses this array, so the queue copies the names it needs. */
static Entry entries[FOLDER_CAPACITY];
static char folder[MUSIC_PATH_SIZE] = "ms0:/MUSIC";
/* selected and first are zero-based row indexes. count includes directories.
 * truncated means another matching entry existed beyond FOLDER_CAPACITY. */
static int count, selected, first, truncated;
static const char *notice; /* Borrowed message literal, or NULL for the normal view. */

/**
 * @brief Keep a populated list and its cursor, scanning only when no rows are
 *        available.
 */
void file_browser_resume(void) {
    /* A nonempty list already has a valid cursor and scroll offset.
     * An empty list might mean the app started directly in the demo. */
    if (!count) file_browser_open();
}

/**
 * @brief Order directories before files, then compare names without regard to
 *        case.
 * @param a First Entry address supplied by qsort.
 * @param b Second Entry address supplied by qsort.
 * @return Negative if a sorts first, positive if b sorts first, zero for a
 *         tie.
 */
static int compare_entries(const void *a, const void *b) {
    /* qsort passes untyped addresses. Restore the Entry type for field
     * access. A directory on the left makes the difference negative and
     * sorts first. */
    const Entry *left = a, *right = b;
    if (left->folder != right->folder) return right->folder - left->folder;
    /* Within a group, return the name comparison directly, including ties. */
    return strcasecmp(left->name, right->name);
}

/**
 * @brief Reset the cursor, scan up to FOLDER_CAPACITY entries and sort them.
 *        A notice records open or read failures.
 */
void file_browser_open(void) {
    /* A new listing starts at the top and clears the previous scan's
     * notice. */
    count = selected = first = truncated = 0;
    notice = NULL;
    /* dir is a handle, with negative values for failure. Try the relative
     * fallback only at the initial root so a failed subfolder stays
     * visible. */
    int dir = sceIoDopen(folder);
    if (dir < 0 && !strcmp(folder, "ms0:/MUSIC")) {
        /* PPSSPP and host0 can also use a MUSIC folder next to the binary. */
        dir = sceIoDopen("MUSIC");
        /* Remember the path that worked for later opens and track
         * selection. */
        if (dir >= 0) strcpy(folder, "MUSIC");
    }
    /* Without a handle there is nothing to close. Keep the empty list and
     * show the notice instead of attempting to read. */
    if (dir < 0) {
        notice = "Cannot open this folder.";
        return;
    }

    /* The SDK fills one reusable record. Each positive result is an entry,
     * zero ends the scan and a negative result signals an error. */
    SceIoDirent item = {0};
    int result;
    while ((result = sceIoDread(dir, &item)) > 0) {
        /* Skip dot entries, including the parent directory. Circle handles
         * going up without adding a special row. */
        if (item.d_name[0] == '.') continue;
        /* Accept either directory indicator. Keep directories regardless of
         * extension and require a final .mp3 suffix for every file. */
        int is_folder = FIO_S_ISDIR(item.d_stat.st_mode) || FIO_SO_ISDIR(item.d_stat.st_attr);
        const char *ext = strrchr(item.d_name, '.');
        if (!is_folder && (!ext || strcasecmp(ext, ".mp3"))) continue;
        /* Apply the limit while scanning. The plus sign in the header
         * means there were more entries than this in-memory list holds. */
        if (count == FOLDER_CAPACITY) {
            truncated = 1;
            break;
        }
        /* Post-increment takes the next free slot before increasing count.
         * Force termination even when the source filled the whole field. */
        Entry *entry = &entries[count++];
        entry->folder = is_folder;
        memcpy(entry->name, item.d_name, sizeof(entry->name));
        entry->name[sizeof(entry->name) - 1] = 0;
    }
    /* Closing here covers both natural completion and the capacity break.
     * On a read error, sort the rows already obtained and show a warning. */
    sceIoDclose(dir);
    if (result < 0) notice = "Folder read failed.";
    qsort(entries, count, sizeof(Entry), compare_entries);
}

/**
 * @brief Translate a row into a file index. With two folders above the first
 *        MP3, row 2 becomes track 0. The queue copies the borrowed names
 *        before this function returns.
 */
static void play_selection(void) {
    /* names holds borrowed pointers. tracks is the next free file slot and
     * index stays -1 until the selected MP3 is found. */
    const char *names[FOLDER_CAPACITY];
    int tracks = 0;
    int index = -1;
    /* Skip folders without consuming a slot. Record the selected index
     * before incrementing the file count. */
    for (int i = 0; i < count; ++i) {
        if (entries[i].folder) continue;
        if (i == selected) index = tracks;
        names[tracks++] = entries[i].name;
    }
    /* Clear a stale notice only if the queue accepted the selection. */
    notice = folder_queue_start(folder, names, tracks, index) ? NULL : "Path too long.";
}

/**
 * @brief Route navigation and playback requests from the current browser
 *        selection.
 * @param pressed Bitmask of newly pressed PSP buttons for one UI update.
 */
void file_browser_screen_update(unsigned int pressed) {
    /* Handle Back first so the user can leave even an empty or unreadable
     * directory. Both the device root and relative MUSIC lead Home. */
    if (pressed & PSP_CTRL_CIRCLE) {
        char *slash = strrchr(folder, '/');
        if (!slash || !strcmp(folder, "ms0:/MUSIC")) {
            setActiveScreen(HOME);
        } else {
            /* Replacing the last slash with a zero shortens the path in
             * place to its parent. Rebuild the rows for that parent. */
            *slash = 0;
            file_browser_open();
        }
        /* Consume this sample so a simultaneous Cross cannot reopen a
         * child. */
        return;
    }
    /* With no rows there is no valid cursor. Otherwise both moves stop at
     * the list boundaries. */
    if (!count) return;
    if ((pressed & PSP_CTRL_UP) && selected > 0) selected--;
    if ((pressed & PSP_CTRL_DOWN) && selected + 1 < count) selected++;
    /* Keep the cursor inside [first, first + ROWS). Scrolling down places
     * the selection in the last visible slot. */
    if (selected < first) first = selected;
    if (selected >= first + ROWS) first = selected - ROWS + 1;
    /* Cross acts on the row after movement. Play a file and return before
     * the directory path logic can run. */
    if (pressed & PSP_CTRL_CROSS) {
        Entry *entry = &entries[selected];
        if (!entry->folder) {
            play_selection();
            return;
        }
        /* Build a candidate separately. snprintf counts the bytes it would
         * have written, so equality with capacity already means truncation. */
        char path[sizeof(folder)];
        if (snprintf(path, sizeof(path), "%s/%s", folder, entry->name) >= (int)sizeof(path)) {
            notice = "Path too long.";
        } else {
            /* Only a complete path replaces the current one. Opening it
             * also replaces the row that entry points to. */
            strcpy(folder, path);
            file_browser_open();
        }
    }
}

/**
 * @brief Draw the visible rows, selection and playback status from saved
 *        state into the back buffer.
 */
void file_browser_screen_render(void) {
    /* Reuse this scratch line after each draw. The limits below leave room
     * for labels and the terminating zero within 66 bytes. */
    char line[66];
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
        snprintf(line, sizeof(line), "%s  %.58s", entries[i].folder ? "DIR" : "MP3", entries[i].name);
        framebuffer_text(12, y + 7, line, selected == i ? WHITE : INK);
    }

    /* These labels follow the numeric order of PlaybackState. Read whole
     * seconds separately for the clock in the footer. */
    PlaybackState status = mp3_state();
    const char *labels[] = {"Ready", "Opening", "Playing", "Paused", "Finished", "Cannot play"};
    unsigned int elapsed = mp3_seconds();
    framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    /* Idle shows just its label. An active or completed attempt also shows
     * the saved queue position and filename, independent of the cursor. */
    if (status == PLAYBACK_IDLE) {
        snprintf(line, sizeof(line), "%s", labels[status]);
    } else {
        snprintf(line, sizeof(line), "%s  %d/%d  %.32s", labels[status],
                 folder_queue_position(), folder_queue_count(), mp3_name());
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
