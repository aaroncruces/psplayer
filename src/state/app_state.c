/**
 * @file
 * @brief Reserve the application's single main-thread state record.
 */
#include "app_state.h"

/* Static storage lasts for the whole process. C initializes the omitted
 * fields to zero, so the queue starts empty and the cover pointer is NULL.
 * The optional demo can replace this initial screen before the first draw. */
AppState app_state = {.active_screen = HOME};
