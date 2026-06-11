#include "init_sampling_analog.h"

#include <pspctrl.h>

/*
 * Configures the PSP controller API for the common app/game input mode.
 *
 * A sampling cycle of 0 asks the SDK to use its default timing. Analog mode
 * keeps normal button bits available while also enabling analog stick data.
 */
void init_sampling_analog(void) {
	/* Use the SDK default sampling cycle. */
	sceCtrlSetSamplingCycle(0);

	/* Enable analog stick data while keeping normal button reads available. */
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
}
