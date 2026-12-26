/**
 * @file app_state.c
 * @brief Set aside one place in memory for what the player is showing.
 *
 * The word extern in app_state.h tells the other files where to look. This
 * file creates the actual variable. Include the header from ten screens and
 * all ten still see this one copy.
 *
 * For example, when the queue changes position from 2 to 3, Now Playing can
 * read 3 straight from app_state.queue.position. Main updates the display
 * values after checking what the background threads have finished.
 */
#include "app_state.h"

/* The .active_screen part chooses Browse at startup. C initializes the omitted
 * fields to zero, so the queue starts empty and the cover pointer is NULL.
 * The optional demo can replace this initial screen before the first draw. */
AppState app_state = {.active_screen = FILE_BROWSER};
