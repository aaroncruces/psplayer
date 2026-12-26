/**
 * @file
 * @brief Configure controller sampling once before the UI reads button
 *        states.
 */
#pragma once

/**
 * @brief Select the default sampling cycle and enable analog data alongside
 *        buttons. The SDK return codes are ignored.
 */
void init_sampling_analog(void);
