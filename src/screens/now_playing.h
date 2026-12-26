/**
 * @file
 * @brief Controls and display for the selected track on the UI thread.
 *
 * The queue retains the selection. TrackInfo supplies text and cover pixels.
 * The MP3 worker supplies playback state and elapsed time.
 */
#pragma once

/**
 * @brief Refresh the UI's cached PSP indicators at a limited rate.
 * @param buttons Complete current controller mask, including HOLD.
 * @return 1 if the indicators changed, otherwise 0.
 */
int now_playing_poll(unsigned int buttons);

/**
 * @brief Dispatch a single action on the Now Playing screen.
 * @param pressed Bitmask of newly pressed PSP_CTRL_* buttons for this sample.
 * @return 1 for navigation or a changed selection. Main detects playback changes.
 *
 * Back or either shoulder opens Files first. Square stops. Cross toggles
 * pause, starts or replays the track, and is ignored during loading.
 * Left and Right request adjacent songs. START is handled by the main loop.
 */
int now_playing_update(unsigned int pressed);

/**
 * @brief Draw the selected song into the current back buffer.
 *
 * Call after framebuffer initialization. Borrows in-memory display data,
 * draws a placeholder for a missing cover and shows --:-- for unknown length.
 * The main loop presents the completed frame.
 */
void now_playing_render(void);
