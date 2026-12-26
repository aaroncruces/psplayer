/**
 * @file
 * @brief Share the current screen between UI input and drawing. Only the main
 *        thread changes this value.
 */
#pragma once

/** UI destinations. Each value has an input handler and a renderer. */
typedef enum ActiveScreen {
	HOME,         /**< Launch screen when the optional demo is absent. */
	FILE_BROWSER, /**< Directory list with a cursor separate from playback. */
	AUDIO_PLAYER, /**< Now Playing, including the silent Ready state. */
} ActiveScreen;

/**
 * @brief Change which screen the UI dispatches next. This only stores the
 *        enum value.
 * @param currentScreen Destination screen. The caller must choose a supported
 *                      value.
 */
void setActiveScreen(ActiveScreen currentScreen);

/**
 * @brief Read the current UI selection.
 * @return A copy of the screen enum, valid independently of later navigation.
 */
ActiveScreen getActiveScreen(void);
