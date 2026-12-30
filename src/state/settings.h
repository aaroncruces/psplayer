/**
 * @file settings.h
 * @brief Load preferences at launch and save changed timer and playback choices on exit.
 *
 * Call initSettingsState() once on main. It restores the seconds used by
 * Browse and Playlist. Choosing Off sets app_state.return_seconds to zero.
 * Call settings_save_display(), settings_save_hold() and settings_save_playback() on exit, even if the listener never
 * opened Settings. An unchanged choice costs no write to the card.
 *
 * The background worker calls settings_check() during the startup
 * walk and on Force rebuild cache. It only reports a filename. An
 * unsaved menu choice stays in effect even if the old file is broken.
 *
 * Confirm a Theme row to apply it during playback. On exit save only
 * a successful change. A missing file leaves the last good design in place.
 * A manual active=schwarzwalder in [theme] also works on restart.
 * Classic is the installed default. Older files say active=default.
 * Both spellings select the same folder without rewriting a listener's
 * settings. getActiveThemeName() lends you that name until the next
 * initialization. The background check still reports unknown choices.
 */
#pragma once

/** No valid display file means a five-second wait. Zero is a real choice. */
#define DEFAULT_RETURN_SECONDS 5u
/** Six rows include Off. The screen and file reader use the same order. */
#define SETTINGS_DELAY_COUNT 6
/** Seconds in ascending order. This read-only list lasts the whole session. */
extern const unsigned int settings_delays[SETTINGS_DELAY_COUNT];

/** Theme directory name used before reading settings and after a reset. */
#define DEFAULT_ACTIVE_THEME "classic"
/** Name buffer capacity, allowing 31 bytes plus the final zero. */
#define SETTINGS_ACTIVE_THEME_MAX 32

/** Keep one KiB of names. The pictures stay on disk until requested. */
#define SETTINGS_THEME_LIMIT 32
/** Startup fills these once, with Classic at zero. Main changes the
 * active index only after all eight files have arrived together. */
extern char settings_themes[SETTINGS_THEME_LIMIT][SETTINGS_ACTIVE_THEME_MAX];
extern int settings_theme_count, settings_theme;

/**
 * @brief List installed theme directories for Settings after startup selection.
 *
 * Pass the folder that actually loaded. Even when a requested folder
 * failed, Classic remains available. Call once before starting workers.
 * @param current Borrowed installed name, copied before returning.
 */
void settings_list_themes(const char *current);

/**
 * @brief Save the last theme the listener actually saw on normal exit.
 *
 * A cancelled preview leaves settings.ini alone. Call after stopping
 * the file worker so there can be no further change to the chosen row.
 * @return One for success or no change, zero on a failed write.
 */
int settings_save_theme(void);

/**
 * @brief Restore HOLD, startup mode and idle delay, then choose a safe theme name.
 *
 * Read store/hold.ini once. Missing values give one second and active sound keys.
 * Read store/playback.ini before scanning for a saved queue. A missing
 * or unfamiliar choice selects the last song at zero. Also read
 * store/display.ini before the first controller sample. Missing or
 * invalid seconds keep the default. If no theme file opens, the player tries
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

/**
 * @brief Save the chosen delay beside the application on normal exit.
 *
 * Going from 5 to 10 and back to 5 needs no write. When the value
 * changes, only store/display.ini is affected. Call on main before
 * the system closes the app. On an unreadable file next time, startup
 * uses five seconds. Other preferences and the bookmark stay separate.
 *
 * @return 1 for unchanged or saved, 0 if the card refused the update.
 */
int settings_save_display(void);

/**
 * @brief Write a confirmed Playback choice at normal exit.
 *
 * Call on the main thread even if playback never started. Confirming
 * Open without a playlist changes store/playback.ini without clearing the current
 * queue. A later launch uses the new choice before opening any album.
 * @return One on success or no change, zero for an unsuccessful write.
 */
int settings_save_playback(void);

/** One second to reach POWER after leaving HOLD. Off is stored as zero. */
#define DEFAULT_POWER_MS 1000u
/** Off plus four intervals. Use this same table to check file values. */
#define SETTINGS_POWER_COUNT 5
extern const unsigned int settings_power_ms[SETTINGS_POWER_COUNT];

/**
 * @brief Remember the confirmed POWER interval and sound key choice.
 *
 * Call once from main on exit. Previewing Ignore and backing out leaves
 * the old choice on disk. A failed write still allows the player to quit
 * and does not affect the separate song bookmark.
 * @return One when unchanged or saved, zero if the card refused the write.
 */
int settings_save_hold(void);

/**
 * @brief Inspect saved options or the active theme without applying edits.
 *
 * Pass NULL for saved preferences. Pass DEFAULT_ACTIVE_THEME before loading
 * settings to check mandatory Classic alone. After settings load, the
 * same call can check another folder before conversion. The
 * worker can repeat this read without changing the selected colors.
 * @param theme Validated directory name for theme.ini, NULL for preferences.
 * @return Borrowed error path until the next check, otherwise NULL.
 */
const char *settings_check(const char *theme);
