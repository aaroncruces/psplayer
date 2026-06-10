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
 * Stores application-wide state that should be shared between screens.
 *
 * Keep this struct small and explicit. It is the central place for state that
 * belongs to the whole app, such as whether the app is running and which screen
 * is active.
 */
typedef struct PsplayerAppState {
	int is_running;
	PsplayerScreenId current_screen;
} PsplayerAppState;

/*
 * Initializes the app state before the first screen runs.
 *
 * Sets the initial screen and marks the app as running.
 */
void psplayer_app_state_init(PsplayerAppState *state, PsplayerScreenId initial_screen);

/*
 * Requests that the app stop running.
 *
 * Screens call this instead of directly owning global exit state.
 */
void psplayer_app_state_request_exit(PsplayerAppState *state);

/*
 * Returns whether the app should continue running.
 *
 * Loops can use this as their main condition.
 */
int psplayer_app_state_is_running(const PsplayerAppState *state);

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
