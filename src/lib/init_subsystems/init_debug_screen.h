#pragma once

/*
 * Initializes the PSPSDK debug screen console.
 *
 * After this runs, code can use pspDebugScreenPrintf() to print simple text to
 * the PSP display. This is useful for early debugging and temporary UI.
 */
void init_debug_screen(void);
