/**
 * @file psp_status.c
 * @brief Keep the real volume and mute indicator available across songs.
 *
 * Turn the PSP down while paused. Now Playing checks for changes on the main thread
 * and can redraw the bar without starting the decoder. The volume number
 * comes from the same read-only kernel service on the card and in PSPLink.
 * Only the way we reach that service differs.
 *
 * Main connects the switch guard first, while the PSP power lock
 * covers the initial load. End launch protection after the first frame.
 * Main connects once before the first album opens. The player borrows a
 * user function until the last screen update. The PSP routes that call
 * to the privileged reader. If startup fails, hide the unknown level and
 * still report the headphone jack and HOLD. Only the separate HOLD service handles locked taps.
 *
 * The power callback also needs a short-lived link to the switch guard.
 * For example, when leaving HOLD, the callback reports the release even
 * if a dark screen has yet to redraw. The guard can then recognize a
 * quick POWER push. Main and the audio worker also borrow the guard at
 * the start and end of native decoder setup. Either service can fail
 * independently on the card.
 */
#include "psp_status.h"
#include "psp_service.h"
#include <psphprm.h>
#include <stdatomic.h>
#include <string.h>
#include <unistd.h>

/* The PSPLink listening launcher starts the reader before our executable,
 * so that build can link its user call directly. The card loads it later. */
#ifdef PSPLAYER_VOLUME_READER
#include "modules/system/volume_reader.h"
#endif
#include "modules/system/power_guard.h"
#include "state/app_state.h"

/* Main alone calls this function. NULL means nobody can supply a reading.
 * These three records never own the reader supplied by PSPLink. */
static int (*read_volume)(void);
static PspService loader = PSP_SERVICE_EMPTY; /* Temporary access to ARK. */
static PspService reader = PSP_SERVICE_EMPTY; /* Reads system level and mute. */
static PspService bridge = PSP_SERVICE_EMPTY; /* Owns the user call we borrow. */

/* Main owns both IDs. The callback borrows only the user call. A null
 * address means that the firmware alone decides whether to sleep. */
static PspService guard = PSP_SERVICE_EMPTY;
static PspService adapter = PSP_SERVICE_EMPTY;
static void (*poll_sound)(int); /* Borrowed on main only, until shutdown. */
static _Atomic(GuardCall) guard_call;
static atomic_uint borrowers; /* Main, callback and audio can briefly overlap. */

/**
 * @brief Report a power change without borrowing code past shutdown.
 *
 * Main can start unloading modules while a callback runs. Count the
 * caller before reading the address. After main clears that address it
 * either sees the outstanding caller or knows a new call will see NULL.
 * The PSP can switch threads between any two of these atomic operations.
 * Main can also finish or cancel a pending ordinary sleep. Send zero flags
 * with these commands. The module can grant at most one replacement.
 * @param operation GUARD_REPORT for notifications, otherwise a handoff command.
 * @param flags Power service bits, including HOLD and low battery.
 * @return One on a protected report or successful arm or claim, otherwise zero.
 */
int psp_status_guard(unsigned int flags, GuardOperation operation) {
    /* Reserve the code until its answer has been copied into a local. */
    atomic_fetch_add(&borrowers, 1);
    GuardCall report = atomic_load(&guard_call);
    /* A report needs the HOLD setting even on a system with no sound
     * support. Commands pass their own number so Off still allows sleep. */
    unsigned int option = operation == GUARD_REPORT ? atomic_load(&app_state.power_ms) : operation;
    int accepted = report ? report(flags, option) : 0;
    atomic_fetch_sub(&borrowers, 1);
    /* No borrowed address is used after giving up the reservation. */
    return accepted;
}

/**
 * @brief Disconnect the bar and switch guard before returning their code.
 *
 * A missing user adapter can leave a live kernel reader behind. The same
 * cleanup handles that case and a normal exit. A PSPLink session owns its
 * own services, so all local module records stay empty on that path.
 */
void psp_status_shutdown(void) {
    /* Prevent new calls. If the callback still uses this code, leave
     * the pair to game exit. Never unload a live call or delay shutdown. */
    /* Exiting during preparation must not leave a deferred switch with
     * a PSPLink-owned guard that outlives this player. */
    psp_status_guard(0, GUARD_CANCEL);
    /* A wake interrupted by exit may still have an unused switch report. */
    psp_status_guard(0, GUARD_END);
    psp_status_guard(0, GUARD_CLEAR); /* Discard all four startup clocks on exit. */
    poll_sound = NULL;
    atomic_store(&guard_call, NULL);
    /* Only a completely idle adapter can safely disappear now. */
    if (!atomic_load(&borrowers)) {
        psp_service_release(&adapter);
        /* Even a failed adapter unload can leave its import in memory. */
        if (adapter.id < 0) psp_service_release(&guard);
    }
    /* No later status read may follow an address we are about to free. */
    read_volume = NULL;
    psp_service_release(&bridge);
    /* If the PSP refused to remove the caller, retain its dependency too. */
    if (bridge.id < 0) psp_service_release(&reader);
    /* Retry a temporary loader that could not be unloaded at startup. */
    psp_service_release(&loader);
}

/**
 * @brief Connect both device services before main starts the audio worker.
 *
 * A card launch has no PSPLink shell to start the reader. Borrow the
 * firmware loader already used for WMA, start the fixed reader beside
 * the executable, then let the PSP link a user call to it. Give the
 * loader back immediately. No music file supplies any part of a path.
 *
 * @verbatim
 * main -> wml.prx -> start guard and reader -> release wml.prx
 * main -> volume.prx -> read system volume through volume-reader.prx
 * main -> guard.prx  -> report switch flags through power-guard.prx
 * @endverbatim
 *
 * A missing service leaves read_volume empty. The player can still open
 * songs on systems that cannot provide this information.
 */
void psp_status_init(void) {
#ifdef PSPLAYER_VOLUME_READER
    /* The linked call stays valid for the whole PSPLink listening run. */
    read_volume = psplayer_system_volume;
    poll_sound = psplayer_guard_sound;
    atomic_store(&guard_call, psplayer_guard_switch);
    /* Match card startup as soon as the linked service is reachable. */
    psp_status_guard(0, GUARD_LAUNCH);
#else
    /* This scratch space lives only until startup returns. Reserve enough
     * for the longest suffix, a possible slash and the final zero. */
    char path[1024];
    const char longest[] = "codecs/volume-reader.prx";
    /* A failed directory lookup must never fall back to a relative load. */
    if (!getcwd(path, sizeof(path) - sizeof(longest))) return;
    /* Only an installed game on a Memory Stick or internal PSP storage
     * may ask the custom firmware to start the kernel reader. */
    if (strncmp(path, "ms0:/", 5) && strncmp(path, "ef0:/", 5)) return;
    size_t length = strlen(path);
    /* A root directory already ends in a slash. Keep exactly one. */
    if (path[length - 1] != '/') path[length++] = '/';
    char *suffix = path + length; /* Reuse only the part after the game folder. */
    PspLoad load = NULL; /* Borrowed until the temporary loader stops. */
    strcpy(suffix, "codecs/wml.prx");
    /* A successful startup must also have filled the loader slot. */
    if (psp_service_start(&loader, path, sceKernelLoadModule, &load) && load) {
        /* Both kernel names fit the space reserved for volume-reader.
         * Keep the reply private until the PSP confirms a valid start.
         * A missing guard must still allow the meter to start below. */
        strcpy(suffix, "codecs/power-guard.prx");
        /* The user import needs a registered kernel handler first. */
        if (psp_service_start(&guard, path, load, NULL)) {
            GuardCalls calls = {0}; /* Own both replies until startup succeeds. */
            strcpy(suffix, "codecs/guard.prx");
            /* Publish only a successfully linked user call. */
            if (psp_service_start(&adapter, path, sceKernelLoadModule, &calls) && calls.power) {
                poll_sound = calls.sound;
                atomic_store(&guard_call, calls.power);
                /* Arm before loading even the volume reader. Main can
                 * then release the temporary launch lock on return. */
                psp_status_guard(0, GUARD_LAUNCH);
            }
        }
        strcpy(suffix, longest);
        /* The user call can link only after the kernel export exists. */
        if (psp_service_start(&reader, path, load, NULL)) {
            strcpy(suffix, "codecs/volume.prx");
            /* A failed startup can leave a partial reply. Discard it
             * even if the module filled the slot before returning an error. */
            if (!psp_service_start(&bridge, path, sceKernelLoadModule, &read_volume))
                read_volume = NULL;
        }
    }
    /* The meter never needs the loader again. WMA can load it separately
     * on its own thread after startup. */
    psp_service_release(&loader);
    /* Clean up the two pairs independently. Releasing a failed meter
     * must never disable a working guard, or the other way around. */
    if (!read_volume) {
        psp_service_release(&bridge);
        /* A resident user import still needs its kernel dependency. */
        if (bridge.id < 0) psp_service_release(&reader);
    }
    /* No callback could have borrowed an unpublished address. */
    if (!atomic_load(&guard_call)) {
        psp_service_release(&adapter);
        /* Only a successful unload leaves the kernel service unused. */
        if (adapter.id < 0) psp_service_release(&guard);
    }
#endif
}

/**
 * @brief Collect the readings that belong on the Now Playing status line.
 *
 * The system reads the jack directly. Reuse the switch position from the
 * current controller sample. A muted system can remember level 15, so the
 * reader supplies a distinct mute value before we consider a bar width.
 *
 * @param hold Switch position from this turn, 1 for on or 0 for off.
 * @return Independent readings by value. An unknown volume hides only the bar.
 */
PspStatus psp_status_read(int hold) {
    /* A failed jack query must leave the output label unknown. */
    PspStatus status;
    status.headphones = sceHprmIsHeadphoneExist();
    status.hold = hold;
    /* No address means no reliable number. Zero is a real volume step. */
    status.volume = read_volume ? read_volume() : PSP_VOLUME_UNKNOWN;
    /* No module pointer escapes into the screen or the audio worker. */
    return status;
}

/**
 * @brief Keep sound controls available while the screen is dim or dark.
 *
 * Main calls on each locked turn. A new lock forgets any key that was
 * held across the change. Then sample at most once per 30 milliseconds,
 * roughly every other display frame. The dark loop already waits 33 ms.
 * A missing module or Ignore leaves the system entirely in charge.
 * @param entering Nonzero only on the transition from open to locked.
 * @param now Low microseconds from the same clock used to dim the screen.
 */
void psp_status_hold_sound(int entering, unsigned int now) {
    static unsigned int last; /* Time of our last request, private to main. */
    /* Skip the clock comparison and every driver call when disabled. */
    if (!poll_sound || !app_state.hold_volume) return;
    /* Always reset on entry. Otherwise unsigned subtraction also measures
     * a short gap correctly when the 32-bit counter wraps through zero. */
    if (!entering && now - last < 30000u) return;
    last = now;
    poll_sound(entering);
}
