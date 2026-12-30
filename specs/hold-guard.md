# Leaving HOLD without accidental sleep

Suppose you slide the switch up from HOLD and your thumb goes a little
too far. By default a first POWER press within one second qualifies. The PSP may
wait until you let go to ask permission to sleep. YAPMP gives that
request up to three seconds from the first press. For example, touch
POWER at 00:00.150 and release at 00:01.250. The song keeps playing.
A first press at exactly 00:01.000 is an ordinary request to sleep. The [display and buttons](functions/controls.md#controls_read)
still return after the usual 60 ms of steady open readings. They never
wait out the rest of the second.

The app receives a button notification before a typical sleep request.
Ignoring that notification alone would leave the PSP free to sleep.
The [PSP SDK power lock](https://pspdev.github.io/pspsdk/psppower_8h.html)
can defer a request until unlock, which would put the console to sleep
a second later. Thanks to [crozone's PSP KillSwitch](https://github.com/crozone/PSP-KillSwitch)
for explaining how to answer the firmware's sleep query. YAPMP answers
busy once for a qualifying flick. During an ordinary sleep the guard
also handles [repeated POWER reports](003-device-status.md#wake-6--ignore-repeated-power-reports)
separately from this HOLD diagram. It leaves forced shutdown to the PSP.

```mermaid
sequenceDiagram
    participant PSP
    participant Player
    participant Guard
    PSP->>Player: HOLD then release notification
    Player->>Guard: Remember release time
    PSP->>Player: POWER press
    Player->>Guard: Check battery and first second after unlock
    Guard-->>Player: Keep playing for a protected flick
    PSP->>Guard: May I suspend?
    alt Pending press and less than three seconds since first push
        Guard-->>PSP: Busy once
    else Low battery or expired flick
        Guard-->>PSP: Proceed
    end
```

## How each launch reaches the guard

Build both with `./pspdev.sh make all volume-test`. The regular PSPLink
[launcher](001-development-tools/session-review.md#launch) waits for
`volume-reader.prx` and `power-guard.prx` before starting
`psplayer-volume.prx`. The read-only volume reader remains separate.
A PSPLink reset unloads the guard. There is no permanent plugin.

A card launch uses [device startup](volume-startup.md#psp_status_init)
to load the same kernel module from `codecs/power-guard.prx` and then
its [user adapter](guard-adapter.md) from `codecs/guard.prx`. If either
is missing, the guard remains disconnected and the meter can still work.
The callback [borrows the adapter](#psp_status_guard) for one notification
at a time. On exit main withdraws the address before releasing the pair.

The [player callback](playback-review.md#power_callback) forwards the
power service flags, independently of display refresh or dimming.
Only an observed HOLD release followed by a POWER press can protect a
flick. An ordinary press can separately [defer one query for audio cleanup](003-device-status.md#wake-5--application-managed-sleep). A timestamp in RAM gives one sleep query permission to answer busy.
A second POWER report within the selected interval can restore this permission
after a refusal. It cannot extend the three-second deadline. A low
battery flag or failed battery check cancels it. A query
has no unique button identifier, so this is a timing test. One other
request arriving in that brief interval could consume the ticket.
A confirmed suspend always goes through to the player. Deliberate sleep
can still freeze the [debug session](003-device-status.md#recover-a-song-after-system-sleep).

## Sound and switch settings

[Settings → HOLD behavior](functions/settings.md#hold-behavior) changes
the first deadline. At 500 ms, a press at 499 ms can qualify. One at
500 ms cannot. Off clears the pending permission on the next power notice.
Neither option changes how quickly normal buttons return.

The [controller service](https://github.com/uofw/uofw/blob/master/src/kd/ctrl/ctrl.c#L1759-L1781)
filters locked keys. With Accept, [main](#psp_status_hold_sound) asks
for a [key report](https://github.com/uofw/uofw/blob/master/include/syscon.h#L196-L228)
only during confirmed HOLD. The [driver's nonblocking check](https://github.com/uofw/uofw/blob/master/src/syscon/syscon.c#L861-L876)
returns 1 while the hardware is busy. The guard keeps one 96-byte request
in module memory so the player can move on to audio and drawing. A later
turn checks the result before using those bytes again. A fresh lock discards
any reply left over from the previous lock. [The sound call](#psplayer_guard_sound)
checks the physical lock again. It drops a bad report and waits for a clean
release. One tap requests one step. A one-second music key press requests
mute. A fresh tap while muted restores sound. Plus is suppressed while
the system volume limiter is on or unreadable. The player never changes
its own gain, the firmware limiter, the brightness or the button mappings.

```mermaid
sequenceDiagram
    participant Main
    participant Guard
    participant PSP
    Main->>Guard: Forget previous key on lock
    opt Accept while locked, at least 30 ms apart
        Main->>Guard: Sample keys
        Guard->>PSP: Is the previous sample ready?
        PSP-->>Guard: Busy, error or button bits
        Guard->>PSP: Queue a new sample only when free
        opt Valid gesture while still locked
            Guard->>PSP: Ask for one volume step or mute change
        end
    end
```

## Configurable HOLD checks

- The nine PPSSPP settings launches checked the English and Spanish
  pictures, cancellation, confirming preferences and saving only at exit.
  A private replay gave the loader `volume_keys=ignore` above `power_ms=500x`.
  Ignore survived the invalid number and the timer reverted to one second.
- The same malformed-file check passed on PSPLink. The physical PSP showed
  1 s and Accept initially. Cancel returned the identical picture. A normal
  exit and restart in Spanish showed 2 s and Ignorar. A second exit saved
  `1000` and `accept` in the test profile.
- During the first linked diagnostic USB disconnected without a result.
  The listener identified sleep and wake as the trigger for the crash.
  This gives no reliable result for the original synchronous sound read.
  The replacement uses the nonblocking request described above.
- PPSSPP and PSPLink both passed controlled sound reports with simulated
  writes. Scenarios included a held key at lock, a busy packet, a failed
  read, simultaneous keys, level bounds, volume limiting, mute at one
  second, unmute on a tap and Ignore skipping the reads entirely. They
  also checked POWER at the last included and first excluded microseconds.
  A separate PSP run using the real guard passed synthetic POWER flags
  without issuing a sleep request or reading physical sound keys.
- The regular HOLD replay on each platform rejected 31 brief glitches,
  including one while black. On PSP the first fresh shoulder press opened
  Playlist after unlock. These replays do not press the three physical
  sound buttons. Listener and installed-player checks remain separate.

## Test record

The first integrated build passed a simulated sequence in PPSSPP and
on PSP-3000 through PSPLink. A private test supplied the clock, battery
reading and registration in place of real power events. Both runs allowed
a normal press and a real suspend notification. A protected query at
999,999 microseconds was refused once. A duplicate query, a press at
1,000,000 microseconds, low battery and an unreadable battery all passed
through. The tests included combined release and POWER, clock wrap, and
the callback before startup and after cleanup. These controlled calls
cannot establish the timing of the physical switch.

A second run on the PSP linked the actual temporary kernel guard to
the callback. Synthetic switch flags kept playback from receiving a
sleep notice on an early press and sent one after 1.05 seconds. A
simulated battery error and a confirmed suspend both reached main.
This run never asked the console to enter sleep.

The regular EBOOT passed the PPSSPP tab and playback check with both
guard files present. The five resume launches also passed without the
helpers. PPSSPP cannot verify a custom firmware kernel load. The mock
launcher checked that both kernel module IDs arrive before the player
starts. The clean package check compared both guard files byte for byte.

### What happened with a longer push

The listener confirmed that a quick flick worked. Keeping the slider
up for about a second still put the PSP to sleep and the player froze
on wake. PSPLink reported two exceptions at `0x0BE80004`. The captured
thread was `update_thread` with the resume bit set. SELECT could no
longer exit. A PSPLink reset brought the shell back. The guard limits
accidental sleep. Recovery after an actual suspend remains separate.

The six diagnostic words keep the latest event of each kind. These
offsets are relative to the last unlock. They do not describe every
movement of the switch.

| Last event | Microseconds after unlock |
| --- | ---: |
| Sleep query declined | 133,510 |
| POWER reported | 150,165 |
| Sleep query received | 2,855,318 |

The first implementation used the one-second limit for both events and
forgot the unlock after a single press. The late query arrived 2,705,153
microseconds after the last POWER report. The revised guard separates the
two deadlines. A second query without a new POWER report still goes through.

**Automated retest.** A synthetic first press at 90 ms followed by the three
offsets above kept both queries protected. PPSSPP and PSPLink also checked
a one-second push, the last microsecond before three seconds, the first
excluded tick, low battery and clock wrap. On the PSP, a separate run
using the actual guard kept the simulated press protected at 1.15 seconds
and allowed a fresh press starting 1.05 seconds after unlock.

**Listener retest.** The revised timing worked for the listener.
Actual sleep still broke the player on wake. PSPLink reported two
exceptions at `0x08CBB000`. The sampled 32 bytes at each of the entry point,
main and the power callback were all zero despite nonzero code in the ELF.
The dump shows that those routines could no longer run as built. It does
not identify who changed their memory. A PSPLink reset recovered the shell.
Keep the standalone wake check separate from this guard test.

## Earlier experiments

With the first guard the listener reported that the PSP slept, then
confirmed that playback resumed in PSPLink. The listener wanted the
picture and controls to return immediately. The second build removes
the button delay and preserves a pending request across repeated POWER
reports. Six diagnostic words in module RAM record the last lock,
unlock, press, press flags, query and refusal. Reset discards them.

**Automated checks.** The desktop input test accepted Cross on the
reading immediately after unlock and ignored SELECT held through unlock.
A temporary PPSSPP harness substituted the clock and system registration
and ran the actual guard decisions. A query at 999,999 microseconds was
declined, one at 1,000,000 went through. Duplicate reports, a second
query, low battery, an actual suspend and a clock wrap were also checked.
PPSSPP continued sending sound during the black screen and restored
the player picture on release. Bookmark and indicator tests passed.

**Listener check on PSP-3000.** The listener reported that the updated
unlock and quick flick worked. A later deliberate suspend failed under
PSPLink. The listener restarted PSPLink and deferred further debugger
sleep tests. The restart removed both helpers, including the timing data.
The result confirms the feel of the controls on this run. It does not
prove which power event was declined. The earlier standalone copy still
contains the original release delay and has no kernel guard.

## Function review

### [`module_start`](../src/modules/system/power_guard.c#L213)

Loading the module registers a function that answers the firmware’s sleep question. With no ticket, a normal press of POWER still puts the device to sleep. A failed registration is reported to PSPLink.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Report an unavailable handler to the loader immediately. */
    return sceKernelRegisterSysEventHandler(&handler);
}
```

</details>

### [`psplayer_guard_switch`](../src/modules/system/power_guard.c#L268)

Press Play and then POWER at 20 ms. Protection starts before the worker
runs. Suppose output starts at 40 ms. A flick at 539 ms is still covered.
At 540 ms, check whether any of the [other three clocks](003-device-status.md#wake-8--half-a-second-after-each-initialization)
still protect the player. A cover load can overlap an audio start.
Giving them separate clocks keeps one from ending the other early.

If HOLD ends at 12.0 seconds, a POWER notice at 12.3 normally
qualifies for protection. A later ordinary press can instead ask
for time to close audio. ARM remembers when that preparation began.
FINISH returns one only if a query really was deferred within the
deadline. CANCEL forgets the press, for example after a file timeout.
A repeated push while closing audio can set one more bit in that
same word. After the PSP announces suspend or wake, use a separate
timestamp that main clears when controls return. No extra press can
authorize another request to sleep.

<details>
<summary>Read the full function</summary>

```c
int psplayer_guard_switch(unsigned int flags, unsigned int option) {
    /* Only the player sends these commands. No system notification may
     * stand in for a successful cleanup or request a second sleep. */
    if (!flags && option >= GUARD_ARM) {
        unsigned int now = sceKernelGetSystemTimeLow();
        /* A PSPLink guard may outlive the app. Clear all four clocks
         * when the player exits, even if a dialog was still starting. */
        if (option == GUARD_CLEAR) {
            /* Visit every owner once, leaving each slot idle. */
            for (unsigned int i = 0; i < INIT_COUNT; ++i) atomic_store(&opening[i], 0);
            /* Exit must never trigger a replacement suspend. */
            return 0;
        }
        /* For example, LAUNCH and INTERACTIVE are offsets 2 and 3.
         * Integer division gives slot 1 for both. A start is even and
         * a finish odd. Only the owner of that slot can finish it. */
        if (option >= GUARD_OPEN && option < GUARD_CLEAR) {
            unsigned int step = option - GUARD_OPEN;
            atomic_uint *slot = &opening[step / 2];
            /* Shifting by five divides by 32 without a 64-bit division
             * routine in the kernel. Add one to reserve zero for idle. */
            unsigned int ticks = ((sceKernelGetSystemTimeWide() >> 5) + 1u) & INIT_TIME;
            /* Start before calling the PSP, which may switch threads. */
            if (!(step & 1u)) atomic_store(slot, ticks | INIT_BUSY);
            /* A cleanup after the first block must never restart grace.
             * A real suspend may also have cleared this slot already. */
            else if (atomic_load(slot) & INIT_BUSY) atomic_store(slot, ticks ? ticks : 1u);
            /* A clock update never asks firmware to suspend. */
            return 0;
        }
        /* Only a second physical press can earn an extra refusal.
         * Before the first query there is nothing to replace yet.
         * If main just finished, never intercept its new request. */
        if (option == GUARD_REPEATED) {
            unsigned int pending_sleep = atomic_load(&handoff);
            /* FINISH takes the entire word, including this temporary bit. */
            if (pending_sleep & DEFERRED)
                atomic_compare_exchange_strong(&handoff, &pending_sleep, pending_sleep | EXTRA);
            /* A repeat never authorizes another manual sleep. */
            return 0;
        }
        /* Firmware already began suspend or wake. Protect a new flick
         * only until main returns to normal input or one second passes. */
        if (option == GUARD_RECOVERING || option == GUARD_END) {
            atomic_store(&recovery_press, option == GUARD_RECOVERING ? now : 0);
            /* Neither command can authorize a replacement request. */
            return 0;
        }
        /* A new press needs an unused slot. At clock wrap an even time
         * of zero is reserved for idle, so prefer normal firmware sleep. */
        if (option == GUARD_ARM) {
            unsigned int empty = 0;
            unsigned int start = now & TIME_MASK;
            /* Never replace an outstanding HOLD decision. */
            return start && !atomic_load(&ticket) &&
                   atomic_compare_exchange_strong(&handoff, &empty, start);
        }
        /* Disarm before main can ask for sleep. A failed cleanup, a
         * late finish or a query that never arrived grants no replay. */
        unsigned int saved = atomic_exchange(&handoff, 0);
        return option == GUARD_FINISH && (saved & DEFERRED) &&
               now - (saved & TIME_MASK) < HANDOFF_US;
    }
    unsigned int grace_ms = option; /* Ordinary reports carry the HOLD delay. */
    /* Never hide a real transition behind the startup window. A fresh
     * worker after wake will establish its own opening time. */
    if (flags & (PSP_POWER_CB_BATTERY_LOW | PSP_POWER_CB_SUSPENDING |
                 PSP_POWER_CB_STANDBY | PSP_POWER_CB_RESUMING | PSP_POWER_CB_RESUME_COMPLETE)) {
        /* Give firmware priority even if several loads overlap. */
        for (unsigned int i = 0; i < INIT_COUNT; ++i) atomic_store(&opening[i], 0);
        atomic_store(&recovery_press, 0);
    }
    /* A real transition or battery warning overrides any pending press.
     * Never put the PSP back to sleep just after it has woken up. */
    if (flags & (PSP_POWER_CB_BATTERY_LOW | PSP_POWER_CB_SUSPENDING |
                 PSP_POWER_CB_STANDBY | PSP_POWER_CB_RESUMING |
                 PSP_POWER_CB_RESUME_COMPLETE | PSP_POWER_CB_HOLD_SWITCH))
        atomic_store(&handoff, 0);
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
    /* Examine clocks only on a physical press. A completed keyboard
     * at 1000 ms protects 1499 ms, but 1500 ms allows normal sleep.
     * The age mask handles rollover of our 31-bit time field. */
    if (flags & PSP_POWER_CB_POWER_SWITCH) {
        unsigned int ticks = ((now >> 5) + 1u) & INIT_TIME;
        /* Any one active clock is enough. Expired slots can be cleared
         * only if another thread has not started a new operation there. */
        for (unsigned int i = 0; i < INIT_COUNT; ++i) {
            unsigned int stamp = atomic_load(&opening[i]);
            /* Unused clocks make no claim on this press. */
            if (!stamp) continue;
            unsigned int limit = stamp & INIT_BUSY ? INIT_LIMIT_TICKS : INIT_GRACE_TICKS;
            /* Leave the player running and remember one refusal for
             * when the switch springs back, even after this clock ends. */
            if (((ticks - stamp) & INIT_TIME) < limit) {
                atomic_store(&recovery_press, (unsigned int)now);
                return 1;
            }
            atomic_compare_exchange_strong(&opening[i], &stamp, 0);
        }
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
```

</details>

### [`guard_query`](../src/modules/system/power_guard.c#L144)

Try an ordinary press at 8,000 microseconds. A query at 10,000
changes the stored 8,000 to 8,001. That last bit tells main it owes the
PSP a replacement request. If another query arrives without
a second push, let it through and erase that promise. With a second
push, the value becomes 8,003. We can decline that extra query and
return to 8,001 without losing the original request. A protected HOLD flick uses a separate
timestamp. Declining that query must never cause a later sleep.

<details>
<summary>Read the full function</summary>

```c
static int guard_query(int id, char *name, void *data, int *result) {
    (void)name;
    (void)data;
    (void)result;
    /* A transition already in progress must always finish. */
    if (id != 0x100) return 0;
    /* A query can arrive before the user callback. Keep its time even
     * when we have no permission to prevent sleep. */
    observed.query = sceKernelGetSystemTimeLow();
    /* A push during wake or any startup must not put the PSP to sleep.
     * Taking the timestamp spends this permission even if it expired. */
    unsigned int repeat = atomic_exchange(&recovery_press, 0);
    /* An old report can never guard the listener's next ordinary sleep. */
    if (repeat && observed.query - repeat < HANDOFF_US) return (int)0x80000021u;
    /* Only one caller can receive the old time, even across a thread switch. */
    unsigned int pressed = atomic_exchange(&ticket, 0);
    /* A HOLD flick must never be replayed as a deliberate sleep. */
    if (!pressed) {
        unsigned int start = atomic_load(&handoff);
        /* When a second push follows a refused query, drop just that
         * extra push. Keep the original request for main. If main already
         * finished, its own suspend query must pass without interference. */
        if ((start & EXTRA) && observed.query - (start & TIME_MASK) < HANDOFF_US) {
            /* One atomic comparison makes a concurrent finish win safely. */
            if (atomic_compare_exchange_strong(&handoff, &start, start & ~EXTRA))
                return (int)0x80000021u;
            /* A change of owner means we no longer have a refusal to spend. */
            return 0;
        }
        /* No pending switch, an expired deadline or a repeated query
         * means let the PSP proceed. A second query cancels any replay. */
        if (!start || (start & DEFERRED) || observed.query - start >= HANDOFF_US) {
            atomic_compare_exchange_strong(&handoff, &start, 0);
            return 0;
        }
        /* If main finished between the read and this claim, the original
         * query must pass. Otherwise decline exactly this one query. */
        if (!atomic_compare_exchange_strong(&handoff, &start, start | DEFERRED))
            return 0;
        return (int)0x80000021u; /* Firmware busy, same answer as a HOLD flick. */
    }
    /* The PSP may ask only when the switch springs back. Count from
     * the first push, even if the low clock rolled over in between.
     * A prolonged push still belongs to the firmware. */
    if (observed.query - pressed >= PRESS_US) return 0;
    /* SCE_ERROR_BUSY declines this query without queuing a later sleep. */
    observed.declined = observed.query;
    return (int)0x80000021u;
}
```

</details>

### [`module_stop`](../src/modules/system/power_guard.c#L230)

The system keeps a pointer to the handler. Unregister it while the module is still present. Even if that fails, cancel any permission to block sleep.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Allow sleep even if the PSP cannot remove the handler immediately. */
    atomic_store(&handoff, 0);
    atomic_store(&recovery_press, 0);
    /* Each slot belongs to a different startup, so clear all on unload. */
    for (unsigned int i = 0; i < INIT_COUNT; ++i) atomic_store(&opening[i], 0);
    atomic_store(&ticket, 0);
    /* A busy packet still belongs to the hardware. Refuse to unload
     * its storage rather than freeing memory under a pending write. */
    if (pending && sceSysconCmdSync(&report, 1) == 1) return (int)0x80000021u;
    /* The last request is finished, even if the key read itself failed. */
    return sceKernelUnregisterSysEventHandler(&handler);
}
```

</details>

### [`psp_status_guard`](../src/lib/psp_status.c#L67)

A notification carries the HOLD delay in milliseconds. A command
such as FINISH carries a separate number above every possible delay.
A zero result when the guard is absent tells main to leave sleep to
the PSP. Counting callers before borrowing the address lets the player
shut down without unloading code another thread is still executing.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`psplayer_guard_sound`](../src/modules/system/power_guard.c#L441)

Try a minus tap at 15. The first locked reading with all sound keys up arms a gesture. Minus asks for 14, then a held button cannot register again until released. A short packet or a chord also forces a release before another attempt.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`psp_status_hold_sound`](../src/lib/psp_status.c#L233)

Main uses the existing screen timer. At lock it discards any old press. Another check 16 ms later is too early. At 33 ms it asks for a reading, even when the picture is black. Ignore skips the service entirely.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>
