# One second to leave HOLD

An accidental flick through the center should leave the song playing.
The [display and ordinary controls](functions/controls.md#controls_read)
unlock immediately. Only the system POWER switch has a one-second window.
[Power lock](https://pspdev.github.io/pspsdk/psppower_8h.html) defers
a press until unlock. Instead, this experiment uses the system's sleep
question described by [PSP KillSwitch](https://github.com/crozone/PSP-KillSwitch).
The handler can decline one request with the [busy result](https://www.psdevwiki.com/psp/Error_Codes).

```mermaid
sequenceDiagram
    participant PSP
    participant Player
    participant Guard
    PSP->>Player: HOLD then first unlocked reading
    Player->>Guard: Remember release time
    PSP->>Player: POWER press
    Player->>Guard: Check battery and elapsed time
    Guard-->>Player: Keep playing for a protected flick
    PSP->>Guard: May I suspend?
    alt Protected press and still under one second
        Guard-->>PSP: Busy once
    else Ordinary press, low battery or expired
        Guard-->>PSP: Proceed
    end
```

Build with `./pspdev.sh make guard-test`. After PPSSPP checks and a fresh
PSPLink prompt, load `volume-reader.prx`, `power-guard.prx` and finally
`psplayer-guard.prx` from the build folder. The meter still only reads.
The separate guard needs kernel privileges to answer the sleep query.
The normal EBOOT and volume build do not import it. A PSPLink reset
unloads it. Nothing is installed as a firmware plugin.

The [player callback](playback-review.md#power_callback) forwards the
power service flags, independently of display refresh or dimming.
Only an observed HOLD release followed by a POWER press can arm the
guard. A low battery flag or failed battery check cancels it. A query
has no unique button identifier, so this is a timing test. One other
request arriving in that brief interval could consume the ticket.
A confirmed suspend always goes through to the player. Deliberate sleep
can still freeze the [debug session](003-device-status.md#recover-a-song-after-system-sleep).

## Test record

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

### [`module_start`](../tests/psplink/power_guard.c#L93)

Loading the module installs a question the firmware can ask. With no ticket, a normal press of POWER still puts the device to sleep. A failed registration is reported to PSPLink.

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

### [`psplayer_guard_switch`](../tests/psplink/power_guard.c#L129)

If HOLD ends at 12.0 seconds, a POWER notice at 12.3 qualifies. A low battery cancels the request. No previous HOLD means there is no reason to ignore POWER.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`guard_query`](../tests/psplink/power_guard.c#L53)

At 12.4 seconds the query takes the 12.0 timestamp and answers busy. At 13.0 the deadline has already passed. A second query gets zero in either case, so the firmware can proceed.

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
```

</details>

### [`module_stop`](../tests/psplink/power_guard.c#L110)

The system keeps a pointer to the handler. Unregister it while the module is still present. Even if that fails, cancel any permission to block sleep.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Allow sleep even if the PSP cannot remove the handler immediately. */
    atomic_store(&ticket, 0);
    return sceKernelUnregisterSysEventHandler(&handler);
}
```

</details>
