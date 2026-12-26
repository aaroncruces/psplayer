/**
 * @file
 * @brief Configure controller sampling once before the UI reads button
 *        states.
 */
#include "init_sampling_analog.h"

#include <pspctrl.h>

/**
 * @brief Select the default sampling cycle and enable analog data alongside
 *        buttons. The SDK return codes are ignored.
 */
void init_sampling_analog(void) {
	/* Use the SDK default sampling cycle. */
	sceCtrlSetSamplingCycle(0);

	/* Enable analog stick data while keeping normal button reads available. */
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
}
