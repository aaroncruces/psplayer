/**
 * @file wma_helper.h
 * @brief Find out whether the PSP accepted the WMA test's audio mode.
 *
 * The standalone player or PSPLink starts this helper on firmware 6.61.
 * A WMA decoder reads the saved result before trying a packet. All files
 * and samples stay in the user program. The result expires on unload.
 */
#pragma once

/**
 * @brief Read the saved startup result before trying a WMA packet.
 *
 * Call after loading the matching test module. This function returns a
 * number by value. It never starts a second request or receives a pointer.
 * Only a real decode can establish that the mode is usable.
 *
 * @return Sony's driver status, negative if the mode request failed.
 */
int psplayer_wma_boot_result(void);
