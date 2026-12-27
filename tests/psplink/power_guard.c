/**
 * @file power_guard.c
 * @brief Ignore one accidental flick of POWER when leaving HOLD.
 *
 * A thumb can push the slider past the middle on the way out of HOLD.
 * The test player reports the press here. Later the PSP asks system
 * modules if it can sleep. Only a kernel module gets to answer that
 * question. Decline once, during the first second after release.
 *
 * PSPLink loads this module separately from the read-only volume meter.
 * It owns one registration until stopped. There is no polling thread,
 * file access or saved pointer into the player.
 */
#include "power_guard.h"
#include <pspkernel.h>
#include <psppower.h>
#include <pspsysevent.h>
#include <stdatomic.h>

/* The PSP reserves system events for kernel modules. Version 1.0. */
PSP_MODULE_INFO("PSPlayerGuard", PSP_MODULE_KERNEL, 1, 0);

/* The system and the player can take turns at any instruction. A ticket
 * holds the time of release and can be taken just once. Zero means none.
 *
 *   HOLD release        POWER press       sleep query      1,000,000 us
 *   0 ----------------- 300,000 --------- 400,000 -------- excluded
 *   remember time       publish ticket    consume once     allow sleep
 */
static atomic_uint ticket;
#define RELEASE_US 1000000u /* One second measured in microseconds. */

/* After a failed test, PSPLink can inspect these six words without
 * printing during playback. Clock values are low microseconds. A zero
 * means that event has not yet been recorded. Reset discards all six. */
static volatile struct {
    unsigned int hold, unlock, press, flags, query, declined;
} observed;

/**
 * @brief Allow the PSP to sleep unless a recent press left a ticket.
 *
 * The PSP can ask about sleep repeatedly. Taking the ticket before
 * answering prevents a repeated request from trapping the system.
 * Unrelated events leave the ticket alone.
 *
 * @param id System event number. Only 0x100 asks whether to suspend.
 * @param name Borrowed event label, unused.
 * @param data Borrowed event parameters, unused.
 * @param result Optional system result pointer, left untouched.
 * @return The PSP busy error for a protected query, zero to allow it.
 */
static int guard_query(int id, char *name, void *data, int *result) {
    (void)name;
    (void)data;
    (void)result;
    /* A transition already in progress must always finish. */
    if (id != 0x100) return 0;
    /* A query can arrive before the user callback. Keep its time even
     * when we have no permission to prevent sleep. */
    observed.query = sceKernelGetSystemTimeLow();
    /* Only one caller can receive the old time, even across a thread switch. */
    unsigned int released = atomic_exchange(&ticket, 0);
    /* A timer or other sleep request normally finds no matching press. */
    if (!released) return 0;
    /* Unsigned subtraction survives a clock wrap between press and query.
     * A long push crossing the deadline belongs to the firmware. */
    if (observed.query - released >= RELEASE_US) return 0;
    /* SCE_ERROR_BUSY declines this query without queuing a later sleep. */
    observed.declined = observed.query;
    return (int)0x80000021u;
}

/* The PSP keeps this address until unregister. The mask selects the
 * suspend family. guard_query checks the exact event within that family. */
static PspSysEventHandler handler = {
    .size = sizeof(PspSysEventHandler),
    .name = "PSPlayer HOLD",
    .type_mask = 0x0000ff00,
    .handler = guard_query
};

/**
 * @brief Register the sleep query handler when PSPLink loads this test.
 *
 * Registration alone cannot block sleep. Until the player's callback
 * reports a recent switch crossing, the ticket stays zero.
 *
 * @param args Unused argument length in bytes.
 * @param argp Unused loader buffer.
 * @return Zero for success or the system's registration error.
 */
int module_start(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Report an unavailable handler to the loader immediately. */
    return sceKernelRegisterSysEventHandler(&handler);
}

/**
 * @brief Remove the system's reference before unloading the guard.
 *
 * A later sleep query must never jump into a module that has gone away.
 * Tell the loader about a busy handler so the module can stay resident.
 *
 * @param args Unused argument length in bytes.
 * @param argp Unused loader buffer.
 * @return Zero on success or the system's unregister error.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Allow sleep even if the PSP cannot remove the handler immediately. */
    atomic_store(&ticket, 0);
    return sceKernelUnregisterSysEventHandler(&handler);
}

/**
 * @brief Distinguish a quick overshoot from a normal press of POWER.
 *
 * Only the player's callback thread records switch positions. A release
 * at 12 seconds followed by POWER at 12.3 seconds qualifies. At 13 seconds
 * the same press must allow normal sleep. Remember the full clock here
 * because the player can run for hours between presses.
 *
 * @param flags Power service bits passed by value from the test player.
 * @return One when the player should keep playing through this press.
 */
int psplayer_guard_switch(unsigned int flags) {
    /* No protection at startup. These two values survive between calls. */
    static int held;
    static unsigned long long released;
    unsigned long long now = sceKernelGetSystemTimeWide();
    /* Save the complete press report before checking battery flags.
     * Otherwise a low battery would look like a missing POWER signal. */
    if (flags & PSP_POWER_CB_POWER_SWITCH) {
        observed.press = (unsigned int)now;
        observed.flags = flags;
    }
    /* Low battery and real sleep or wake always take priority over a
     * flick. Cancel any earlier release and let the player handle them. */
    if (flags & (PSP_POWER_CB_BATTERY_LOW | PSP_POWER_CB_SUSPENDING |
                 PSP_POWER_CB_RESUMING | PSP_POWER_CB_RESUME_COMPLETE)) {
        held = 0;
        released = 0;
        atomic_store(&ticket, 0);
        return 0;
    }
    /* A fresh lock cancels an earlier release. No timer runs during
     * HOLD, even if the listener plays an entire album. */
    if (flags & PSP_POWER_CB_HOLD_SWITCH) {
        observed.hold = (unsigned int)now;
        held = 1;
        released = 0;
        atomic_store(&ticket, 0);
        return 0;
    }
    /* A quick movement can report unlock and POWER together. Record
     * the first unlocked notification before testing the POWER bit. */
    if (held) {
        observed.unlock = (unsigned int)now;
        held = 0;
        released = now;
    }
    /* Battery updates never create a ticket. Preserve one already given
     * because the switch can spring back before the sleep query arrives. */
    if (!(flags & PSP_POWER_CB_POWER_SWITCH)) return 0;
    /* The PSP can report a button more than once before the query.
     * A duplicate must neither cancel the first ticket nor extend it. */
    unsigned int pending = atomic_load(&ticket);
    if (pending && (unsigned int)now - pending < RELEASE_US) {
        /* Keep audio running while the same press awaits a decision. */
        return 1;
    }
    /* Zero means unarmed. At the exact wrap of the low word, allow
     * sleep instead of handing off an ambiguous time. */
    if (!(unsigned int)released || now - released >= RELEASE_US) {
        atomic_store(&ticket, 0);
        return 0;
    }
    /* Pass just the low word for the short interval before the query.
     * A second press must not reuse this release. */
    atomic_store(&ticket, (unsigned int)released);
    released = 0;
    return 1;
}
