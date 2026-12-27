/**
 * @file wml.c
 * @brief Let a WMA selection use the module loader supplied by custom firmware.
 *
 * An ordinary game can load this small user module from its own folder.
 * On ARK, the PSP links its kuKernelLoadModule import to a service that
 * can open Sony's ASF reader and the player's fixed audio mode helper.
 * Keeping that import here allows the main player to run on systems
 * without the service. No music data, decoding or driver calls live here.
 *
 * The audio worker uses the returned address after startup has finished.
 * This avoids asking the PSP to load another module while it is still
 * starting this one. The address expires when the worker unloads us.
 */
#include <pspkernel.h>
#include <kubridge.h>

/* Only wmb.prx runs in kernel mode. This adapter is an ordinary user PRX. */
PSP_MODULE_INFO("PSPlayerWmaLoad", PSP_MODULE_USER, 1, 0);

/**
 * @brief Publish the address of the firmware loader to the audio worker.
 *
 * The kernel copies our startup message. It contains the address of
 * a slot in the player, so writing through that address reaches the
 * original even though the message itself is temporary.
 *
 * @verbatim
 * startup copy [address of slot] -> player [slot] -> loader in wml.prx
 * @endverbatim
 *
 * @param args Length of the startup message in bytes.
 * @param argp Borrowed copy of the pointer to the player's empty slot.
 * @return Zero to keep the import alive or one to reject a missing slot.
 */
int module_start(SceSize args, void *argp) {
    /* Use the SDK's function type so the returned address takes exactly
     * the same arguments as kuKernelLoadModule. One star names a function
     * pointer, two name its slot and three point at the copied slot address. */
    typedef __typeof__(kuKernelLoadModule) *WmaLoad;
    WmaLoad **message = argp;
    /* A bad startup message must not direct a write through a null pointer. */
    if (args != sizeof(*message) || !message || !*message) return 1;
    **message = kuKernelLoadModule;
    /* The worker can now call the import from its own thread. */
    return 0;
}

/**
 * @brief Let the player give back the import after releasing the services.
 *
 * The adapter holds no open files or independent threads. The player
 * discards the borrowed address before any later WMA can use it again.
 *
 * @param args Unused stop message size.
 * @param argp No stop message is needed.
 * @return Zero to allow unloading.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* The audio worker has finished using the loader. */
    return 0;
}
