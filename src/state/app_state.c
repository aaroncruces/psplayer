#include "app_state.h"

static ActiveScreen currentActiveScreen = HOME;

/*
 * Initializes the file-local active-screen value.
 *
 * This is the C version of a tiny singleton: the variable lives only in this
 * source file, and the rest of the app talks to it through functions.
 */
void initActiveScreen(ActiveScreen initialScreen) {
	/* Store the screen main should show on the first frame. */
	currentActiveScreen = initialScreen;
}

/*
 * Stores a new active screen.
 *
 * No validation happens here on purpose. The interested caller decides what
 * screen transition makes sense.
 */
void setActiveScreen(ActiveScreen currentScreen) {
	/* Replace the file-local active screen value. */
	currentActiveScreen = currentScreen;
}

/*
 * Reads the current active screen.
 *
 * Main uses this each frame to dispatch update and render work.
 */
ActiveScreen getActiveScreen(void) {
	/* Return the current singleton-style screen value. */
	return currentActiveScreen;
}
