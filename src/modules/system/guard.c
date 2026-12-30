/**
 * @file guard.c
 * @brief Connect the installed player's HOLD controls after the kernel service starts.
 *
 * Main starts power-guard.prx first. The PSP then connects the calls in
 * this module to that service. For example, a press of minus while locked
 * can now request a sound reading. If linking fails, ordinary sleep and
 * unlocked controls still work. Main stops using both addresses before
 * giving this adapter back to the system.
 */
#include "power_guard.h"
#include <pspkernel.h>

/* The adapter has the same ordinary permissions as the player. */
PSP_MODULE_INFO("YapmpGuard", PSP_MODULE_USER, 1, 0);

/**
 * @brief Fill the player's two empty function slots on a card launch.
 *
 * The PSP copies the startup bytes. That copy still points to main's
 * original pair of slots. Fill both before main can publish the power
 * call to another thread. The message itself expires on return.
 * @param args Size of the copied address in bytes.
 * @param argp Borrowed message from psp_service_start().
 * @return Zero to stay loaded or one to reject a malformed request.
 */
int module_start(SceSize args, void *argp) {
    /* One star points to the pair. The next points to its copied address. */
    GuardCalls **message = argp;
    /* Never follow a missing address or a truncated message. */
    if (args != sizeof(*message) || !message || !*message) return 1;
    (*message)->power = psplayer_guard_switch;
    (*message)->sound = psplayer_guard_sound;
    /* Main needs these addresses until its last input and power calls. */
    return 0;
}

/**
 * @brief Let the player return both calls before unloading the guard.
 *
 * Main has withdrawn the published address and checked for a callback
 * still using it. The adapter itself keeps no thread or open file.
 * @param args Unused message length in bytes.
 * @param argp Unused stop message.
 * @return Zero so the loader can release this module.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Only the kernel service has an event handler to unregister. */
    return 0;
}
