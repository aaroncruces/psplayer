/**
 * @file
 * @brief One read-only call shared by the test player and PSPLink reader.
 */
#pragma once

/**
 * @brief Read the current PSP volume and mute state without changing them.
 * @return A step from 0 to 30, PSP_VOLUME_MUTED or PSP_VOLUME_UNKNOWN.
 *         The caller receives an integer, never a kernel pointer.
 */
int psplayer_system_volume(void);
