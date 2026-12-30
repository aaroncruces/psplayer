/**
 * @file volume_reader.c
 * @brief Ask the PSP for the real system volume without changing it.
 *
 * The ordinary player can choose how strongly to send audio to the PSP. The
 * volume buttons control another setting in the system. This small module
 * runs with the access needed to read that setting. PSPLink loads it first for
 * development. A card installation starts this same module and links
 * the user call through volume.prx. Both call psplayer_system_volume().
 *
 * There is no second music player here and nothing to listen for in a loop.
 * Each call reads the settings, returns a number and finishes. No call
 * changes the listener's volume.
 */
#include "volume_reader.h"
#include "lib/psp_status.h"
#include <pspkernel.h>
#include <pspimpose_driver.h>

/* Only this separate PRX uses the kernel library for the Impose getters.
 * The name and version identify it in PSPLink's module list. */
PSP_MODULE_INFO("PSPlayerVolume", PSP_MODULE_KERNEL, 1, 0);

/**
 * @brief Accept the PSP's request to load the volume reader.
 *
 * The PSP expects a standard entry point when it loads this module. We have
 * no files to open or settings to change. Returning zero makes the reader
 * available. The first actual reading waits until the screen asks for it.
 *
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
 * @brief Let the PSP finish unloading the reader.
 *
 * Reading a value takes one direct call. No background thread or audio
 * channel is left running between calls, so there is nothing to close when
 * the reader goes away.
 *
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
 * @brief Report whether the PSP is muted or give its current volume step.
 *
 * The system can remember level 25 while muted. Asking for mute first avoids
 * drawing a nearly full bar while the listener hears silence. If the first
 * answer is unclear, report Unknown. Only a confirmed unmuted state makes
 * the level useful.
 *
 * @return A valid volume step, a distinct mute state or an unknown reading.
 */
int psplayer_system_volume(void) {
    /* Mute takes priority over the saved volume. Reject errors and
     * unexpected flag values without issuing another driver call. */
    int muted = sceImposeGetParam(PSP_IMPOSE_MUTE);
    /* A saved level is irrelevant while muted. Return the dedicated label
     * immediately. */
    if (muted == 1) return PSP_VOLUME_MUTED;
    /* Only exactly zero means unmuted here. An error or unknown flag
     * cannot justify displaying a numeric level. */
    if (muted != 0) return PSP_VOLUME_UNKNOWN;

    /* Only a known, unmuted level can determine the bar's pixel width. */
    int level = sceImposeGetParam(PSP_IMPOSE_MAIN_VOLUME);
    /* A valid meter spans zero through the maximum inclusive. Never turn a
     * negative driver result into a bar width. */
    if (level < 0 || level > PSP_VOLUME_STEPS) return PSP_VOLUME_UNKNOWN;
    /* The returned integer is the system step. The application's audio
     * channel stays at full gain. */
    return level;
}
