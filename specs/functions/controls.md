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

A third field, `active`, tells main to start the five seconds again.
Hold Down in Browse. Only the first sample moves a row, but every sample
through release keeps Browse visible. The card presence bit stays on
between songs and never restarts the wait.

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

### [`controls_hold_phase`](../../src/input/controls.c#L40)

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

### [`controls_read`](../../src/input/controls.c#L66)

Try Right on the same song in both tabs. Browse gets
`ACTION_OPEN_FOLDER` so the [row handler](../002-folder-playback.md#file_browser_screen_update)
can decline it without touching playback. Now Playing gets `ACTION_NEXT`.
Holding Right through a tab change cannot send both actions.

HOLD blocks even SELECT. The first good open reading restores the
picture and tells us which keys are already down. For example, Cross
held through unlock cannot start a song until you release and press it
again. Press Cross on the next reading instead and it works immediately.

With HOLD released, START on a song opens its actions. Choose Add to
playlist to see destinations. Saved mixes also offer Shuffle and Delete.
Now Playing and its shortcut offer Shuffle and Repeat for the active queue.
Settings and an empty Now Playing ignore START. Press SELECT with Cross and
the reader returns Exit immediately. This prevents starting a song while
closing the player. PSPLink receives control only after the app exits.

Try holding Cross across two turns. On the first turn the old Cross bit is
zero, so Confirm opens an album. On the second turn the old bit is one, and
the same button cannot start the first song inside. A failed read between those
turns leaves the last good bits intact.

Press R and Cross together in Browse. R opens Settings and the highlighted
track stays silent. Hold R and the tab stays put. Release it and press
again to wrap to Now Playing. Both shoulders pressed together cancel.

Now try two different buttons together. Down and Cross in Files produce
4 + 8 = 12. The [browser](../002-folder-playback.md#file_browser_screen_update)
can test the two bits independently. On Now Playing only one request wins.
Square with Cross sends Stop, so the [player](../003-now-playing.md#now_playing_update)
cannot restart the song in that turn.

<details>
<summary>Read the full function</summary>

```c
int controls_read(InputSample *sample, int menu) {
    /* Static storage starts at zero and survives a screen change. The
     * temporary pad belongs to this call and receives one PSP reading. */
    static unsigned int previous;
    SceCtrlData pad;
    /* No sample or an error cannot prove the latch opened. Keep the last
     * good buttons and leave the caller's record untouched until retry. */
    if (sceCtrlReadBufferPositive(&pad, 1) <= 0) return 0;

    /* Read the old switch bit before replacing it. On the first unlocked
     * turn, report the real open position but ignore any pocket press. */
    int was_locked = (previous & PSP_CTRL_HOLD) != 0;
    /* ~ flips each old bit. The & keeps a button only if it is down now
     * and was up last time. Remember releases too, even on a quiet turn. */
    unsigned int pressed = pad.Buttons & ~previous;
    /* The system can hide a held key until unlock. Remember that first
     * unlocked sample as well, so a pocket press cannot exit or skip. */
    /* Include the release sample so the idle wait starts when the
     * listener lifts a finger. Keep the digital controls in the low
     * 16 bits and the listed system keys when firmware reports them.
     * A Memory Stick or WLAN status bit can stay on all day and must
     * never keep Browse open. HOLD also restarts the wait on unlock. */
    const unsigned int keys = 0xffffu | PSP_CTRL_HOLD | PSP_CTRL_HOME |
        PSP_CTRL_NOTE | PSP_CTRL_SCREEN | PSP_CTRL_VOLUP | PSP_CTRL_VOLDOWN;
    sample->active = ((pad.Buttons | previous) & keys) != 0;
    previous = pad.Buttons;
    sample->hold = (pad.Buttons & PSP_CTRL_HOLD) != 0;
    sample->actions = 0;
    /* Still report the switch, but block every app command on all tabs.
     * Sound keys stay under system control and may be locked too. */
    if (sample->hold || was_locked) return 1;
    /* Most turns have no new press. Main can still update the indicators. */
    if (!pressed) return 1;

    /* SELECT takes priority even if Cross arrived in the same reading.
     * Main lets the native keyboard use SELECT while entering text. */
    if (pressed & PSP_CTRL_SELECT) {
        sample->actions = ACTION_EXIT;
        return 1;
    }

    /* The queue and both lists have context actions. Consume the reading
     * before the shoulders or Cross can change the highlighted item. */
    if (app_state.active_screen != SETTINGS &&
        (pressed & PSP_CTRL_START)) {
        sample->actions = ACTION_CONTEXT;
        return 1;
    }

    /* A shoulder press changes tabs before any screen sees Cross.
     * Test only fresh presses so holding R cannot race past Playlist. */
    unsigned int shoulders = pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER);
    if (shoulders) {
        /* Two directions together cancel. Consume the whole reading
         * either way so a hidden Browse row can never start a song. */
        if (shoulders == PSP_CTRL_LTRIGGER) sample->actions = ACTION_TAB_LEFT;
        /* Only R by itself advances. Both bits leave actions at zero. */
        else if (shoulders == PSP_CTRL_RTRIGGER) sample->actions = ACTION_TAB_RIGHT;
        return 1;
    }
    /* Settings uses arrows and face buttons without changing the song.
     * Back wins over Confirm so opposite directions cannot apply a
     * pending choice. Limit each reading to a single menu action. */
    if (app_state.active_screen == SETTINGS) {
        /* Left and Circle cancel the current preview. */
        if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_LEFT)) sample->actions = ACTION_BACK;
        /* Right and Cross both choose the highlighted row. */
        else if (pressed & (PSP_CTRL_CROSS | PSP_CTRL_RIGHT)) sample->actions = ACTION_CONFIRM;
        /* Prefer the previous row if both vertical directions arrive. */
        else if (pressed & PSP_CTRL_UP) sample->actions = ACTION_UP;
        /* Down advances only when no other command won. */
        else if (pressed & PSP_CTRL_DOWN) sample->actions = ACTION_DOWN;
        /* Even unused buttons must never reach the playback bindings. */
        return 1;
    }

    /* On Now Playing, one command wins. Leaving takes priority over
     * Stop, then Play/Pause, then Previous and finally Next. */
    /* A modal over the player needs the same Up, Down, Cross and Back
     * actions as Playlist. Let it use the list bindings below. Otherwise
     * pressing Cross on Shuffle would pause the song instead. */
    if (app_state.active_screen == AUDIO_PLAYER && !menu) {
        /* Circle is a shortcut to the existing browser. */
        if (pressed & PSP_CTRL_CIRCLE) sample->actions = ACTION_BACK;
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

    /* In Browse and Playlist a playback command can accompany navigation.
     * |= adds a request without erasing earlier ones from this reading. */
    if (pressed & PSP_CTRL_SQUARE) sample->actions |= ACTION_PLAY_PAUSE;
    /* Triangle stops playback. Do not also enter a folder if the thumb
     * brushes Right during that press. */
    if (pressed & PSP_CTRL_TRIANGLE) sample->actions |= ACTION_STOP;

    /* Left and Circle both return to the parent. Back wins over Right
     * so opposite directions cannot immediately reopen the folder. */
    if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_LEFT)) sample->actions |= ACTION_BACK;
    /* Right grants permission to open a folder only. A song still needs
     * an explicit Cross press, even if it is already playing. */
    else if ((pressed & PSP_CTRL_RIGHT) && !(pressed & PSP_CTRL_TRIANGLE))
        sample->actions |= ACTION_OPEN_FOLDER;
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
    assert(controls_read(&sample, 0) == 1);
    assert(sample.actions == actions);
    assert(sample.hold == hold);
    /* Even the second reading of a held key must keep the list open. */
    if (down) assert(sample.active);
}
```

</details>

### [`main`](../../tests/check-controls.c#L76)

Holding Right while opening a folder should yield Open Folder once, then no action.
Read two neighboring calls together. Unlock with Right held and then
press Cross. Only the new press should pause the song. The test changes to Playlist with R still down and tries buttons
in Playlist and Settings. Later it checks that keeping a shoulder down across
a change to Now Playing cannot trigger a second move. Either transition would undo itself or start a song if the
reader forgot the earlier press. This test checks the requests. The
[emulator test](../003-playback-tests.md#checkfolders) checks what the
screens actually do with them.

<details>
<summary>Read the full function</summary>

```c
int main(void) {
    /* Start where the user starts. A shoulder takes precedence over Cross,
     * and a held shoulder cannot pass through two tabs in one press. */
    assert(app_state.active_screen == AUDIO_PLAYER);
    expect_input(PSP_CTRL_RTRIGGER | PSP_CTRL_CROSS, ACTION_TAB_RIGHT, 0);
    app_state.active_screen = PLAYLIST;
    expect_input(PSP_CTRL_RTRIGGER, 0, 0);
    /* Playlist moves to the next album before opening it, just like Browse. */
    expect_input(PSP_CTRL_CROSS | PSP_CTRL_DOWN, ACTION_DOWN | ACTION_CONFIRM, 0);
    expect_input(PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER, 0, 0);
    /* Settings uses the same directions to move a separate menu.
     * Right wins over unused keys, and Back wins over Confirm. */
    app_state.active_screen = SETTINGS;
    expect_input(PSP_CTRL_TRIANGLE | PSP_CTRL_SQUARE | PSP_CTRL_RIGHT, ACTION_CONFIRM, 0);
    expect_input(PSP_CTRL_LEFT | PSP_CTRL_CROSS, ACTION_BACK, 0);
    expect_input(PSP_CTRL_CIRCLE, ACTION_BACK, 0);
    expect_input(PSP_CTRL_UP, ACTION_UP, 0);
    expect_input(PSP_CTRL_DOWN, ACTION_DOWN, 0);
    expect_input(PSP_CTRL_CROSS, ACTION_CONFIRM, 0);
    expect_input(PSP_CTRL_SELECT, ACTION_EXIT, 0);
    expect_input(PSP_CTRL_LTRIGGER, ACTION_TAB_LEFT, 0);
    app_state.active_screen = FILE_BROWSER;
    /* START asks Browse for song options. It must never close the player.
     * Release SELECT here so the next test can press it independently. */
    expect_input(PSP_CTRL_START, ACTION_CONTEXT, 0);
    /* A modal over Now Playing owns these keys. Cross must not
     * toggle pause while choosing Shuffle or Loop. */
    InputSample menu;
    buttons = PSP_CTRL_DOWN;
    assert(controls_read(&menu, 1) && menu.actions == ACTION_DOWN);
    buttons = PSP_CTRL_CROSS;
    assert(controls_read(&menu, 1) && menu.actions == ACTION_CONFIRM);
    expect_input(PSP_CTRL_SELECT, ACTION_EXIT, 0);
    expect_input(0, 0, 0);

    /* Even before choosing a song, L moves to Playlist.
     * Cross pressed with it must never start the highlighted song. */
    expect_input(PSP_CTRL_LTRIGGER | PSP_CTRL_CROSS, ACTION_TAB_LEFT, 0);
    expect_input(PSP_CTRL_CROSS, 0, 0);

    /* Neither kind of failed read can release Cross. Use a recognizable
     * result so clearing the caller's record on failure is visible too. */
    InputSample untouched = {ACTION_BACK, 1, 1};
    buttons = 0;
    result = 0;
    assert(!controls_read(&untouched, 0));
    result = -1;
    assert(!controls_read(&untouched, 0));
    assert(untouched.actions == ACTION_BACK && untouched.hold == 1 && untouched.active);
    result = 1;
    expect_input(PSP_CTRL_CROSS | PSP_CTRL_DOWN, ACTION_DOWN, 0);
    expect_input(0, 0, 0);

    /* The file list accepts movement and confirmation together. A simultaneous
     * Stop blocks Right, and Left wins over Right just like Circle. */
    expect_input(PSP_CTRL_DOWN | PSP_CTRL_CROSS, ACTION_DOWN | ACTION_CONFIRM, 0);
    expect_input(PSP_CTRL_SQUARE | PSP_CTRL_TRIANGLE | PSP_CTRL_RIGHT,
                 ACTION_PLAY_PAUSE | ACTION_STOP, 0);
    expect_input(PSP_CTRL_UP | PSP_CTRL_CIRCLE, ACTION_UP | ACTION_BACK, 0);
    expect_input(PSP_CTRL_LEFT | PSP_CTRL_RIGHT, ACTION_BACK, 0);
    /* A held Right must not descend into another directory when rows arrive. */
    expect_input(PSP_CTRL_RIGHT, 0, 0);
    expect_input(0, 0, 0);
    expect_input(PSP_CTRL_RIGHT, ACTION_OPEN_FOLDER, 0);
    expect_input(PSP_CTRL_LEFT, ACTION_BACK, 0);
    expect_input(0, 0, 0);

    /* START plus Cross must open options without opening a song.
     * A held START cannot close the menu until it has been released. */
    app_state.active_screen = PLAYLIST;
    expect_input(0, 0, 0);
    expect_input(PSP_CTRL_START | PSP_CTRL_CROSS, ACTION_CONTEXT, 0);
    expect_input(PSP_CTRL_START, 0, 0);
    expect_input(0, 0, 0);
    app_state.active_screen = FILE_BROWSER;

    /* Repeat with a song selected. The shoulder still wins.
     * Keeping it down through the transition must not bounce back. */
    app_state.queue.count = 1;
    expect_input(PSP_CTRL_RTRIGGER | PSP_CTRL_CROSS, ACTION_TAB_RIGHT, 0);
    app_state.active_screen = AUDIO_PLAYER;
    expect_input(PSP_CTRL_RTRIGGER, 0, 0);
    /* Pocket presses must stay harmless on both sides of unlock. Even a
     * failed read cannot make SELECT look like a fresh request to exit. */
    expect_input(PSP_CTRL_HOLD | PSP_CTRL_CROSS | PSP_CTRL_SELECT, 0, 1);
    result = -1;
    assert(!controls_read(&untouched, 0));
    result = 1;
    expect_input(PSP_CTRL_HOLD | PSP_CTRL_RIGHT, 0, 1);
    /* Unlock immediately. Right was already down, so there is no skip.
     * A different key pressed on the next reading must work right away. */
    expect_input(PSP_CTRL_RIGHT, 0, 0);
    expect_input(PSP_CTRL_CROSS, ACTION_PLAY_PAUSE, 0);
    expect_input(0, 0, 0);
    /* A missed reading cannot turn SELECT into an exit on unlock.
     * Releasing and pressing it again must work without a timer. */
    expect_input(PSP_CTRL_HOLD, 0, 1);
    result = 0;
    assert(!controls_read(&untouched, 0));
    result = 1;
    expect_input(PSP_CTRL_SELECT, 0, 0);
    expect_input(PSP_CTRL_SELECT, 0, 0);
    expect_input(0, 0, 0);
    expect_input(PSP_CTRL_SELECT, ACTION_EXIT, 0);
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
    expect_input(PSP_CTRL_LTRIGGER, ACTION_TAB_LEFT, 0);
    /* START requests queue options here. SELECT still wins over Play. */
    expect_input(PSP_CTRL_START, ACTION_CONTEXT, 0);
    expect_input(PSP_CTRL_SELECT | PSP_CTRL_CROSS, ACTION_EXIT, 0);
    /* Releasing SELECT resets the timer once. The Memory Stick
     * presence bit stays on, so it must not count as another press. */
    InputSample quiet;
    buttons = PSP_CTRL_MS;
    assert(controls_read(&quiet, 0) && quiet.active);
    assert(controls_read(&quiet, 0) && !quiet.active);

    /* A saved song, a pending open and a pause all have a title but no
     * active playback. Leave each state alone for a minute on each list. */
    const PlaybackState silent[] = {PLAYBACK_IDLE, PLAYBACK_LOADING, PLAYBACK_PAUSED,
                                    PLAYBACK_FINISHED, PLAYBACK_ERROR};
    /* Each pass tests another reason for silence, ending after Error. */
    for (size_t i = 0; i < sizeof(silent) / sizeof(silent[0]); ++i) {
        app_state.playback = silent[i];
        app_state.active_screen = FILE_BROWSER;
        assert(!app_state_idle(1, 0));
        assert(!app_state_idle(0, 60000000u) && app_state.active_screen == FILE_BROWSER);
        app_state.active_screen = PLAYLIST;
        assert(!app_state_idle(0, 120000000u) && app_state.active_screen == PLAYLIST);
    }
    /* Resume gets a full five seconds. Pause during the darkening half
     * must erase the shade and leave the same list visible. */
    app_state.playback = PLAYBACK_PLAYING;
    assert(!app_state_idle(0, 124999999u));
    assert(app_state_idle(0, 125075000u) && app_state.fade_alpha == 127);
    app_state.playback = PLAYBACK_PAUSED;
    assert(app_state_idle(0, 125150000u) && !app_state.fade_alpha);
    assert(app_state.active_screen == PLAYLIST);
    app_state.playback = PLAYBACK_PLAYING;
    /* Begin a second before clock wrap. Just before five seconds,
     * no frame is due. Halfway into darkening, Down cancels it. */
    app_state.active_screen = FILE_BROWSER;
    assert(!app_state_idle(1, start));
    assert(!app_state_idle(0, 3999999u));
    assert(!app_state_idle(0, 4000000u));
    assert(app_state_idle(0, 4075000u) && app_state.fade_alpha == 127);
    assert(app_state_idle(1, 4080000u) && !app_state.fade_alpha);
    assert(app_state.active_screen == FILE_BROWSER);

    /* The next five quiet seconds start over. Change screens under
     * full black, reveal the player and stop requesting new frames. */
    assert(!app_state_idle(0, 9079999u));
    assert(app_state_idle(0, 9230000u) && app_state.fade_alpha == 255);
    assert(app_state.active_screen == AUDIO_PLAYER);
    assert(app_state_idle(0, 9305000u) && app_state.fade_alpha == 127);
    assert(app_state_idle(0, 9380000u) && !app_state.fade_alpha);
    assert(!app_state_idle(0, 16000000u));

    /* Settings can wait forever. Playlist also stays open while an
     * interaction owns input, then a late frame still ends on the player. */
    app_state.active_screen = SETTINGS;
    assert(!app_state_idle(0, 30000000u) && app_state.active_screen == SETTINGS);
    app_state.active_screen = PLAYLIST;
    assert(!app_state_idle(1, 40000000u));
    assert(!app_state_idle(0, 44999999u) && app_state.active_screen == PLAYLIST);
    assert(app_state_idle(0, 46000000u) && !app_state.fade_alpha);
    assert(app_state.active_screen == AUDIO_PLAYER);
    /* Off keeps the same screen even after a minute. A new 15-second
     * choice changes only the wait. The fade still lasts 300 ms. */
    app_state.active_screen = FILE_BROWSER;
    app_state.return_seconds = 0;
    assert(!app_state_idle(0, 106000000u) && app_state.active_screen == FILE_BROWSER);
    app_state.return_seconds = 15;
    assert(!app_state_idle(1, 107000000u));
    assert(!app_state_idle(0, 121999999u));
    assert(app_state_idle(0, 122150000u) && app_state.fade_alpha == 255);
    assert(app_state.active_screen == AUDIO_PLAYER);
    /* Reaching this line means every requested action matched exactly. */
    puts("PASS screen controls, held buttons, failed reads, HOLD, idle fade and simultaneous presses");
    return 0;
}
```

</details>
