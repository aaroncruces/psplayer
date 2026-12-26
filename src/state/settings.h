/**
 * @file settings.h
 * @brief Get the theme name the player decided to use.
 *
 * At startup call initSettingsState(), then ask getActiveThemeName() for the
 * current name. If the settings file was missing or contained a name we
 * cannot use, the getter still supplies a built-in choice. The returned name
 * lives in settings.c and should be left unchanged.
 */
#pragma once

/** Theme directory name used before reading settings and after a reset. */
#define DEFAULT_ACTIVE_THEME "default"
/** Name buffer capacity, allowing 31 bytes plus the final zero. */
#define SETTINGS_ACTIVE_THEME_MAX 32

/**
 * @brief Choose the first usable theme setting or keep the built-in name.
 *
 * Call once before loading pictures. If no file opens, the player tries
 * to create store/settings.ini beside the application. A readable file
 * with a bad name stays untouched. In both cases getActiveThemeName()
 * still gives the loader a usable name, even if writing failed.
 */
void initSettingsState(void);

/**
 * @brief Return the folder name chosen during startup.
 *
 * Use this when building the path to a picture. The name belongs to
 * settings.c. Leave it unchanged and do not free it. Copy the letters
 * yourself if you need to keep an earlier choice through another
 * initialization.
 *
 * @return Static string whose contents can change on settings initialization.
 */
const char *getActiveThemeName(void);
