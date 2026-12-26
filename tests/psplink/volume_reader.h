/**
 * @file volume_reader.h
 * @brief Let the test player read the system volume without changing it.
 *
 * Only the hardware test player linked to the separate reader uses this
 * call. The result can be a number between 0 and 30 or a special value for
 * Muted or Unknown. Check those two cases before calculating a width for the
 * bar.
 */
#pragma once

/**
 * @brief Report whether the PSP is muted or give its current volume step.
 *
 * Use the returned step only after checking for the two special values. At
 * level 15, a 30-step meter should be half full. An unknown value should
 * hide the meter. A muted value should display Muted even if the saved level
 * was high.
 *
 * @return A step from 0 to 30, PSP_VOLUME_MUTED or PSP_VOLUME_UNKNOWN.
 *         The caller receives an integer, never a kernel pointer.
 */
int psplayer_system_volume(void);
