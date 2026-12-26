/**
 * @file psp_status.c
 * @brief Read what the PSP can tell Now Playing about sound and controls.
 *
 * Plugging in headphones can change what the listener sees even while the
 * song is paused. Now Playing asks for three pieces of information together.
 * The accessory service checks the jack. The most recent controller reading
 * tells us whether HOLD is on. The test build with a system volume reader
 * also asks for the real volume.
 *
 * These are independent questions. If no volume reader is available the
 * other two answers are still useful. This file only reads settings. The
 * PSP's buttons control the actual listening level.
 */
#include "psp_status.h"
#include <psphprm.h>

/* The test build links a single import from the separate reader PRX. */
#ifdef PSPLAYER_VOLUME_READER
#include "volume_reader.h"
#endif

/**
 * @brief Gather the readings that belong on the Now Playing status line.
 *
 * The system reads the headphone jack directly. The input reader already
 * checked HOLD, so reuse its answer without asking for a second controller
 * reading. The build selects the volume reader when compiling the program.
 * A normal build can still display HOLD and the headphone connection.
 *
 * @param hold The switch position from this turn, 1 for on or 0 for off.
 * @return A copy of the three readings. Each can be checked separately.
 */
PspStatus psp_status_read(int hold) {
    /* The jack reports a connected plug, not whether audio is playing.
     * Preserve an error so the main thread can omit an uncertain output label. */
    PspStatus status;
    status.headphones = sceHprmIsHeadphoneExist();
    /* The switch stays visible even on a turn with no new press. */
    status.hold = hold;
#ifdef PSPLAYER_VOLUME_READER
    /* The build script defines PSPLAYER_VOLUME_READER for the player
     * linked to the separate PSPLink reader. Only that build can ask
     * whether the system is muted and which level is saved. */
    status.volume = psplayer_system_volume();
#else
    /* The player sends sound at full strength even when the listener
     * turns the speakers down. We cannot infer the saved system setting
     * from the samples, so leave the volume display blank here. */
    status.volume = PSP_VOLUME_UNKNOWN;
#endif
    /* Copy all three small integers back to the caller. */
    return status;
}
