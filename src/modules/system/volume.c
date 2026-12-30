/**
 * @file volume.c
 * @brief Connect Now Playing to the same volume reader used with PSPLink.
 *
 * From the PSP menu the player starts before the kernel reader exists.
 * This small user module waits on disk until the reader is ready. The
 * PSP then links the call to the reader, and we give main the address
 * of that user-side call. The main executable can still start without it.
 *
 * Main keeps this module in memory through the last meter update. Each
 * poll calls the reader directly. There is no polling thread here, no
 * file access during playback and no change to system settings.
 */
#include <pspkernel.h>
#include "volume_reader.h"

/* The separate reader supplies the only privileged operation. This
 * adapter has the same ordinary user permissions as the player. */
PSP_MODULE_INFO("YapmpVolume", PSP_MODULE_USER, 1, 0);

/**
 * @brief Give main a way to read the current system volume.
 *
 * The PSP copies a pointer to main's slot into the startup message.
 * Follow the pointer in that copy to fill the slot. The result is a
 * user-side import that the PSP routes to the separate kernel module.
 *
 * @param args Message length in bytes, exactly one pointer.
 * @param argp Borrowed copy of the address of main's function pointer.
 * @return Zero to stay available, one to discard a malformed request.
 */
int module_start(SceSize args, void *argp) {
    /* ReadVolume names a function pointer. One more star finds main's
     * slot, and the second finds the copy of that slot's address. */
    typedef int (*ReadVolume)(void);
    ReadVolume **message = argp;
    /* Check size and both addresses before writing into the player. */
    if (args != sizeof(*message) || !message || !*message) return 1;
    **message = psplayer_system_volume;
    /* Keep the linked call in memory for later volume changes. */
    return 0;
}

/**
 * @brief Let main unload the call after the last status check.
 *
 * Main has already cleared the address it borrowed. This module owns
 * no thread or audio channel, so the PSP can remove it immediately.
 *
 * @param args Unused message size.
 * @param argp No stop message is required.
 * @return Zero to allow unloading before the kernel reader.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* No resources remain in this module. */
    return 0;
}
