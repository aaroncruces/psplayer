/**
 * @file now_playing.h
 * @brief Tell Now Playing what the listener pressed and when to draw again.
 *
 * There are two useful ways to read a button. For HOLD we want to know
 * whether the switch is still on. For Cross we want to know whether it just
 * went down. Pass the HOLD position to now_playing_poll() and the single
 * action chosen by controls_read() to now_playing_update().
 *
 * Main handles L and R before calling this screen. Circle opens Browse
 * directly even when there is no song. Stop keeps the last song available.
 * A repeat symbol beside the song count follows the active queue.
 * Main combines requests from both calls with changes to the song or clock.
 * It can then draw once, even if several things happened together.
 */
#pragma once

#include "input/controls.h"

/**
 * @brief Check whether the headphones, HOLD switch or volume display
 *        changed.
 *
 * Call on each turn while Now Playing is visible, including turns with no
 * new presses. A return of one means a displayed device value changed.
 *
 * @param hold Current position of the physical HOLD switch, 1 for on or 0 for off.
 * @return 1 if the indicators changed, otherwise 0.
 */
int now_playing_poll(int hold);

/**
 * @brief Apply one playback or navigation action on Now Playing.
 *
 * Send each press once. A zero result can still mean the player received a
 * command. Main checks playback separately and draws when that command
 * actually changes the state. From Ready or Pause a successful skip
 * selects a silent song and updates the in-memory exit bookmark.
 * A blocked skip leaves the old selection and pause intact.
 *
 * @param action One Now Playing action from controls_read().
 * @return 1 for navigation or a changed selection. Main detects playback changes.
 */
int now_playing_update(InputAction action);

/**
 * @brief Draw the title bar, song information, controls and clock for one
 *        frame.
 *
 * Call inside a drawing frame after main accepts any new song details or
 * playback state. Missing information has a visible fallback. Drawing never
 * waits for an MP3 or picture to finish loading. During a skip the
 * status may show Loading while the center label stays on Pause.
 * An empty queue shows the shared tab bar and No song selected.
 * If opening fails, the next draw offers Play so the listener can retry.
 */
void now_playing_render(void);
