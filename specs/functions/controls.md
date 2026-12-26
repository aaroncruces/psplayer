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

### [`controls_read`](../../src/input/controls.c#L28)

Press START alone and you get no action. Press SELECT with Cross and
the reader returns Exit immediately. This prevents starting a song while
closing the player. PSPLink receives control only after the app exits.

Try holding Cross across two turns. On the first turn the old Cross bit is
zero, so Confirm opens an album. On the second turn the old bit is one, and
the same button cannot start the first song inside. A failed read between those
turns leaves the last good bits intact.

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
    SceCtrlData pad;
    /* Zero means no sample and a negative value means an error. Preserve
     * previous in both cases or a held button could look newly pressed. */
    if (sceCtrlReadBufferPositive(&pad, 1) <= 0) return 0;

    /* ~ flips each old bit. The & keeps a button only if it is down now
     * and was up last time. Remember releases too, even on a quiet turn. */
    unsigned int pressed = pad.Buttons & ~previous;
    previous = pad.Buttons;
    sample->hold = (pad.Buttons & PSP_CTRL_HOLD) != 0;
    sample->actions = 0;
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

    /* Browse can return to a song only after one was selected.
     * With an empty queue a simultaneous Cross must still work. */
    if ((pressed & shoulders) && app_state.queue.count) {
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

### [`sceCtrlReadBufferPositive`](../../tests/check-controls.c#L35)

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

### [`expect_input`](../../tests/check-controls.c#L55)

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

### [`main`](../../tests/check-controls.c#L74)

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

    /* With no song the shoulder has no destination. Cross still opens
     * an album. Keeping it down must not start the first song inside. */
    expect_input(PSP_CTRL_LTRIGGER | PSP_CTRL_CROSS, ACTION_CONFIRM, 0);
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

    /* Once a song exists the shoulder takes priority over Confirm.
     * Keeping it down through the transition must not bounce back. */
    app_state.queue.count = 1;
    expect_input(PSP_CTRL_RTRIGGER | PSP_CTRL_CROSS, ACTION_SHOW_PLAYER, 0);
    app_state.active_screen = AUDIO_PLAYER;
    expect_input(PSP_CTRL_RTRIGGER, 0, 0);
    expect_input(PSP_CTRL_HOLD, 0, 1);
    expect_input(PSP_CTRL_HOLD, 0, 1);
    expect_input(0, 0, 0);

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
