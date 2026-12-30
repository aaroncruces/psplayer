/**
 * @file settings_screen.h
 * @brief Choose launch behavior, interface language and idle delay from the Settings tab.
 *
 * Theme lists the installed folders. While the new sheets load, the
 * current design remains visible. Call settings_screen_theme_done on
 * main after accepting or rejecting the complete worker reply.
 *
 * Force rebuild cache opens a confirmation on Cancel. Choose Rebuild
 * to send one request to the file worker. Keep drawing normally while
 * music plays. The footer reports progress and any incomplete pass.
 * When the check finds an unusable resource, the row says Check file.
 * Highlight it to see the first path to repair.
 *
 * Under Controls, open Navigation or Now Playing to choose a key.
 * Pressing Square for Play moves Stop to the previous Play button.
 * Main redraws both labels in bold. Exit saves the new bindings.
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
 * Call these functions on the main thread. They borrow the existing theme
 * during drawing. Confirming a new language reads its dictionary once.
 * The player keeps the same song and queue while labels change.
 */
#pragma once

/**
 * @brief Apply one new Settings button press.
 *
 * Use the action from controls_read(). Cross and Right both arrive as
 * Confirm. Cancel with Circle or Left. Up from the first row goes to
 * the last and Down returns to the first. Main handles L and R itself.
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


/**
 * @brief Clear temporary feedback for a new visit to the button list.
 *
 * Call before changing tabs on main. Keep the cursor and the live
 * assignments but start a fresh comparison when reopening this view.
 */
void settings_screen_reset_feedback(void);


/**
 * @brief Complete the pending Theme action on main before redrawing.
 *
 * Keep the picker open for comparing designs. If a load fails, the
 * old Current marker remains and the footer explains the failure.
 * @param success Nonzero once all replacement pages have been installed.
 */
void settings_screen_theme_done(int success);
