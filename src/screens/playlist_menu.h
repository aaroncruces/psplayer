/**
 * @file playlist_menu.h
 * @brief Open options for the highlighted item without opening its songs.
 *
 * On the main thread, send START with the actual row from the Playlist
 * root, or call playlist_menu_song on a song or folder in Browse or Playlist. Once
 * active, give this menu the controller until it closes. Draw it after
 * the list. While typing, replace the list with a dark screen. Pass
 * playlist_menu_overlay to the final buffer swap so the PSP can draw
 * its own keyboard over the finished picture.
 *
 * Pass row -1 from Now Playing for Shuffle and Repeat. The shortcut
 * offers the same two actions plus Save as new playlist.
 * Repeat opens on the current mode. Cross applies it to this queue,
 * while Back returns to the same menu row without changing playback.
 * With an existing M3U8 the listener may also confirm replacement. Both copy
 * all songs independently of the playing queue.
 *
 * Song information takes a copy of the selected path. Continue calling
 * playlist_menu_update even with no input so the panel can display the
 * answer. Back cancels the view without changing the song or the queue.
 *
 * A confirmed file edit keeps the menu open and holds its filename until the
 * file worker answers. Hand that result to playlist_menu_finish once.
 * The returned row belongs to the updated catalog, never a song queue.
 */
#pragma once

#include "files/music_folder.h"

/* START without a row offers Exit alone. Keep -1 for the queue. */
enum { MENU_NO_ITEM = -2 };

/**
 * @brief Open the single Exit confirmation from Settings or a START menu.
 *
 * Call from the main thread after the first Exit choice. Keep dispatching
 * readings through playlist_menu_update. Back restores the previous page,
 * while a fresh Confirm asks main to save the session and close the app.
 */
void playlist_menu_exit(void);

/**
 * @brief Show actions for a song or a Browse folder without playing it.
 *
 * Call once for START on a loaded row. The menu copies its path before
 * returning. Cross on Add opens destinations. Now Playing comes first
 * when available. Folders contribute direct songs in Browse order.
 * Pass the open list number so Remove can distinguish a saved mix
 * from a queue that happens to share its name. For instance, remove
 * row 2 from the shortcut to change only the private copy.
 * @param listing Borrowed rows from Browse, an opened list or a queue.
 * @param source Saved mix index, -1 inside Now Playing, -2 in Browse or albums.
 * @param row Valid index into listing, including any leading folders.
 * @return One to redraw the menu, zero during an unfinished scan.
 */
int playlist_menu_song(const MusicFolder *listing, int row, int source);

/**
 * @brief Check who owns buttons and the idle countdown.
 *
 * Even an error or a confirmation protects the list underneath it.
 * @return One from opening through dismissal, zero for ordinary navigation.
 */
int playlist_menu_active(void);

/**
 * @brief Check whether Sony's keyboard still owns the screen.
 *
 * While true, draw only a dark background and advance the keyboard at
 * swap time. Do not wait for a player button reading before drawing.
 * Once false, send one normal sample to the menu to collect the answer.
 *
 * @return One from a successful start until the firmware releases the field.
 */
int playlist_menu_typing(void);

/**
 * @brief Open options or handle one reading while the menu owns input.
 *
 * Call even on quiet turns, except while playlist_menu_typing() is true.
 * The menu remembers the original item while it waits for confirmation.
 * On the player a live queue can open even while the library is still
 * being discovered, because Shuffle and Repeat need no catalog paths.
 * @param actions Buttons translated by controls_read(), possibly zero.
 * @param active Button activity from the same sample, including release.
 * @param row Ordinary root item, -1 for the shortcut or MENU_NO_ITEM for Exit alone.
 * @return One to draw the next menu frame or reveal the underlying list.
 */
int playlist_menu_update(unsigned int actions, int row, int active);

/**
 * @brief Finish the pending edit after the file worker releases its path.
 *
 * Commit a successful change once. Failure leaves the old rows available
 * and displays an explanation until the listener dismisses it.
 * @param result Nonzero edit field from the worker.
 * @param row Current selection to preserve on failure.
 * @return Item to highlight, or -1 for the shortcut or an empty catalog.
 */
int playlist_menu_finish(int result, int row);

/**
 * @brief Draw the list of choices over an already drawn tab.
 *
 * Main calls this inside the current graphics command list. No card reads
 * or keyboard updates belong inside this drawing pass.
 */
void playlist_menu_render(void);

/**
 * @brief Advance the PSP keyboard between drawing and displaying a frame.
 *
 * Use as the graphics overlay callback. Main must keep drawing every
 * frame while the firmware owns the text field, even without button input.
 */
void playlist_menu_overlay(void);
