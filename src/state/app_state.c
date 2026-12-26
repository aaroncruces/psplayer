/**
 * @file
 * @brief Share the current screen between UI input and drawing. Only the main
 *        thread changes this value.
 */
#include "app_state.h"

/* File scope keeps this single selection alive between updates. HOME is the
 * initial value until main chooses a startup screen. */
static ActiveScreen currentActiveScreen = HOME;

/**
 * @brief Change which screen the UI dispatches next. This only stores the
 *        enum value.
 * @param currentScreen Destination screen. The caller must choose a supported
 *                      value.
 */
void setActiveScreen(ActiveScreen currentScreen) {
	/* Replace the file-local active screen value. */
	currentActiveScreen = currentScreen;
}

/**
 * @brief Read the current UI selection.
 * @return A copy of the screen enum, valid independently of later navigation.
 */
ActiveScreen getActiveScreen(void) {
	/* Return an enum copy. Later screen changes cannot alter that copy. */
	return currentActiveScreen;
}
