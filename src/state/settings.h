#pragma once

#define DEFAULT_ACTIVE_THEME "default"
#define SETTINGS_ACTIVE_THEME_MAX 32

/*
 * Loads persisted app settings from the runtime store.
 *
 * Missing files or missing keys are not fatal. Defaults stay active so the app
 * can boot even before settings.ini exists.
 */
int initSettingsState(void);

/*
 * Returns the currently selected theme name.
 */
const char *getActiveThemeName(void);

/*
 * Returns the settings file path that was successfully loaded, or the default
 * runtime path when no file was available.
 */
const char *getSettingsPath(void);

/*
 * Resets settings state back to defaults.
 */
void freeSettingsState(void);
