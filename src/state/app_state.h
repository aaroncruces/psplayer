#pragma once

/*
 * Names the screen currently owned by the app loop.
 *
 * These intentionally use short names because this project is small and the
 * state module is meant to stay simple. If a name collision appears later, this
 * enum can grow a project prefix then.
 */
typedef enum ActiveScreen {
	HELLO_WORLD = 0,
	HOME,
	FILE_BROWSER,
	AUDIO_PLAYER,
	IMAGE_VIEWER,
	VIDEO_PLAYER,
	SETTINGS
} ActiveScreen;

/*
 * Initializes the active-screen singleton.
 *
 * Call this once from main before the app loop starts.
 */
void initActiveScreen(ActiveScreen initialScreen);

/*
 * Changes the active screen.
 *
 * Screens use this to request navigation without owning the app loop.
 */
void setActiveScreen(ActiveScreen currentScreen);

/*
 * Returns the active screen.
 *
 * The app loop uses this to decide which screen should update and render.
 */
ActiveScreen getActiveScreen(void);
