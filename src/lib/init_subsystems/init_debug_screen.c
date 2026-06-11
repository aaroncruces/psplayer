#include "init_debug_screen.h"

#include <pspdebug.h>

/*
 * Initializes text output through the PSP debug screen.
 *
 * This wraps pspDebugScreenInit() so screens or demos can opt into debug text
 * without directly owning the SDK boilerplate call.
 */
void init_debug_screen(void) {
	/* Enable pspDebugScreenPrintf() output on the PSP display. */
	pspDebugScreenInit();
}
