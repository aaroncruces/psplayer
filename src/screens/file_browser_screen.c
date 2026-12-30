/**
 * @file file_browser_screen.c
 * During startup the listener may already have opened an album from
 * the last good library. Between worker jobs file_browser_refresh()
 * follows that album by full name if new entries shift its position.
 * Control examples use the defaults. The renderer looks up the physical
 * key for each action at draw time, using the map loaded at startup.
 * @brief Let the listener browse folders and choose songs without
 *        interrupting playback.
 *
 * For a Japanese name, keep the exact bytes for the file worker.
 * Only the temporary label uses UTF-8. Measure wide letters in two
 * seven-pixel steps so a clipped title leaves the format badge clear.
 *
 * Playlist borrows the same song rows. A separate cursor remembers its
 * open list, so browsing a different album never moves the highlight here.
 * Press START at the top level to edit playlists or on a folder or song in either
 * list to add it to a mix. Creating or deleting a mix
 * moves only mix pointers. Now Playing and the saved list can change
 * independently without moving the current playback position.
 * First open a collection to inspect it. Only selecting a song replaces
 * the playing order. Now Playing at the top of Playlist opens the rows
 * already held by playback. With no song yet, the first ordinary mix or
 * album takes its place. An empty mix still allows Circle back to the list.
 *
 * Open Files and think of three different positions. selected is the row
 * under the blue highlight. first is the row at the top of the visible list.
 * app_state.queue.position is the song playing, possibly in a different
 * folder. Moving the highlight should change only the first two numbers.
 *
 * file_browser_screen_update() handles a press. On a folder it asks the file
 * thread for a new list. On the current song Cross pauses or resumes.
 * Choosing another song with Cross starts it and keeps Files open.
 * Leave Jazz with Dawn.mp3 highlighted. Main keeps MUSIC/Jazz/Dawn.mp3
 * in RAM. The parent uses Jazz and reopening Jazz uses Dawn.mp3. This
 * one path lasts until another selection replaces it or the app closes.
 * The exit bookmark still belongs to the song the listener actually heard.
 * Right opens a folder and ignores song rows.
 * file_browser_screen_render() draws the new picture,
 * including the playing song at the bottom. Main handles the shoulder
 * buttons that move one tab at a time. The tab labeled Browse is this
 * screen. It can start at MUSIC or PSP/MUSIC on the Memory Stick.
 * A known unsupported song keeps its filename and a translated badge.
 * Confirm leaves the current song alone. START still opens its details.
 * The key shapes come from the Classic sheets loaded at startup. Only
 * their positions and the actions they describe belong to this screen.
 * The same renderer owns the blue selection picture. Scrolling changes
 * only its LCD row. A selected folder chooses a second drawing from the
 * symbol sheet. Songs have separate notes, formats, rate and CPU
 * warning images. The packer supplies the base drawing when a selected one is
 * missing. No cursor change reads files or changes the playing order.
 */
#include "state/language.h"
#include "file_browser_screen.h"
#include "tab_bar.h"
#include "playlist_menu.h"
#include "song_badges.h"

#include "files/file_worker.h"
#include "files/collections.h"
#include "audio/cover.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "audio/folder_queue.h"
#include "audio/mp3_player.h"
#include "lib/graphics/framebuffer.h"
#include "lib/music_text.h"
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
typedef struct list_cursor {
    const MusicFolder *listing; /* Borrowed until the next scan for this tab. */
    int selected, first; /* Zero-based highlight and first visible line. */
    FolderNotice notice; /* Translated only when drawing. */
} ListCursor;

static ListCursor browser, songs; /* Main owns both for the entire launch. */
static int inside; /* Playlist is showing songs or waiting for them. */
/* Keep the ordinary index stable when the first song creates a shortcut.
 * -1 stands just above item 0 and never indexes the catalog. */
static int collection_row = -1;
static int collection_first; /* Top visible line including section headings. */
static char folder[MUSIC_PATH_SIZE] = MUSIC_ROOT;
/* One path remembers several levels. The folder's terminating zero
 * becomes the slash, so the filename still has its full 256 bytes.
 * This array starts empty and belongs to main for the whole session. */
static char last_item[MUSIC_PATH_SIZE + TRACK_NAME_SIZE];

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
    if (!browser.listing || !browser.listing->count) file_browser_open();
}

/**
 * @brief Ask for a fresh list of the current directory.
 *
 * Forget the old rows before the background thread can reuse their memory.
 * Set both the highlight and the top of the window to row zero. If we cannot
 * even request a scan, save an error code so there is still something to draw.
 * Only the on-screen indices reset. The remembered path survives the
 * scan so file_browser_accept() can find the row in the new order.
 */
void file_browser_open(void) {
    /* While the scan is running listing is NULL and notice is FOLDER_OK. The
     * question mark below chooses what to show if the request itself
     * failed. A saved error code allows file_browser_ready() to return
     * true right away. */
    /* A new scan supersedes an unfinished request on the other tab.
     * If no songs arrived yet, return that tab to its highlighted album. */
    if (inside && !songs.listing) inside = 0;
    browser.listing = NULL;
    browser.selected = browser.first = 0;
    browser.notice = file_worker_scan(folder_queue_scan_target(songs.listing), folder, BROWSE_FOLDER)
        ? FOLDER_OK : FOLDER_OPEN_ERROR;
}

/**
 * @brief Find the next name along the last path the listener backed out of.
 *
 * With MUSIC/Jazz/Dawn.mp3 saved, MUSIC should highlight Jazz. Inside
 * MUSIC/Jazz we want Dawn.mp3. Compare one whole name at a time so a
 * shorter folder called Jazz cannot claim a song from JazzLive.
 *
 * @param rows Sorted list borrowed for this call on the main thread.
 * @return Matching row starting at zero, or -1 if this list has no match.
 */
static int remembered_row(const MusicFolder *rows) {
    /* Count the bytes in the directory, excluding its final zero. */
    size_t prefix = strlen(rows->path);
    /* A slash must follow the entire directory name. The first test
     * rejects a shorter path, including the empty one at startup,
     * before the second test can look beyond its end. */
    if (strncmp(last_item, rows->path, prefix) || last_item[prefix] != '/') return -1;

    /* Skip the slash. strcspn counts bytes to the next slash or the
     * end of the string, so Jazz/Dawn.mp3 gives four bytes for Jazz. */
    const char *name = last_item + prefix + 1;
    size_t length = strcspn(name, "/");
    /* Try the current names in order. A new album may have pushed
     * Jazz down a row since the listener last saw the parent. */
    for (int i = 0; i < rows->count; ++i) {
        const char *candidate = rows->entries[i].name;
        /* Equal lengths rule out JazzLive. An exact match is enough
         * to restore the cursor without selecting anything for playback. */
        if (strlen(candidate) == length && !memcmp(candidate, name, length)) return i;
    }
    /* A removed item or an empty directory has no row to restore. */
    return -1;
}

/**
 * @brief Start using the list the background reader just finished.
 *
 * The first request might have asked for ms0:/MUSIC and succeeded only in
 * ms0:/PSP/MUSIC. Copy the path that really worked. Otherwise pressing
 * Cross on a file could look for it in the wrong directory.
 *
 * The remembered path only moves the cursor when a name matches.
 * Otherwise keep the default first row or the launch bookmark supplied
 * by the caller. The session begins with an empty remembered path.
 *
 * @param row Valid restored row or zero for a fresh or empty folder.
 * @param result Static listing safe to read until the next open.
 */
void file_browser_accept(const MusicFolder *result, int row) {
    /* A reply belongs to the tab that requested it, even after a shoulder
     * press. Ignore a list closed with Circle while the scan was running. */
    if (result->kind != BROWSE_FOLDER) {
        /* An earlier scan can finish after Back and a visit to Now
         * Playing. Only a tab still waiting needs those rows. */
        if (inside && !songs.listing) songs = (ListCursor){.listing = result, .notice = result->notice};
        return;
    }
    int match = remembered_row(result);
    /* Zero is a real match on the first row. Only -1 means no match. */
    if (match >= 0) row = match;
    /* Put a restored row back inside the eight visible slots. Row 9
     * needs rows 2 through 9. Empty lists keep both indices at zero. */
    browser.selected = row;
    browser.first = row < ROWS ? 0 : row - ROWS + 1;
    browser.listing = result;
    strcpy(folder, browser.listing->path);
    browser.notice = browser.listing->notice;
}

/**
 * @brief Tell main when to start the idle countdown for a list.
 *
 * An empty directory has a real list with a count of zero. A scan still
 * running has no list at all. We also want to show a message if the scan
 * could not start. That explains why either a list or a notice is enough.
 *
 * @return 1 for a completed scan or immediate error, 0 while waiting.
 */
int file_browser_ready(void) {
    /* Delay the idle timer until the listener can actually use this list. */
    if (app_state.active_screen == PLAYLIST)
        return collections_ready() && (!inside || songs.listing || songs.notice);
    /* Either a completed list or a message is enough. The double vertical
     * bar means "or". With neither one ready, the previous picture stays
     * on the LCD. */
    return browser.listing != NULL || browser.notice != FOLDER_OK;
}

/**
 * @brief Let an open list return to the song after a quiet interval.
 *
 * Highlighting Live in MUSIC still means the listener is choosing a
 * folder. Right opens MUSIC/Live. Only after the worker returns those
 * rows may the timer run. Playlist keeps a separate cursor, so leaving
 * Live open in Browse cannot start a countdown on the Playlist root.
 *
 * @return One inside an open folder, album, mix or queue with no error.
 */
int file_browser_idle_allowed(void) {
    /* A saved mix may live directly under MUSIC. The inside flag tells
     * us whether the listener actually opened it, regardless of path. */
    if (app_state.active_screen == PLAYLIST)
        return inside && songs.listing && songs.notice == FOLDER_OK;
    /* Check each supported music location. A relative path is possible
     * in development. A scan in progress or a warning needs to stay put. */
    return app_state.active_screen == FILE_BROWSER && browser.listing &&
           browser.notice == FOLDER_OK && strcmp(folder, MUSIC_ROOT) &&
           strcmp(folder, PSP_MUSIC_ROOT) && strcmp(folder, "MUSIC");
}

/**
 * @brief Decide whether Cross can control the song already open.
 *
 * Both the key handler and its on-screen hint use this rule. Moving to
 * the next row changes Cross back to Open. Returning to the paused song
 * brings back Resume even if we have left and reopened its folder.
 *
 * @param listing Borrowed song list, NULL while waiting.
 * @param selected Row under this tab's highlight.
 * @param status Playback state for this input or drawing pass.
 * @return 1 to toggle pause, 0 to open the row normally.
 */
static int can_toggle_selected(const MusicFolder *listing, int selected, PlaybackState status) {
    /* A stopped song still has a name, but its decoder has closed.
     * Only compare the highlighted file when sound can pause or resume. */
    return (status == PLAYBACK_PLAYING || status == PLAYBACK_PAUSED) &&
           folder_queue_matches(listing, selected);
}

/* Main computes this small map from the published counts. A line includes
 * headings, an item is selectable. With two mixes and two albums,
 *
 *   line     0         1       2       3      4      5       6       7
 *          [Playing] Queue  [Lists]  Walk   Work  [Albums] Jazz    Pop
 *   item              -1               0      1              2       3
 *   first mix -------------------------^   first album ------^
 */
typedef struct collection_layout {
    const MusicFolder *queue; /* Borrowed for this input or drawing pass. */
    int mixes, albums; /* First selectable line of each group, past its heading. */
    int headings, lines; /* Label ordinary sections when there is more than one. */
} CollectionLayout;

/**
 * @brief Leave room for the current order without changing the saved catalog.
 *
 * Both keys and drawing need the same line numbers. An album alone starts
 * at line zero. Add a queue and the first three lines become its heading,
 * the shortcut and the Albums heading. Only the album moves to line three.
 * @return Positions for this pass. Call only after startup published the names.
 */
static CollectionLayout collection_layout(void) {
    CollectionLayout map = {.queue = folder_queue_current()};
    int albums = collections.count - collections.mixes;
    /* An empty group takes no heading. A lone queue keeps its own label. */
    map.headings = map.queue || (collections.mixes && albums);
    map.mixes = (map.queue ? 2 : 0) + (map.headings && collections.mixes);
    map.albums = map.mixes + collections.mixes + (map.headings && albums);
    map.lines = map.albums + albums;
    return map;
}

/**
 * @brief Locate the blue highlight without ever selecting a heading.
 *
 * Ordinary item numbers count mixes first. Subtracting the mix count
 * gives the offset within Albums. For two mixes, item 2 is album zero.
 * @param map Layout for the current root screen.
 * @param item Catalog index or -1 for the shortcut.
 * @return Absolute line before scrolling, counting from zero.
 */
static int collection_line(CollectionLayout map, int item) {
    /* The shortcut always follows its own heading on line zero. */
    if (item < 0) return 1;
    /* Each starting line already accounts for any headings above it. */
    return item < collections.mixes ? map.mixes + item : map.albums + item - collections.mixes;
}

/**
 * @brief Open the actual playing order or request a different list.
 *
 * A restored song is selectable even before the decoder starts. Cross on
 * its shortcut borrows the rows directly. Cross on a regular album still
 * asks the file thread to read it. Neither action starts sound.
 * @param actions Main's navigation bits, or zero to refit the window on Back.
 * @return One if a row moved or a song list opened, zero at a boundary.
 */
static int update_collections(unsigned int actions) {
    /* The worker may still be sorting. Back has no parent here. */
    if (!collections_ready() || (actions & ACTION_BACK)) return 0;
    CollectionLayout map = collection_layout();
    /* The shortcut can disappear while an album ends. Resolve the
     * visible selection before opening options, even on an empty card. */
    if (!map.queue && collection_row < 0) collection_row = 0;
    /* Create remains available when there are no saved lists or songs. */
    if (actions & ACTION_CONTEXT) return playlist_menu_update(actions, collection_row, 1);
    /* Without a queue or discovered music even Cross has no destination. */
    if (!map.lines) return 0;
    int top = map.queue ? -1 : 0;
    int old = collection_row;
    /* Only a real shortcut lets Up move above catalog item zero. */
    if ((actions & ACTION_UP) && collection_row > top) --collection_row;
    /* Count is one past the last valid row, even with a shortcut. */
    if ((actions & ACTION_DOWN) && collection_row + 1 < collections.count) ++collection_row;
    int line = collection_line(map, collection_row);
    /* Keep the heading visible at the top. */
    if (collection_row == top) collection_first = 0;
    /* Scroll just enough to reveal the new highlight at either edge. */
    if (line < collection_first) collection_first = line;
    /* For example, line 8 needs a window beginning at line 1. */
    if (line >= collection_first + ROWS) collection_first = line - ROWS + 1;
    /* Moving alone never changes the playing queue. */
    if (!(actions & (ACTION_CONFIRM | ACTION_OPEN_FOLDER))) return old != collection_row;
    inside = 1;
    /* A queue borrowed from Browse can begin with directories. Skip
     * those rows so position 2 after three folders opens entry 4.
     * For position 9 start at song 2 to fit song 9 in the eighth slot. */
    if (collection_row < 0) {
        int start = map.queue->directories;
        int offset = app_state.queue.position - 1;
        songs = (ListCursor){.listing = map.queue, .selected = start + offset,
                             .first = start + (offset < ROWS ? 0 : offset - ROWS + 1)};
        /* The queue already holds the exact order, including repeats. */
        return 1;
    }
    songs = (ListCursor){0};
    FolderKind kind = collection_row < collections.mixes ? CUSTOM_LIST : ALBUM_FOLDER;
    /* Protect Browse and the playing queue until the new songs arrive. */
    if (!file_worker_scan(folder_queue_scan_target(browser.listing), collections_path(collection_row), kind))
        songs.notice = FOLDER_OPEN_ERROR;
    return 1;
}

/**
 * @brief Keep the open album and selection aligned with a refreshed index.
 *
 * Suppose a new mix appears above Kaizin. The file worker moves Kaizin's
 * cursor down one row, but the open songs keep their own names. If the
 * folder vanished, return to the collection list without stopping music
 * or letting the next menu edit another list at the same row number.
 * @return One when the screen may need repainting, zero while waiting.
 */
int file_browser_refresh(void) {
    /* A confirmation dialog can still refer to an old filename.
     * Defer the swap until the menu has released every borrowed name. */
    if (playlist_menu_active()) return 0;
    int change = file_worker_publish(&collection_row);
    /* Most frames have no new library and need no scrolling calculations. */
    if (!change) return 0;
    /* A removed item no longer has a safe parent row. Do not free its
     * songs here since the audio queue may still be using that list. */
    if (change == 2) {
        inside = 0;
        songs = (ListCursor){0};
    }
    collection_first = 0;
    /* Preserve -1 for the current queue or the initial top position.
     * Only an ordinary row may need to scroll past a new heading. */
    if (collection_row >= 0) update_collections(0);
    return 1;
}

/**
 * @brief Move the highlight, go back, open a folder or start a song.
 *
 * Read this in the order a press takes effect. Left or Circle works while we
 * are waiting for rows. With a list, Up and Down move the highlight first.
 * If it would leave the window, move the window just enough to keep it
 * visible. Cross acts on any resulting row. Right accepts folders only.
 * START uses the highlighted song even if a different one is playing.
 *
 * Choosing a song leaves Files open. The bottom line changes to show what is
 * playing. Main handles the request to show that song before calling us,
 * so a shoulder press cannot move the highlight at the same time.
 *
 * @param actions Requests for this turn. Several InputAction bits can be set.
 * @return 1 for a changed view or a new selection, 0 for no visible action.
 */
int file_browser_screen_update(unsigned int actions) {
    int playlist = app_state.active_screen == PLAYLIST;
    /* The top level chooses a list. Its rows can never start a song. */
    if (playlist && !inside) return update_collections(actions);
    ListCursor *view = playlist ? &songs : &browser;
    /* A private queue may have replaced the original album while
     * Browse was active. Rebind its shortcut before accepting input. */
    if (playlist && collection_row < 0 && songs.listing != folder_queue_current()) file_browser_sync_queue();
    /* Leave the mix without changing Browse or the playing queue. */
    if (playlist && (actions & ACTION_BACK)) {
        inside = 0;
        songs = (ListCursor){0};
        /* Playing the first song may have inserted two lines above
         * this album. Keep its highlight in the eight visible slots. */
        update_collections(0);
        return 1;
    }
    /* Handle Back before looking at the rows. Even a slow or empty
     * folder has a path we can use to find its parent. */
    if (actions & ACTION_BACK) {
        char *slash = strrchr(folder, '/');
        /* Both Memory Stick roots contain slashes. At either root or
         * the local MUSIC directory, keep the current list and any scan
         * in flight. Otherwise we could leave the user on a blank screen. */
        if (!slash || !strcmp(folder, MUSIC_ROOT) || !strcmp(folder, PSP_MUSIC_ROOT)) {
            return 0;
        }
        /* Save the highlighted name before the worker can reuse the
         * rows. Leave an existing match alone. Going up twice from
         * Jazz/Dawn.mp3 must not shorten that memory to just Jazz. */
        if (view->listing && view->listing->count) {
            /* A different selection replaces the last path. Both names
             * fit by construction, including the slash and final zero. */
            if (remembered_row(view->listing) != view->selected) {
                snprintf(last_item, sizeof(last_item), "%s/%s",
                         folder, view->listing->entries[view->selected].name);
            }
        } else {
            /* An empty or loading list has no selected name to append. */
            size_t length = strlen(folder);
            /* Keep a deeper match during rapid Back presses. Otherwise
             * remember this folder so its parent can highlight it. */
            if (strncmp(last_item, folder, length) || last_item[length] != '/')
                strcpy(last_item, folder);
        }
        /* Replacing the final slash with zero turns MUSIC/Jazz into
         * MUSIC. Return before a simultaneous Cross can act on old rows. */
        *slash = 0;
        file_browser_open();
        return 1;
    }
    /* A missing or empty list has no row zero to select. For a real list
     * keep the old selection in previous so we can tell main if the blue
     * highlight moved. */
    if (!view->listing || !view->listing->count) return 0;
    /* The menu copies the folder or song path now. An automatic track change can
     * then release a borrowed queue without changing what we save. */
    if (actions & ACTION_CONTEXT) {
        /* A shortcut can borrow the very same rows as a saved mix.
         * Choose by the open screen, never by guessing from a filename. */
        int source = playlist && collection_row < collections.mixes ? collection_row : -2;
        return playlist_menu_song(view->listing, view->selected, source);
    }
    int count = view->listing->count;
    int previous = view->selected;
    /* Browse shows directories. A Playlist opened from its queue begins
     * at the first song and must never navigate into a directory. */
    int top = playlist ? view->listing->directories : 0;
    /* Stop Up at the first visible choice even when top is greater than zero. */
    if ((actions & ACTION_UP) && view->selected > top) view->selected--;
    /* Moving down is valid only when the next row exists. count is one past
     * the final valid index. */
    if ((actions & ACTION_DOWN) && view->selected + 1 < count) view->selected++;
    /* Keep the cursor inside [first, first + ROWS). Scrolling down places
     * the selection in the last visible slot. */
    if (view->selected < view->first) view->first = view->selected;
    /* With first at 0, the eight visible rows are 0 through 7. Moving to
     * row 8 should make first equal to 1. The +1 is what keeps the newly
     * selected row inside the window. */
    if (view->selected >= view->first + ROWS) view->first = view->selected - ROWS + 1;
    /* Right and Cross share the path checks and scan for a folder. */
    if (actions & (ACTION_CONFIRM | ACTION_OPEN_FOLDER)) {
        const MusicEntry *entry = &view->listing->entries[view->selected];
        /* The folder field is zero for a song. The ! flips that to true,
         * so this branch handles music. Only directories reach the
         * path-building code below. */
        if (!entry->folder) {
            /* Right alone must never start, pause or replace a song. If a
             * diagonal press also moved the highlight, redraw just for that. */
            if (!(actions & ACTION_CONFIRM)) return view->selected != previous;
            /* Keep the current music and cursor intact. In particular
             * do not replace the queue before discovering there is
             * nothing to play. START above can still show this file. */
            if (entry->format == AUDIO_UNSUPPORTED) return 0;
            /* A second Cross on the same file should leave its decoder
             * and playback position intact. Stopped, finished and failed
             * selections must still be able to start normally below. */
            if (can_toggle_selected(view->listing, view->selected, mp3_state())) {
                mp3_toggle_pause();
                view->notice = FOLDER_OK;
                /* Redraw the status and key legend without reloading tags. */
                return 1;
            }
            /* Give the queue the whole list and the selected row. Success
             * clears any old message. Failure displays the browser's
             * existing warning. */
            view->notice = folder_queue_start(view->listing, view->selected) ? FOLDER_OK : FOLDER_LONG_PATH;
            /* A new selection from Browse gives the shortcut first
             * focus. Leave a separately opened Playlist album alone. */
            if (!playlist && !inside && view->notice == FOLDER_OK) {
                collection_row = -1;
                collection_first = 0;
            }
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
            if (view->notice == FOLDER_LONG_PATH) return view->selected != previous;
            view->notice = FOLDER_LONG_PATH;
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
    return view->selected != previous;
}

/**
 * @brief Find a queued album's miniature even when Browse supplied the rows.
 *
 * Two artists may both have an album called Live. Compare the full folder
 * path. Remember the last successful index so regular redraws need only
 * one comparison. Refresh can move an album or shorten the list.
 * @param path Borrowed album directory from the playing order.
 * @return Published index or -1 when a full catalog left this album out.
 */
static int queued_album(const char *path) {
    static int last = -1; /* Main remembers one index, never a reusable folder address. */
    /* Check the new length before reading a slot from the previous list. */
    if (last >= 0 && last < collections.albums && !strcmp(path, collections.paths[last])) return last;
    /* Skip mixes and try one album per pass until a match or the end. */
    for (int i = 0; i < collections.albums; ++i) {
        /* Save the match for next frame and stop looking immediately. */
        if (!strcmp(path, collections.paths[i])) {
            last = i;
            return i;
        }
    }
    /* The folder icon is still safe for an unindexed album. */
    return -1;
}

/**
 * @brief Draw one section heading or one selectable Playlist row.
 *
 * When Loop is on, keep its icon beside Now Playing. Centering the
 * whole label and icon together keeps the two horizontal rules equal.
 *
 * The shortcut uses the same drawings as the ordinary rows below it.
 * Its path comes from the playing order, so moving through Browse cannot
 * replace a mix badge with the current song's album cover.
 * @param line Visual line including headings, counted from zero.
 * @param y Top LCD pixel of the 20-pixel row.
 * @param active One for the highlighted item.
 * @param map First item lines and the queue for this frame.
 */
static void draw_collection(int line, int y, int active, CollectionLayout map) {
    const char *text = NULL; /* A missing caption means this is a selectable row. */
    /* Each present section puts its label just above the first item.
     * Check the group size so a missing group cannot steal another line. */
    if (map.queue && !line) text = ui.now_playing;
    /* A lone ordinary group has no heading. */
    if (map.headings && collections.mixes && line == map.mixes - 1) text = ui.playlists;
    /* Albums occupy the remaining lines, if any. */
    if (map.headings && map.albums < map.lines && line == map.albums - 1) text = ui.albums;
    /* Only the first heading can show a repeat symbol. */
    if (text) {
        /* The loop belongs only to the very first heading. Center the
         * words and icon as one group so the two rules stay balanced.
         *   rule | 12 gap | title | 5 gap | 12 icon | 12 gap | rule */
        int loop = map.queue && !line && app_state.repeat != REPEAT_OFF;
        int width = 7 * (int)strlen(text); /* One byte per translated glyph. */
        int x = (480 - width - (loop ? 17 : 0)) / 2;
        /* Repeat the designer's line on either side. Subtract the left
         * margin (14) and the gap (12) from the centered title position.
         * With a long translation the title can leave no room for lines. */
        int span = x - 26;
        /* When the sheet is unavailable, the heading alone still identifies
         * the group. Both strips have the same owner and the same length. */
        if (span > 0) {
            framebuffer_strip(BACKGROUND_DIVIDER, 14, y + 10, 0, span);
            framebuffer_strip(BACKGROUND_DIVIDER, 492 - x, y + 10, 0, span);
        }
        framebuffer_text(x, y + 6, text, MUTED);
        /* Icon coordinates name its center, six pixels beyond the gap. */
        if (loop) {
            /* The same 12-pixel slot fits plain arrows or arrows with a 1. */
            ThemeIcon icon = app_state.repeat == REPEAT_ONE ? ICON_LOOP_ONE : ICON_LOOP;
            framebuffer_icon(icon, x + width + 11, y + 10);
        }
        return;
    }
    /* For a shortcut the path and kind are known even if the catalog
     * filled up. Only an album picture needs its ordinary catalog index. */
    int shortcut = map.queue && line == 1;
    int mix = shortcut ? map.queue->kind == CUSTOM_LIST : line < map.albums;
    int index = -1; /* A shortcut to a mix needs no catalog lookup. */
    const char *path;
    /* A shortcut always names the source of the queue. */
    if (shortcut) {
        path = map.queue->path;
        /* An edited or restored queue keeps its original label. Look
         * at the suffix to keep the M3U badge without linking the file. */
        if (map.queue->kind == RAM_QUEUE) {
            const char *dot = strrchr(path, '.');
            mix = dot && (!strcasecmp(dot, ".m3u8") || !strcasecmp(dot, ".m3u"));
        }
        /* Only folders have cached album pictures. */
        if (!mix) index = queued_album(path);
    } else {
        /* A mix has a visible item number. A thumbnail always uses the
         * same album slot even when the playlist count changes. */
        index = mix ? line - map.mixes : line - map.albums;
        path = mix ? collections_path(index) : collections.paths[index];
    }
    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    TextureRegion tile; /* Only a successful lookup initializes these coordinates. */
    size_t bytes = strlen(name); /* Exclude the mix extension before translating. */
    /* Hide the extension in the caption. The stored path stays intact. */
    if (mix) {
        const char *dot = strrchr(name, '.');
        /* Keep all bytes before the last dot, even for wide characters. */
        if (dot && dot > name) bytes = dot - name;
        /* Discovery accepts both extensions in any letter case. Read
         * the real suffix before clipping the caption. Walk.M3U and
         * Walk.m3u8 must stay distinguishable even on the blue row. */
        if (dot && !strcasecmp(dot, ".m3u")) {
            framebuffer_icon(active ? ICON_M3U_SELECTED : ICON_M3U, 20, y + 10);
        } else {
            /* The only other extension admitted by the scan is M3U8. */
            framebuffer_icon(active ? ICON_M3U8_SELECTED : ICON_M3U8, 20, y + 10);
        }
    } else if (index >= 0 && cover_tile(index, line, &tile)) {
        /* Two pixels of breathing space remain above and below the picture. */
        framebuffer_draw_region(12, y + 2, &tile);
    } else {
        /* A missing or pending picture never hides the album name. */
        framebuffer_icon(active ? ICON_FOLDER_SELECTED : ICON_FOLDER, 20, y + 10);
    }
    char label[3 * 58 + 1]; /* Even a three-byte symbol per step fits. */
    music_filename(label, sizeof(label), name, bytes);
    framebuffer_music(40, y + 6, label, 58, active ? SELECTED_TEXT : INK, 0);
    framebuffer_text(460, y + 6, ui.arrow, active ? SELECTED_TEXT : ACCENT);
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
     *       │ L  Now Playing  Playlist  Browse  Settings  R │
     *    27 ├───────────────────────┴───────────────────────┤
     *       │  Folder                         Up Down  6/12 │
     *    51 ├───────────────────────────────────────────────┤
     *       │  slot 0 = entries[first]                      │
     *    71 │  slot 1                 each row is 20 high   │
     *       │   ...                                         │
     *   191 │  slot 7 ends at y = 210                       │
     *   213 ├───────────────────────────────────────────────┤
     *   226 │  Current song                     Art   00:47 │
     *   255 │  Open    Up    Pause    Stop   Folders  Menu  │
     *   271 └───────────────────────────────────────────────┘
     *
     * The counter follows the highlighted row. The bottom song comes
     * from the playing list even when the two lists are different. */
    /* line is a temporary string. The drawing code reads it immediately
     * and saves the letters' positions. We can therefore reuse the same
     * storage for the next row. Allow three bytes per visible step. */
    char line[3 * 58 + 1];
    /* Use the same geometry and footer in both tabs. A root has no
     * MusicFolder. Never read its counters while the worker sorts them. */
    int playlist = app_state.active_screen == PLAYLIST;
    /* A new song chosen in Browse can have replaced the shortcut’s
     * old rows. Refresh before drawing, even before the first key. */
    if (playlist && songs.listing != folder_queue_current()) file_browser_sync_queue();
    int root = playlist && !inside;
    const ListCursor *view = playlist ? &songs : &browser;
    const MusicFolder *listing = view->listing;
    FolderNotice notice = view->notice;
    int ready = file_browser_ready();
    /* Keep published names untouched. A shortcut adds one selectable
     * item. A Browse queue can include folders before the first song,
     * so keep absolute row numbers for drawing but omit folders in 2/8. */
    CollectionLayout map = root && ready ? collection_layout() : (CollectionLayout){0};
    int extra = map.queue != NULL;
    int skip = playlist && listing ? listing->directories : 0;
    int count = root && ready ? collections.count + extra : listing ? listing->count - skip : 0;
    int truncated = root && ready ? collections.truncated : listing && listing->truncated;
    /* Before any press, -1 means start at the top even with no queue. */
    int item = !extra && collection_row < 0 ? 0 : collection_row;
    int selected = root ? item + extra : view->selected;
    int first = root ? collection_first : view->first;
    int highlight = root && count ? collection_line(map, item) : selected;
    int lines = root ? map.lines : count + skip;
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
            int active = count && first + slot == highlight;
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
    /* Use the mix name or album directory without disturbing Browse. */
    const char *title = !playlist ? folder : root ? ui.music :
                        listing ? listing->path : collections_path(collection_row);
    const char *slash = strrchr(title, '/');
    const char *base = slash ? slash + 1 : title;
    /* A translated header already uses SDK accents. Only real names
     * need decoding from the filesystem's character set. */
    if (root) framebuffer_text(12, 35, title, INK);
    /* A folder name must end before the Up and Down buttons. */
    else {
        music_filename(line, sizeof(line), base, strlen(base));
        framebuffer_music(12, 35, line, 49, INK, 0);
    }
    /* Up and Down only have a job when there is another row to reach. */
    if (count > 1) {
        framebuffer_button(NAV_UP, 371, 39);
        framebuffer_button(NAV_DOWN, 390, 39);
    }
    /* The listener counts from one. An empty list has no first item.
     * Leave room for 128/128+ when more entries exist than we can keep. */
    snprintf(line, sizeof(line), "%d/%d%s", count ? selected - skip + 1 : 0, count, truncated ? "+" : "");
    framebuffer_text(468 - 7 * (int)strlen(line), 35, line, MUTED);
    /* Loading can finish with songs or an empty list. Wait before suggesting files. */
    if (!ready) {
        /* A scan still in progress is different from an empty list. */
        framebuffer_text(24, 101, ui.loading, INK);
    } else if (!count && listing && listing->kind == CUSTOM_LIST) {
        /* Playlist 01 starts with just a header. Adding music to the
         * card and restarting cannot add a line to this particular mix. */
        framebuffer_text(24, 101, ui.empty_mix, INK);
    } else if (!count) {
        /* The walk completed without finding any songs. */
        framebuffer_text(24, 101, ui.empty_folder, INK);
        framebuffer_text(24, 121, ui.add_songs, MUTED);
    }
    /* Start at first. Stop when we either run out of entries or have
     * drawn eight rows. On each turn subtract first to turn a list index
     * into a screen position. */
    for (int i = first; i < lines && i < first + ROWS; i++) {
        int y = LIST_TOP + (i - first) * ROW_HEIGHT;

        /* Compare list positions, so scrolling down leaves one active row. */
        int active = highlight == i;
        /* The normal path already painted the selection. Only the
         * fallback needs a blue rectangle behind the selected name. */
        if (!themed && active) {
            framebuffer_fill_rect(0, y, 480, ROW_HEIGHT, ACCENT);
        }
        /* A collection line can be a heading and has no MusicEntry. */
        if (root) {
            draw_collection(i, y, active, map);
            continue;
        }
        const MusicEntry *entry = &listing->entries[i];
        /* A folder uses the full label area and ends in an arrow.
         * A song reserves space for its number, notes and format. */
        if (entry->folder) {
            /* At most 58 letters fit before the arrow. Preserve dots in
             * folder names, even when a folder itself ends in .mp3. */
            framebuffer_icon(active ? ICON_FOLDER_SELECTED : ICON_FOLDER, 20, y + 10);
            music_filename(line, sizeof(line), entry->name, strlen(entry->name));
            framebuffer_music(40, y + 6, line, 58, active ? SELECTED_TEXT : INK, 0);
            framebuffer_text(460, y + 6, ui.arrow, active ? SELECTED_TEXT : ACCENT);
        } else {
            /* LCD coordinates for one 20-pixel song row. The right
             * edge of each interval belongs to the gap after it.
             *
             *     [12,34)   [36,52)    [60,404)        [412,468)
             *        128       ♫       First song       ! 48k FLAC
             *     text y+6  y..y+19    49 letters      y+5..y+14
             *
             * A mono row has MONO [404,424), rate [426,446)
             * and HE-AAC2 [448,478). The last two columns stay clear.
             * Remove the folder count so the first song is always 01.
             * The same space fits the last possible song, number 128. */
            snprintf(line, sizeof(line), "%02d", i - listing->directories + 1);
            framebuffer_text(12, y + 6, line, active ? SELECTED_TEXT : MUTED);
            framebuffer_icon(active ? ICON_SONG_SELECTED : ICON_SONG, 44, y + 10);
            /* In Live.2026.FLAC only the last dot starts the suffix.
             * Keep every byte in the queue so Cross can still open it. */
            const char *dot = strrchr(entry->name, '.');
            /* With both warnings the chip starts at 390. A title of
             * 47 letters ends at 60 + 47 × 7 = 389, just clear of it.
             * Other songs keep all 49 positions up to MONO at 404. */
            int limit = entry->mono && song_uses_cpu(entry->format) ? 47 : 49;
            /* FFmpeg moves the chip to 398, or 376 with MONO.
             * At seven pixels per letter, 48 letters end at 396
             * and 45 end at 375. Shorten only the displayed name. */
            if (audio_uses_ffmpeg(entry->format)) limit = entry->mono ? 45 : 48;
            /* For a rejected song show the extension too. Spanish needs
             * 13 × 7 pixels ending at 470. A 45-letter name ends at
             * 60 + 45 × 7 = 375, four pixels before the warning. */
            if (entry->format == AUDIO_UNSUPPORTED) {
                limit = 45;
                dot = NULL;
            }
            /* On playable rows hide only the final extension. */
            size_t bytes = dot ? (size_t)(dot - entry->name) : strlen(entry->name);
            song_badges(entry->format, entry->rate, entry->mono, active, 412, y + 10);
            music_filename(line, sizeof(line), entry->name, bytes);
            framebuffer_music(60, y + 6, line, limit, active ? SELECTED_TEXT : INK, 0);
        }
    }

    /* The playback states are numbered from zero. Use that number to pick
     * the matching word in labels. Changing the order of the enum would
     * also require changing this list. */
    PlaybackState status = app_state.playback;
    const char *labels[] = {ui.ready, ui.opening, ui.playing, ui.paused, ui.finished, ui.cannot_play};
    unsigned int elapsed = app_state.elapsed;
    /* Idle shows just its label. An active or completed attempt also shows
     * the saved queue position and filename, independent of the cursor. */
    if (status == PLAYBACK_IDLE) {
        snprintf(line, sizeof(line), "%s", labels[status]);
    } else {
        /* Once playback has a state to report, use the queue's saved filename.
         * The highlighted row may belong to another folder entirely. */
        size_t used = snprintf(line, sizeof(line), "%s  %d/%d  ", labels[status],
                               app_state.queue.position, app_state.queue.count);
        /* End the filename on a complete letter. The status is already
         * translated, so only decode the bytes after the queue count. */
        if (used < sizeof(line)) {
            const char *name = mp3_name();
            music_filename(line + used, sizeof(line) - used, name, strlen(name));
            line[used + music_prefix(line + used, 32)] = 0;
        }
    }
    /* A directory notice temporarily replaces the playback summary.
     * Even the longest folder error fits in the space before Art. */
    static const char *const errors[] = {
        [FOLDER_OPEN_ERROR] = ui.folder_open_error,
        [FOLDER_READ_ERROR] = ui.folder_read_error,
        [FOLDER_LONG_PATH] = ui.long_path
    };
    /* When Art is moving, stop at 47 steps before its dots. Otherwise
     * all 56 steps up to the clock are available to the filename. */
    framebuffer_music(12, 226, notice ? errors[notice] : line, app_state.art_phase ? 47 : 56, INK, 0);
    /* An error or Ready has no useful time to show. Otherwise 94 divided
     * by 60 gives 1 minute and 94 % 60 gives 34 seconds. The 02 in %02u
     * puts a zero before a single digit, giving 01:34. */
    if (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR) {
        snprintf(line, sizeof(line), "%02u:%02u", elapsed / 60, elapsed % 60);
        framebuffer_text(416, 226, line, ACCENT);
    }
    /* The six groups share one center line at y = 255. The D-pad pair
     * and the wider START label need more room than the round buttons.
     * Confirm follows the selected row. Play/Pause always controls playback. */
    framebuffer_button(NAV_CONFIRM, 21, 255);
    /* There is no parent above the collection list. */
    if (!root) framebuffer_button(NAV_BACK, 92, 255);
    /* Subir takes five cells instead of two for Up. Move the Square
     * group six pixels into the spare space before Triangle. Its longest
     * label then ends at 173 + 6 × 7 = 215, before Triangle at 233. */
    int square_x = strlen(ui.up) > 4 ? 158 : 152;
    framebuffer_button(NAV_PLAY_PAUSE, square_x, 255);
    framebuffer_button(NAV_STOP, 233, 255);
    /* Right opens a collection. Within an album only Back applies. */
    if (!playlist || root) {
        /* Only Browse can go both up and down a directory tree. */
        if (!root) framebuffer_button(NAV_PARENT, 306, 255);
        framebuffer_button(NAV_OPEN_FOLDER, 326, 255);
        framebuffer_text(341, 251, root ? ui.open : ui.folders, MUTED);
    }
    framebuffer_binding(NAV_CONTEXT, 422, 255, MUTED);
    /* Keep the legend in step with the input rule. Resume and Seguir are six letters
     * wide, ending before the Circle key. Other rows still say Open. */
    const char *confirm = ui.open;
    if (can_toggle_selected(listing, selected, status)) {
        /* Name the action the listener can take next. */
        confirm = status == PLAYBACK_PLAYING ? ui.pause : ui.resume_short;
    }
    framebuffer_text(36, 251, confirm, MUTED);
    /* Keep the same gap as the hidden Circle drawing above. */
    if (!root) framebuffer_text(107, 251, ui.up, MUTED);
    framebuffer_text(square_x + 15, 251, status == PLAYBACK_PAUSED ? ui.resume_short : ui.pause, MUTED);
    framebuffer_text(248, 251, ui.stop, MUTED);
    framebuffer_text(442, 251, ui.menu, MUTED);
}

/**
 * @brief Keep the selection visible when playlist headings come and go.
 *
 * With only albums, the first Create adds two headings. Removing the
 * last mix takes both away. Fit the new item using the ordinary scrolling
 * rules without sending any button to the underlying songs.
 * @param result Worker confirmation or a negative file error.
 */
void file_browser_edit_done(int result) {
    collection_row = playlist_menu_finish(result, collection_row);
    /* Recompute from the top only after the set of rows changed. */
    if (result == 1) {
        collection_first = 0;
        update_collections(0);
    }
}

/**
 * @brief Remove the shortcut when the last song ends on any tab.
 *
 * Main calls this after clearing the queue. If the listener opened
 * the shortcut, return to the normal collection list. A separately
 * opened album or mix still belongs to the listener. Keep it open,
 * even when it happens to contain the last song.
 */
void file_browser_queue_ended(void) {
    /* Only the shortcut uses item -1. Its rows lose their purpose at
     * the end, so release the tab's reference and show the top again. */
    if (collection_row < 0) {
        inside = 0;
        songs = (ListCursor){0};
        collection_first = 0;
    }
    /* Ordinary items keep their catalog indices. Fit the highlight
     * around the remaining headings without sending an Open command. */
    update_collections(0);
}

/**
 * @brief Keep an open shortcut attached to the playing list after an edit.
 *
 * An album copied from Browse drops its leading folders. For example,
 * song 2 moves from index 4 to index 1 if there were three folders.
 * Center attention on the current song, and never change a
 * separately opened album just because its name matches the queue.
 */
void file_browser_sync_queue(void) {
    const MusicFolder *queue = folder_queue_current();
    /* Only the shortcut has row -1. Ordinary user selections stay put. */
    if (!inside || collection_row >= 0 || !queue) return;
    /* A new order can also arrive from choosing another folder. Reset
     * to its actual playing position, always within the visible window. */
    int index = queue->directories + app_state.queue.position - 1;
    int first = index - ROWS + 1;
    songs = (ListCursor){.listing = queue, .selected = index,
                         .first = first < queue->directories ? queue->directories : first};
}

/**
 * @brief Reread a saved list after adding a song from either tab.
 *
 * The listener may be looking at Walk in Playlist while adding to it
 * from Browse. Ask the worker for fresh rows in the usual free slot.
 * The Now Playing shortcut has index -1 and keeps its independent order.
 * @param path Exact destination path, borrowed for this main-thread call.
 */
void file_browser_refresh_mix(const char *path) {
    /* Another mix, an album and the root all keep their own cursors. */
    if (!inside || collection_row < 0 || !songs.listing ||
        songs.listing->kind != CUSTOM_LIST || strcmp(songs.listing->path, path)) return;
    /* The normal open command also protects the playing list during the scan. */
    update_collections(ACTION_CONFIRM);
}
