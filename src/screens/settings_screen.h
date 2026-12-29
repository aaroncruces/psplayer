/**
 * @file settings_screen.h
 * @brief Choose launch behavior, interface language and idle delay from the Settings tab.
 *
 * Main sends this screen a single navigation action while Settings is
 * visible. The fourth row opens HOLD behavior. Inside it choose how
 * long to ignore an accidental POWER push or whether to use sound keys.
 * Back first cancels a preview, then returns to that fourth row.
 * From Display, Right opens the list and Down highlights a longer
 * delay. Only confirming that row changes the live timer. Back leaves
 * the previous choice in effect. Playback works the same way, except its
 * confirmed choice affects only the next launch. With song 3 saved,
 * restarting the playlist selects song 1 while restarting the last
 * song keeps song 3. Main saves the result on normal exit.
 *
 * Call both functions on the main thread. They borrow the existing theme
 * during drawing. Confirming a new language reads its dictionary once.
 * The player keeps the same song and queue while labels change.
 */
#pragma once

/**
 * @brief Apply one new Settings button press.
 *
 * Use the action from controls_read(). Cross and Right both arrive as
 * Confirm. Cancel with Circle or Left. Up at the top and Down at the
 * bottom leave the highlight where it is. Main handles L and R itself.
 *
 * @param action One InputAction value, or zero for no new press.
 * @return 1 if the view needs a new picture, 0 when nothing changed.
 */
int settings_screen_update(unsigned int action);

/**
 * @brief Draw the categories or the available choices, including HOLD options.
 *
 * Call between framebuffer_begin_frame() and framebuffer_swap_buffers().
 * The highlight shows the cursor. Current stays next to the applied
 * choice until confirmation. With missing pictures, solid rows and the
 * same text still let the listener choose a setting.
 */
void settings_screen_render(void);
