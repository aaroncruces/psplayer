/**
 * @file wma_helper.c
 * @brief Ask Sony's Media Engine to prepare for WMA playback.
 *
 * The installed player starts this temporary kernel module on its first
 * valid WMA selection. In the debugger PSPLink starts it before the
 * player launches. Its startup thread requests a fixed audio mode
 * and saves the answer. The only function the program can call reads
 * that number. Pressing Cross later cannot restart the Media Engine.
 *
 * The driver import in wma_driver.S matches the test PSP's 6.61 firmware.
 * No song data enters this module. It opens no files, registers no
 * callback and installs no plugin. The launcher owns its lifetime.
 */
#include "wma_helper.h"
#include <pspkernel.h>

/* Only this separate module has kernel privileges. The version here
 * describes our helper. Check the firmware independently at startup. */
PSP_MODULE_INFO("PSPlayerWmaBoot", PSP_MODULE_KERNEL, 1, 1);

/* Private driver import. The number 3 is the fixed Media Engine mode
 * used in LightMP3. The driver reports an error with a negative result. */
extern int sceMeBootStart660(int mode);
static int boot_status = -1; /* No successful request until startup has run. */

/**
 * @brief Request audio mode once on the module's own startup thread.
 *
 * A call issued directly from the user program returned a permission
 * error on this PSP. Keep device setup here, just as a driver initializes
 * its hardware when loaded. The program may only read the saved result.
 *
 * @param args Unused startup message length in bytes.
 * @param argp Unused startup message. The mode is fixed inside the helper.
 * @return Zero to publish the diagnostic result, one for unknown firmware.
 */
int module_start(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* A different firmware could use a different driver entry point. */
    if (sceKernelDevkitVersion() != 0x06060110) return 1;
    boot_status = sceMeBootStart660(3);
    /* Keep a failed result readable too. Loading alone never proves sound. */
    return 0;
}

/**
 * @brief Report the startup result without issuing another request.
 *
 * The test must distinguish a loaded helper from a working decoder.
 * A zero here means we can test memory and actual compressed packets.
 *
 * @return The driver's status, negative if initialization failed.
 */
int psplayer_wma_boot_result(void) {
    /* The number is fixed from startup until this module unloads. */
    return boot_status;
}

/**
 * @brief Let the owner remove the helper after playback ends.
 *
 * The ordinary test program releases all decoder resources. This module
 * owns no files or callbacks and makes no further changes at shutdown.
 *
 * @param args Unused stop message length in bytes.
 * @param argp Unused stop message.
 * @return Zero to permit unloading.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* No background work can outlive the caller. */
    return 0;
}
