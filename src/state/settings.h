/**
 * @file
 * @brief Keep the validated theme name in main-thread storage.
 */
#pragma once

/** Theme directory name used before reading settings and after a reset. */
#define DEFAULT_ACTIVE_THEME "default"
/** Name buffer capacity, allowing 31 bytes plus the final zero. */
#define SETTINGS_ACTIVE_THEME_MAX 32

/**
 * @brief Restore defaults, then try the runtime, release and source settings
 *        in order.
 * @return 1 if a valid theme name was loaded, 0 if defaults remain active.
 */
int initSettingsState(void);

/**
 * @brief Borrow the current theme directory name.
 * @return Static string whose contents can change on settings initialization.
 */
const char *getActiveThemeName(void);
