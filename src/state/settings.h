/**
 * @file settings.h
 * @brief Load preferences at launch and save changed timer and playback choices on exit.
 *
 * Call initSettingsState() once on main. It restores the seconds used by
 * Browse and Playlist. Choosing Off sets app_state.return_seconds to zero.
 * Call settings_save_display(), settings_save_hold() and settings_save_playback() on exit, even if the listener never
 * opened Settings. An unchanged choice costs no write to the card.
 *
 * The older theme preference stays separate. Ask getActiveThemeName() for the
 * current name. If the settings file was missing or contained a name we
 * cannot use, the getter still supplies a built-in choice. The returned name
 * lives in settings.c and should be left unchanged.
 */
#pragma once

/** No valid display file means a five-second wait. Zero is a real choice. */
#define DEFAULT_RETURN_SECONDS 5u
/** Six rows include Off. The screen and file reader use the same order. */
#define SETTINGS_DELAY_COUNT 6
/** Seconds in ascending order. This read-only list lasts the whole session. */
extern const unsigned int settings_delays[SETTINGS_DELAY_COUNT];

/** Theme directory name used before reading settings and after a reset. */
#define DEFAULT_ACTIVE_THEME "default"
/** Name buffer capacity, allowing 31 bytes plus the final zero. */
#define SETTINGS_ACTIVE_THEME_MAX 32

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
