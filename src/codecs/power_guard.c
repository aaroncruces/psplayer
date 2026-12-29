/**
 * @file power_guard.c
 * @brief Ignore one accidental flick of POWER when leaving HOLD.
 *
 * A thumb can push the slider past the middle on the way out of HOLD.
 * The player forwards its power notifications here. Later the PSP asks system
 * modules if it can sleep. Only a kernel module gets to answer that
 * question. By default give the listener one second to reach POWER and then up
 * to three seconds to let go. The picture can wake in the meantime.
 *
 * PSPLink or the card launcher starts this module separately from the
 * read-only meter. It owns one registration until stopped. The player
 * supplies flags such as HOLD down or battery low, never a pointer.
 * The firmware can ask about sleep on a different thread. We hand it
 * one timestamp in RAM. No file access or polling thread is needed.
 *
 * Main can also ask for a sound button reading while locked. For
 * example, tapping minus at 15 asks the system for 14. We read the
 * keys separately because normal button reports hide them in HOLD.
 * The volume meter continues to read the level the system accepted.
 */
#include "power_guard.h"
#include "lib/psp_status.h"
#include <pspimpose_driver.h>
#include <pspkernel.h>
#include <psppower.h>
#include <pspsysevent.h>
#include <stdatomic.h>

/* The PSP reserves system events for kernel modules. Version 1.0. */
PSP_MODULE_INFO("PSPlayerGuard", PSP_MODULE_KERNEL, 1, 0);

/* The power callback and the firmware can interrupt each other.
 * Publish the first POWER time as one word so the query can consume
 * it in one step. Each report can protect at most one query. An empty
 * word (zero) lets the PSP sleep. Both limits exclude the right edge.
 *
 * Default example
 * Time since unlock     0       150 ms       1 s               3.15 s
 * Start a new press     [---------------------)
 * Finish this press             [-------------------------------)
 */
static atomic_uint ticket;
#define MAX_GRACE_MS 3000u /* Longest interval offered in Settings. */
#define PRESS_US   3000000u /* Cover a late query, 2.7 s on the PSP-3000. */

/* After a failed test, PSPLink can inspect these six words without
 * printing during playback. Clock values are low microseconds. A zero
 * means that event has not yet been recorded. Reset discards all six. */
static volatile struct {
    unsigned int hold, unlock, press, flags, query, declined;
} observed;

/* Syscon is the chip that reads physical switches. The ordinary controller
 * reading hides even + and - during HOLD. Ask for a single, read-only key
 * report without replacing firmware callbacks. One aligned packet lives in
 * this module. The driver can still be filling it after main returns to
 * the player, so it must never point into a temporary function stack.
 *
 *   byte  0       12             28             44            96
 *         | driver | request (16) | reply (16)   | driver      |
 *   reply    [0..2] header  [3..6] keys, with HOLD in 4 and sound in 5
 */
typedef struct key_report {
    unsigned int header[3];
    unsigned char request[16];
    unsigned char reply[16];
    unsigned int scratch[13];
} KeyReport;
_Static_assert(sizeof(KeyReport) == 96, "Syscon needs its full packet");
/* These kernel imports have no declarations in the installed SDK.
 * Null callback and argument leave collection to the next input turn. */
extern int sceSysconCmdExecAsync(KeyReport *packet, unsigned int flags,
                                 int (*callback)(KeyReport *, void *), void *arg);
extern int sceSysconCmdSync(KeyReport *packet, unsigned int no_wait);
static KeyReport report __attribute__((aligned(64))) = {.request = {7, 2}};
static int pending; /* One packet at most. The driver owns it until completion. */
static int discard; /* Ignore an old reply that crossed into a new lock. */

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
    unsigned int pressed = atomic_exchange(&ticket, 0);
    /* An unrelated request or a second query alone must go through. */
    if (!pressed) return 0;
    /* The PSP may ask only when the switch springs back. Count from
     * the first push, even if the low clock rolled over in between.
     * A prolonged push still belongs to the firmware. */
    if (observed.query - pressed >= PRESS_US) return 0;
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
 * @brief Register the sleep query handler when either launcher starts the guard.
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
    /* A busy packet still belongs to the hardware. Refuse to unload
     * its storage rather than freeing memory under a pending write. */
    if (pending && sceSysconCmdSync(&report, 1) == 1) return (int)0x80000021u;
    /* The last request is finished, even if the key read itself failed. */
    return sceKernelUnregisterSysEventHandler(&handler);
}

/**
 * @brief Distinguish a quick overshoot from a normal press of POWER.
 *
 * Only the player's callback thread records switch positions. A release
 * at 12 seconds followed by POWER at 12.3 qualifies by default. Letting
 * go at 13.4 seconds still counts. A first press at 13 seconds goes
 * through normally. Repeated reports for the earlier push never move
 * its 15.3 second deadline. Keep full times here because a listener
 * can go hours between presses.
 *
 * @param grace_ms Listener's chosen window in milliseconds. Zero allows sleep.
 * @param flags Power service bits passed by value from the player.
 * @return One when the player should keep playing through this press.
 */
int psplayer_guard_switch(unsigned int flags, unsigned int grace_ms) {
    /* Only this callback uses these values. Zero means there is no
     * lock, release or qualifying first press to remember at startup. */
    static int held;
    static unsigned long long released, first_press;
    unsigned long long now = sceKernelGetSystemTimeWide();
    /* Save the complete press report before checking battery flags.
     * Otherwise a low battery would look like a missing POWER signal. */
    if (flags & PSP_POWER_CB_POWER_SWITCH) {
        observed.press = (unsigned int)now;
        observed.flags = flags;
    }
    /* Low battery and real sleep or wake always take priority over a
     * flick. Cancel any earlier release and let the player handle them. */
    /* Off or a value outside the supported range also clears any
     * earlier ticket. Check the limit before converting to microseconds. */
    if (!grace_ms || grace_ms > MAX_GRACE_MS ||
        (flags & (PSP_POWER_CB_BATTERY_LOW | PSP_POWER_CB_SUSPENDING |
                  PSP_POWER_CB_RESUMING | PSP_POWER_CB_RESUME_COMPLETE))) {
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
        first_press = 0;
    }
    /* Battery updates never create a ticket. Preserve one already given
     * because the switch can spring back before the sleep query arrives. */
    if (!(flags & PSP_POWER_CB_POWER_SWITCH)) return 0;
    /* A repeated report with a query still pending belongs to the
     * original push. It must not stop audio or restart the three seconds. */
    if (atomic_load(&ticket) && now - first_press < PRESS_US) return 1;
    /* Once a query consumes the ticket, only another POWER report in
     * the chosen interval can arm it again. This covers a switch
     * that reports a second push 17 ms after the first refusal. */
    if (!released || now - released >= grace_ms * 1000u) {
        atomic_store(&ticket, 0);
        return 0;
    }
    /* Save the first press once per unlock. Even a second push in the
     * same interval cannot extend the deadline. At the exact low-word
     * wrap, reserve zero for an empty ticket and allow ordinary sleep. */
    if (!first_press) first_press = now;
    /* An unrepresentable time must not pause protection indefinitely. */
    if (!(unsigned int)first_press) return 0;
    /* A real POWER report can now decline one query. Keep audio running. */
    atomic_store(&ticket, (unsigned int)first_press);
    return 1;
}

/**
 * @brief Let only a deliberate sound key change the PSP level during HOLD.
 *
 * One tap of minus at 15 requests 14. Keeping it down cannot race to zero.
 * Hold the music key for one second to mute and tap it again to unmute.
 * Main calls here while locked. All driver data stays in the helper.
 * Failed readings cancel the gesture until the listener releases the keys.
 *
 * @param reset Nonzero at lock boundaries to discard a previous press.
 */
void psplayer_guard_sound(int reset) {
    /* Keys occupy bits 0, 1 and 3 of the third button byte. Require a
     * released sample before accepting a new gesture after locking. */
    enum { PLUS = 1, MINUS = 2, NOTE = 8, WAIT_RELEASE = 255 };
    static unsigned int previous = WAIT_RELEASE;
    static unsigned int note_start; /* Microseconds when the music key went down. */
    /* The previous lock might have ended before its final reply.
     * Do not interpret it as a release or a key in this new lock. */
    if (reset) {
        previous = WAIT_RELEASE;
        discard = pending;
        return;
    }
    /* Collect the previous request without waiting. With no request,
     * start one below and wait for the next input turn to see a button. */
    int result = pending ? sceSysconCmdSync(&report, 1) : -1;
    /* One means busy. Reusing this packet now could corrupt the read. */
    if (result == 1) return;
    /* Seven bytes cover the header and all keys. Bit 5 goes high on
     * unlock. Drop incomplete replies and leave unlocked keys to the PSP. */
    int valid = !result && !discard && report.reply[1] >= 7 && !(report.reply[4] & 0x20);
    /* Pressed keys read zero. Copy only three bits before returning
     * the packet. For example 0xfd becomes 2, the minus button. */
    unsigned int down = ~report.reply[5] & (PLUS | MINUS | NOTE);
    discard = 0;
    /* Command 7 with length 2 reads the four button bytes. The system
     * fills the checksum and reply. Never install a firmware callback. */
    pending = sceSysconCmdExecAsync(&report, 0, NULL, NULL) == 0;
    /* After any failure require a clean release before making a change. */
    if (!valid || !pending) {
        previous = WAIT_RELEASE;
        return;
    }
    /* Seeing all three released arms the next single key press. */
    if (!down) {
        previous = 0;
        return;
    }
    /* Ignore chords and changes between keys until a clean release. */
    if (previous && previous != down) {
        /* Adding + halfway through a music-key hold cancels mute too. */
        previous = WAIT_RELEASE;
        return;
    }
    /* A music key held for a second mutes once. A fresh tap while
     * muted restores sound without changing the saved volume number. */
    if (down == NOTE) {
        unsigned int now = sceKernelGetSystemTimeLow();
        /* Only the first sample starts the timer and tests for unmute. */
        if (!previous) {
            int muted = sceImposeGetParam(PSP_IMPOSE_MUTE);
            /* Unknown state cancels the gesture. Only 1 confirms mute. */
            if (muted != 0) {
                /* A failed write leaves the driver in charge of its state. */
                if (muted == 1) sceImposeSetParam(PSP_IMPOSE_MUTE, 0);
                previous = WAIT_RELEASE;
                return;
            }
            previous = NOTE;
            note_start = now;
        } else if (now - note_start >= 1000000u) {
            /* Latch after one request, even if the driver refuses it. */
            sceImposeSetParam(PSP_IMPOSE_MUTE, 1);
            previous = WAIT_RELEASE;
        }
        /* A short tap while audible has no effect on the equalizer. */
        return;
    }
    /* One step per press limits surprises in a pocket. The driver
     * retains its own volume limits and the application gain stays fixed. */
    previous = WAIT_RELEASE;
    /* A chord is ambiguous, so wait for the next deliberate press. */
    if (down != PLUS && down != MINUS) return;
    int level = sceImposeGetParam(PSP_IMPOSE_MAIN_VOLUME);
    /* Never interpret an error code as a volume. */
    if (level < 0 || level > PSP_VOLUME_STEPS) return;
    /* AVLS is the system volume limiter. Leave increases to the
     * firmware when it is active or its state cannot be read. */
    if (down == PLUS && sceImposeGetParam(PSP_IMPOSE_AVLS) != 0) return;
    /* A single tap at 15 requests either 16 or 14. */
    int next = level + (down == PLUS ? 1 : -1);
    /* At either end of the scale leave the existing setting alone. */
    if (next >= 0 && next <= PSP_VOLUME_STEPS) {
        /* The meter reads the actual result on its next poll. */
        sceImposeSetParam(PSP_IMPOSE_MAIN_VOLUME, next);
    }
}
