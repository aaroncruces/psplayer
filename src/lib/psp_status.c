/**
 * @file
 * @brief Read console status without opening files or changing audio.
 *
 * Only the optional PSPLink build imports the read-only volume service.
 * The regular EBOOT uses the existing controller sample and headphone API.
 */
#include "psp_status.h"
#include <pspctrl.h>
#include <psphprm.h>

/* The test build links a single import from the separate reader PRX. */
#ifdef PSPLAYER_VOLUME_READER
#include "volume_reader.h"
#endif

/**
 * @brief Combine a physical switch sample with fresh audio status.
 * @param buttons Full button mask from sceCtrlReadBufferPositive.
 * @return UI-owned snapshot. Unknown fields stay independent of each other.
 */
PspStatus psp_status_read(unsigned int buttons) {
    /* The jack reports a connected plug, not whether audio is playing.
     * Preserve an error so the UI can omit an uncertain output label. */
    PspStatus status;
    status.headphones = sceHprmIsHeadphoneExist();
    /* A switch stays active across frames. A rising edge alone would
     * make HOLD vanish on the next sample. */
    status.hold = (buttons & PSP_CTRL_HOLD) != 0;
#ifdef PSPLAYER_VOLUME_READER
    /* Only the test player has a matching reader loaded by PSPLink. */
    status.volume = psplayer_system_volume();
#else
    /* The fixed channel gain tells us nothing about system volume. */
    status.volume = PSP_VOLUME_UNKNOWN;
#endif
    /* Copy all three small integers back to the caller. */
    return status;
}
