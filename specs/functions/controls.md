# How a press becomes an action

[Function index](README.md) · [Current bindings](../controls.md#current-player)

Start with Square. The PSP reports exactly the same button on every
screen. [controls_read](#controls_read) checks which screen is open and
tells [main](../003-now-playing.md#update_current_screen) whether to stop
or toggle pause. Neither screen needs a table of PSP button numbers.

Each turn uses a small [InputSample](../../src/input/controls.h). Its
`actions` field holds requests for this turn. Its `hold` field answers
a different question, whether the switch is still on. That lets the
[status display](../003-device-status.md#now_playing_poll) check the
switch every sixth turn without missing a switch that stayed on.

## Try the desktop test

Run from the project root with the [local SDK headers](../../scripts/sync-pspsdk-headers.sh)
available. The compiler uses the PSP's actual button definitions. The
test supplies the sequence of readings.

```sh
mkdir -p tmp
cc -std=c11 -O2 -Wall -Wextra -Werror -Isrc -isystem .pspsdk/psp/sdk/include \
    src/input/controls.c src/state/app_state.c tests/check-controls.c -o tmp/check-controls
tmp/check-controls
```

## `src/input/controls.c`

### [`controls_hold_phase`](../../src/input/controls.c#L34)

Slide HOLD down at second 20. At second 29 the picture is still dim. At 30 the display goes dark. The subtraction uses the system clock, so pausing a song has no effect on this deadline.

<details>
<summary>Read the full function</summary>

```c
HoldPhase controls_hold_phase(HoldPhase previous, int locked, unsigned int now) {
    /* Only main calls here. This timestamp belongs to one lock interval. */
    static unsigned int began;
    /* Unlock wins even if the timer expired during this same turn. */
    if (!locked) return HOLD_OPEN;
    /* Stay dark until the listener releases the switch. */
    if (previous == HOLD_DARK) return HOLD_DARK;
    /* Saving this on every turn would restart the countdown forever. */
    if (previous == HOLD_OPEN) began = now;
    /* At exactly ten seconds the last dim frame has run its course. */
    return now - began >= 10000000u ? HOLD_DARK : HOLD_DIM;
}
```

</details>

### [`controls_read`](../../src/input/controls.c#L59)

HOLD blocks even SELECT. An open reading must last one second. A locked
sample or a failed read starts the wait over. The first accepted release tells us which keys
are already down. For example, Cross held through unlock cannot start
a song until you release and press it again.

With the switch open, press START alone and you get no action. Press SELECT with Cross and
the reader returns Exit immediately. This prevents starting a song while
closing the player. PSPLink receives control only after the app exits.

Try holding Cross across two turns. On the first turn the old Cross bit is
zero, so Confirm opens an album. On the second turn the old bit is one, and
the same button cannot start the first song inside. A failed read between those
turns leaves the last good bits intact.

In Browse, a shoulder pressed with Cross opens Now Playing even if the
queue is empty. It leaves the highlighted track silent.

Now try two different buttons together. Down and Cross in Files produce
4 + 8 = 12. The [browser](../002-folder-playback.md#file_browser_screen_update)
can test the two bits independently. On Now Playing only one request wins.
Square with Cross sends Stop, so the [player](../003-now-playing.md#now_playing_update)
cannot restart the song in that turn.

<details>
<summary>Read the full function</summary>

```c
int controls_read(InputSample *sample) {
    /* Static storage starts at zero and survives a screen change. The
     * temporary pad belongs to this call and receives one PSP reading. */
    static unsigned int previous;
    /* A candidate release needs a start time and a separate flag because
     * zero is also a valid time when the microsecond counter wraps. */
    static unsigned int released_at;
    static int releasing;
    SceCtrlData pad;
    /* Zero means no sample and a negative value means an error. Preserve
     * previous in both cases or a held button could look newly pressed. */
    if (sceCtrlReadBufferPositive(&pad, 1) <= 0) {
        /* A gap cannot prove a continuous release. Start timing again
         * on the next good unlocked sample, keeping the saved buttons. */
        releasing = 0;
        return 0;
    }

    /* Compare the last accepted HOLD bit with the raw switch. While
     * testing a release, retain HOLD in the reading saved below. This
     * also keeps main's original ten-second countdown running. */
    int was_locked = (previous & PSP_CTRL_HOLD) != 0;
    if (was_locked && !(pad.Buttons & PSP_CTRL_HOLD)) {
        /* Measure real time because the screen-off loop polls less often. */
        unsigned int now = sceKernelGetSystemTimeLow();
        /* Only the first open reading starts the one-second wait. */
        if (!releasing) {
            released_at = now;
            releasing = 1;
        }
        /* Unsigned subtraction survives the clock wrapping through zero. */
        if (now - released_at < 1000000u) pad.Buttons |= PSP_CTRL_HOLD;
    } else {
        /* A return to HOLD cancels a suspected release. During ordinary
         * unlocked use there is no timer to run and no clock to read. */
        releasing = 0;
    }

    /* ~ flips each old bit. The & keeps a button only if it is down now
     * and was up last time. Remember releases too, even on a quiet turn. */
    unsigned int pressed = pad.Buttons & ~previous;
    /* The system can hide a held key until unlock. Remember that first
     * unlocked sample as well, so a pocket press cannot exit or skip. */
    previous = pad.Buttons;
    sample->hold = (pad.Buttons & PSP_CTRL_HOLD) != 0;
    sample->actions = 0;
    /* Still report the switch, but block every app command in both tabs.
     * Sound keys stay under system control and may be locked too. */
    if (sample->hold || was_locked) return 1;
    /* Most turns have no new press. Main can still update the indicators. */
    if (!pressed) return 1;

    /* SELECT takes priority even if Cross arrived in the same reading.
     * Return immediately so an exit never starts a song. START stays
     * free for a future menu and pressing it alone takes no action. */
    if (pressed & PSP_CTRL_SELECT) {
        sample->actions = ACTION_EXIT;
        return 1;
    }

    /* Either shoulder has the same meaning. The | combines both bits
     * so the test succeeds for L, R or both at once. */
    unsigned int shoulders = PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER;
    /* On Now Playing, one command wins. Leaving takes priority over
     * Stop, then Play/Pause, then Previous and finally Next. */
    if (app_state.active_screen == AUDIO_PLAYER) {
        /* Circle and both shoulders all return to the existing browser. */
        if (pressed & (PSP_CTRL_CIRCLE | shoulders)) sample->actions = ACTION_BACK;
        /* Stopping must win over replay when both face buttons go down. */
        else if (pressed & PSP_CTRL_SQUARE) sample->actions = ACTION_STOP;
        /* The screen knows whether Cross means start, pause or resume. */
        else if (pressed & PSP_CTRL_CROSS) sample->actions = ACTION_PLAY_PAUSE;
        /* Opposite directions together choose the preceding song. */
        else if (pressed & PSP_CTRL_LEFT) sample->actions = ACTION_PREVIOUS;
        /* Only a remaining Right press can advance the queue. */
        else if (pressed & PSP_CTRL_RIGHT) sample->actions = ACTION_NEXT;
        /* Even an unassigned button ends here. Never apply the browser
         * meaning of Square or Cross to this same press. */
        return 1;
    }

    /* L and R always open Now Playing, including its empty view.
     * Stop here so holding Cross at the same time cannot start a row. */
    if (pressed & shoulders) {
        sample->actions = ACTION_SHOW_PLAYER;
        return 1;
    }

    /* Outside Now Playing a playback command can accompany navigation.
     * |= adds a request without erasing earlier ones from this reading. */
    if (pressed & PSP_CTRL_SQUARE) sample->actions |= ACTION_PLAY_PAUSE;
    /* Stop takes precedence over skipping but leaves pause independent. */
    if (pressed & PSP_CTRL_TRIANGLE) sample->actions |= ACTION_STOP;
    /* Previous wins if both directions arrive without Stop. */
    else if (pressed & PSP_CTRL_LEFT) sample->actions |= ACTION_PREVIOUS;
    /* Right by itself moves forward one song. */
    else if (pressed & PSP_CTRL_RIGHT) sample->actions |= ACTION_NEXT;

    /* Now Playing returned above. In Browse, Back also works while the
     * file worker is looking for the rows of an album. */
    if (pressed & PSP_CTRL_CIRCLE) sample->actions |= ACTION_BACK;
    /* Keep both directions so Browse can apply the bounds of its list. */
    if (pressed & PSP_CTRL_UP) sample->actions |= ACTION_UP;
    /* Down may move the highlight before a simultaneous Confirm. */
    if (pressed & PSP_CTRL_DOWN) sample->actions |= ACTION_DOWN;
    /* Confirm chooses the row under the highlight. */
    if (pressed & PSP_CTRL_CROSS) sample->actions |= ACTION_CONFIRM;
    /* Unassigned buttons leave the action bits clear. The switch reading
     * is still valid, just as on a turn with no button down. */
    return 1;
}
```

</details>

## `tests/check-controls.c`

### [`sceKernelGetSystemTimeLow`](../../tests/check-controls.c#L33)

The simulated clock gives the test exact control of the unlock threshold. Try 999,999 microseconds and then 1,000,000. Only the latter restores the picture.

<details>
<summary>Read the full function</summary>

```c
unsigned int sceKernelGetSystemTimeLow(void) {
    /* Reading time has no side effects, just like checking a watch. */
    return clock_us;
}
```

</details>

### [`sceCtrlReadBufferPositive`](../../tests/check-controls.c#L49)

The desktop test supplies this function under the name of the PSP's
controller call. Setting the result to zero or to a negative value lets us
test a missing reading without unplugging anything. Only a result of one
fills the caller's record.

<details>
<summary>Read the full function</summary>

```c
int sceCtrlReadBufferPositive(SceCtrlData *pad, int count) {
    /* Catch a change in the caller before writing beyond our one sample. */
    assert(count == 1);
    /* The other fields, such as stick coordinates, start at zero. */
    if (result == 1) *pad = (SceCtrlData){.Buttons = buttons};
    /* The caller can use the sample only when the result is positive. */
    return result;
}
```

</details>

### [`expect_input`](../../tests/check-controls.c#L69)

Think of each call as one moment in a recording of the buttons. A zero
in the first argument releases every button. A zero in the second means
the screen should receive no action. A held switch can still give us a
one in the third argument.

<details>
<summary>Read the full function</summary>

```c
static void expect_input(unsigned int down, unsigned int actions, int hold) {
    /* Use fresh storage. The input reader itself must remember the last
     * good reading, even when main has changed the active screen. */
    InputSample sample;
    buttons = down;
    assert(controls_read(&sample) == 1);
    assert(sample.actions == actions);
    assert(sample.hold == hold);
}
```

</details>

### [`main`](../../tests/check-controls.c#L88)

Read two neighboring calls together. The test switches to Files while
Cross is still down, then later switches to Now Playing while the shoulder
is still down. Either transition would undo itself or start a song if the
reader forgot the earlier press. This test checks the requests. The
[emulator test](../003-playback-tests.md#checkfolders) checks what the
screens actually do with them.

<details>
<summary>Read the full function</summary>

```c
int main(void) {
    /* An old habit of pressing START for a menu must never close Browse.
     * Release SELECT here so the next test can press it independently. */
    expect_input(PSP_CTRL_START, 0, 0);
    expect_input(PSP_CTRL_SELECT, ACTION_EXIT, 0);
    expect_input(0, 0, 0);

    /* Even before choosing a song, the shoulder opens Now Playing.
     * Cross pressed with it must never start the highlighted song. */
    expect_input(PSP_CTRL_LTRIGGER | PSP_CTRL_CROSS, ACTION_SHOW_PLAYER, 0);
    expect_input(PSP_CTRL_CROSS, 0, 0);

    /* Neither kind of failed read can release Cross. Use a recognizable
     * result so clearing the caller's record on failure is visible too. */
    InputSample untouched = {ACTION_BACK, 1};
    buttons = 0;
    result = 0;
    assert(!controls_read(&untouched));
    result = -1;
    assert(!controls_read(&untouched));
    assert(untouched.actions == ACTION_BACK && untouched.hold == 1);
    result = 1;
    expect_input(PSP_CTRL_CROSS | PSP_CTRL_DOWN, ACTION_DOWN, 0);
    expect_input(0, 0, 0);

    /* Files can move and confirm together. Stop overrides Next but keeps
     * the independent pause request. Opposite skips favor Previous. */
    expect_input(PSP_CTRL_DOWN | PSP_CTRL_CROSS, ACTION_DOWN | ACTION_CONFIRM, 0);
    expect_input(PSP_CTRL_SQUARE | PSP_CTRL_TRIANGLE | PSP_CTRL_RIGHT,
                 ACTION_PLAY_PAUSE | ACTION_STOP, 0);
    expect_input(PSP_CTRL_UP | PSP_CTRL_CIRCLE, ACTION_UP | ACTION_BACK, 0);
    expect_input(PSP_CTRL_LEFT | PSP_CTRL_RIGHT, ACTION_PREVIOUS, 0);

    /* Repeat with a song selected. The shoulder still wins.
     * Keeping it down through the transition must not bounce back. */
    app_state.queue.count = 1;
    expect_input(PSP_CTRL_RTRIGGER | PSP_CTRL_CROSS, ACTION_SHOW_PLAYER, 0);
    app_state.active_screen = AUDIO_PLAYER;
    expect_input(PSP_CTRL_RTRIGGER, 0, 0);
    /* Pocket presses must stay harmless on both sides of unlock. Even a
     * failed read cannot make SELECT look like a fresh request to exit. */
    expect_input(PSP_CTRL_HOLD | PSP_CTRL_CROSS | PSP_CTRL_SELECT, 0, 1);
    result = -1;
    assert(!controls_read(&untouched));
    result = 1;
    expect_input(PSP_CTRL_HOLD | PSP_CTRL_RIGHT, 0, 1);
    /* A momentary open contact cannot skip a track. Touching HOLD
     * again cancels the partial release even if SELECT comes next. */
    expect_input(PSP_CTRL_RIGHT, 0, 1);
    clock_us = 80000;
    expect_input(PSP_CTRL_HOLD, 0, 1);
    clock_us = 300000;
    expect_input(PSP_CTRL_SELECT, 0, 1);
    result = 0;
    assert(!controls_read(&untouched));
    result = 1;
    /* Check both sides of a release that straddles the clock wrap. */
    clock_us = 0u - 100000u;
    expect_input(PSP_CTRL_SELECT, 0, 1);
    clock_us = 150000; /* The old 250 ms delay must still be locked. */
    expect_input(PSP_CTRL_SELECT, 0, 1);
    clock_us = 899999;
    expect_input(PSP_CTRL_SELECT, 0, 1);
    clock_us++;
    expect_input(PSP_CTRL_SELECT, 0, 0);
    expect_input(PSP_CTRL_SELECT, 0, 0);
    expect_input(0, 0, 0);

    /* Start one second before the 32-bit counter wraps. Release early,
     * then check the last dim tick and first dark tick of a new lock. */
    unsigned int start = 0u - 1000000u;
    assert(controls_hold_phase(HOLD_OPEN, 1, 0) == HOLD_DIM);
    assert(controls_hold_phase(HOLD_DIM, 0, 9000000) == HOLD_OPEN);
    assert(controls_hold_phase(HOLD_OPEN, 1, start) == HOLD_DIM);
    assert(controls_hold_phase(HOLD_DIM, 1, 8999999) == HOLD_DIM);
    assert(controls_hold_phase(HOLD_DIM, 1, 9000000) == HOLD_DARK);
    assert(controls_hold_phase(HOLD_DARK, 1, start) == HOLD_DARK);
    assert(controls_hold_phase(HOLD_DARK, 0, start) == HOLD_OPEN);

    /* Now Playing picks only one request. Check each priority as well as
     * the buttons that do nothing here. SELECT wins on every screen. */
    expect_input(PSP_CTRL_CROSS, ACTION_PLAY_PAUSE, 0);
    expect_input(PSP_CTRL_TRIANGLE | PSP_CTRL_DOWN, 0, 0);
    expect_input(PSP_CTRL_SQUARE | PSP_CTRL_CROSS, ACTION_STOP, 0);
    expect_input(PSP_CTRL_LEFT | PSP_CTRL_RIGHT, ACTION_PREVIOUS, 0);
    expect_input(PSP_CTRL_CIRCLE | PSP_CTRL_SQUARE, ACTION_BACK, 0);
    expect_input(PSP_CTRL_RIGHT, ACTION_NEXT, 0);
    expect_input(PSP_CTRL_LTRIGGER, ACTION_BACK, 0);
    /* START must be harmless here too. SELECT still wins over Play. */
    expect_input(PSP_CTRL_START, 0, 0);
    expect_input(PSP_CTRL_SELECT | PSP_CTRL_CROSS, ACTION_EXIT, 0);
    /* Reaching this line means every requested action matched exactly. */
    puts("PASS screen controls, held buttons, failed reads, HOLD and simultaneous presses");
    return 0;
}
```

</details>
