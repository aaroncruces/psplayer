/**
 * @file
 * @brief Optional PSPLink test module for two read-only system queries.
 *
 * It creates no threads, changes no settings and accepts no user pointers.
 * PSPLink loads it for the volume test only. Reset unloads the module.
 */
#include "volume_reader.h"
#include "lib/psp_status.h"
#include <pspkernel.h>
#include <pspimpose_driver.h>

/* Only this separate PRX uses the kernel library for the Impose getters.
 * The name and version identify it in PSPLink's module list. */
PSP_MODULE_INFO("PSPlayerVolume", PSP_MODULE_KERNEL, 1, 0);

/**
 * @brief Keep the exported getter available until the PSPLink session ends.
 * @param args Unused argument length in bytes supplied by the loader.
 * @param argp Unused loader argument buffer.
 * @return Zero to report successful startup.
 */
int module_start(SceSize args, void *argp) {
    /* The loader requires both parameters. No setup or worker is needed. */
    (void)args;
    (void)argp;
    return 0;
}

/**
 * @brief Acknowledge unload without touching the audio device.
 * @param args Unused argument length in bytes supplied by the loader.
 * @param argp Unused loader argument buffer.
 * @return Zero because no resources remain to release.
 */
int module_stop(SceSize args, void *argp) {
    /* The module owns no buffers, handles or background threads. */
    (void)args;
    (void)argp;
    return 0;
}

/**
 * @brief Read only the two fixed Impose parameters needed by the meter.
 * @return A valid volume step, a distinct mute state or an unknown reading.
 */
int psplayer_system_volume(void) {
    /* Mute takes priority over the saved volume. Reject errors and
     * unexpected flag values without issuing another driver call. */
    int muted = sceImposeGetParam(PSP_IMPOSE_MUTE);
    if (muted == 1) return PSP_VOLUME_MUTED;
    if (muted != 0) return PSP_VOLUME_UNKNOWN;

    /* Only a known, unmuted level can determine the bar's pixel width. */
    int level = sceImposeGetParam(PSP_IMPOSE_MAIN_VOLUME);
    if (level < 0 || level > PSP_VOLUME_STEPS) return PSP_VOLUME_UNKNOWN;
    return level;
}
