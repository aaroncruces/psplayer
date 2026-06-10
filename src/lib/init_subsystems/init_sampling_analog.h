#pragma once

/*
 * Initializes controller sampling for digital buttons and analog stick input.
 *
 * Use this in screens or modes that read controller state through
 * sceCtrlReadBufferPositive().
 */
void init_sampling_analog(void);
