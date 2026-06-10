#pragma once

/*
 * Identifies the high-level screen the app wants to show.
 *
 * The app starts with HELLO_WORLD while the project structure is being built.
 * Later screens can use these ids for navigation or a screen stack.
 */
typedef enum PsplayerScreenId {
	PSPLAYER_SCREEN_HELLO_WORLD = 0,
	PSPLAYER_SCREEN_HOME,
	PSPLAYER_SCREEN_FILE_BROWSER,
	PSPLAYER_SCREEN_AUDIO_PLAYER,
	PSPLAYER_SCREEN_IMAGE_VIEWER,
	PSPLAYER_SCREEN_VIDEO_PLAYER,
	PSPLAYER_SCREEN_SETTINGS
} PsplayerScreenId;

/*
 * Stores the current app screen.
 *
 * Keep this state object intentionally boring. It owns the current screen value
 * only; navigation and exit decisions belong to the app loop and screens.
 */
typedef struct PsplayerAppState {
	PsplayerScreenId current_screen;
} PsplayerAppState;

/*
 * Initializes the app state before the first screen runs.
 *
 * Sets only the initial screen value.
 */
void psplayer_app_state_init(PsplayerAppState *state, PsplayerScreenId initial_screen);

/*
 * Changes the active screen id.
 *
 * This is the first small step toward navigation and a future screen stack.
 */
void psplayer_app_state_set_screen(PsplayerAppState *state, PsplayerScreenId screen_id);

/*
 * Returns the current active screen id.
 *
 * Callers can use this to decide which screen should update or render next.
 */
PsplayerScreenId psplayer_app_state_get_screen(const PsplayerAppState *state);
