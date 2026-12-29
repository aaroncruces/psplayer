# How a press becomes an action

[Function index](README.md) · [Current bindings](../controls.md#current-player)

## Follow a swapped button

Set `confirm=CIRCLE` and `back=CROSS` under `[navigation]`. At launch
[controls_load](#controls_load) fills missing keys from the defaults,
then [checks the entire section](#validate_controls). Omitting the second
line would leave Circle assigned twice and bring back default navigation.
The 21 active assignments occupy 21 bytes. They stay unchanged until exit.

```mermaid
flowchart LR
    F[controls.ini] --> V[Check both sections once]
    V --> M[Button numbers in RAM]
    M --> K[Find the Circle bit for Confirm]
    M --> D[Find the Circle picture for Confirm]
    K --> A[Open the album once]
    D --> H[Show Circle beside Open]
```

Now hold Circle while the album opens. The next reading still contains its
bit but there is no new press. This is why changing screens keeps the first
song silent. A context menu opened over the player uses the same navigation
section as the album. [Prompts](framebuffer.md#framebuffer_button) follow
the same lookup even when the menu and player are visible together.

Start with Square in the original layout. The PSP reports exactly the same button on every
screen. [controls_read](#controls_read) checks which screen is open and
tells [main](../003-now-playing.md#update_current_screen) whether to stop
or toggle pause. Neither screen needs a table of PSP button numbers.

Each turn uses a small [InputSample](../../src/input/controls.h). Its
`actions` field holds requests for this turn. Its `hold` field answers
a different question, whether the switch has settled in the locked
position. The [status display](../003-device-status.md#now_playing_poll)
can draw a changed padlock without waiting for its next volume check.

A third field, `active`, tells main to start the five seconds again.
Hold Down in Browse. Only the first sample moves a row, but every sample
through release keeps Browse visible. The card presence bit stays on
between songs and never restarts the wait.

## Try the desktop test

Run from the project root with the [local SDK headers](../../scripts/sync-pspsdk-headers.sh)
available. The compiler uses the PSP's actual button definitions. The
test supplies the sequence of readings and a private store folder. It
simulates a held button across a menu change, a valid swap, a conflicting
default, a duplicate and a button the PSP reserves for the system.

```sh
mkdir -p tmp
cc -std=c11 -O2 -Wall -Wextra -Werror -Isrc -isystem .pspsdk/psp/sdk/include \
    src/input/controls.c src/state/app_state.c tests/check-controls.c -o tmp/check-controls
tmp/check-controls
```

## `src/input/controls.c`

### [`controls_hold_phase`](../../src/input/controls.c#L281)

Suppose HOLD is confirmed at second 20. At second 29 the picture is still dim. At 30 the display goes dark. The subtraction uses the system clock, so pausing a song has no effect on this deadline.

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

### [`controls_read`](../../src/input/controls.c#L310)

Try Right on the same song in both tabs. Browse gets
`ACTION_OPEN_FOLDER` so the [row handler](../002-folder-playback.md#file_browser_screen_update)
can decline it without touching playback. Now Playing gets `ACTION_NEXT`.
Holding Right through a tab change cannot send both actions.

HOLD blocks even SELECT on its first reading. The display changes only
after the readings agree for long enough. This is called debouncing.
Suppose the screen is dim and the latch reads open at 9.90 seconds.
If it reads locked again at 9.94, only 40 ms passed. The picture still
goes black at ten seconds. A genuine release needs 60 ms, and Cross
held through that release stays harmless until you let go and press again.

```mermaid
flowchart TD
    R[controls_read gets the switch bit] --> M{Matches the saved phase?}
    M -->|Yes| C[Cancel any pending change]
    M -->|No| T{Steady for 30 ms down or 60 ms open?}
    T -->|No| K[Keep the saved position]
    C --> K
    T -->|Yes| N[Report the new position]
    K --> P[Main calls controls_hold_phase when locked or releasing]
    N --> P
    P --> D[Save open, dim or black for the next reading]
```

The extra timing uses two small numbers on the main thread. No sleep
or file access occurs while checking the switch. The same clock works
while the song is paused and when the dark screen polls less frequently.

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
    /* Only the main thread reads the pad. While checking a change,
     * began holds the first contrary reading's time in microseconds.
     * A separate flag lets zero be a valid time when the clock wraps. */
    static unsigned int began;
    static int checking;
    SceCtrlData pad;
    /* A gap breaks the run of matching readings. Keep the last good
     * buttons and the confirmed phase, so a failed read cannot unlock. */
    if (sceCtrlReadBufferPositive(&pad, 1) <= 0) {
        checking = 0;
        return 0;
    }

    /* Dim and black both mean locked. With only two switch positions,
     * every reading different from the confirmed one proposes its opposite. */
    int locked = app_state.hold != HOLD_OPEN;
    int raw = (pad.Buttons & PSP_CTRL_HOLD) != 0;
    sample->hold = locked;
    /* An unchanged switch or a bounce back cancels any pending change.
     * Ordinary button presses take this path without reading the clock. */
    if (raw == locked) {
        checking = 0;
    } else {
        /* Read elapsed time without sleeping or delaying audio updates. */
        unsigned int now = sceKernelGetSystemTimeLow();
        unsigned int wait = raw ? HOLD_ENGAGE_US : HOLD_RELEASE_US;
        /* The first different reading only starts the observation. */
        if (!checking) {
            began = now;
            checking = 1;
        /* Unsigned subtraction also works across zero. Until the wait
         * expires, main keeps the previous picture and its deadline. */
        } else if (now - began >= wait) {
            sample->hold = raw;
            checking = 0;
        }
    }

    /* Suppress commands from the first hint of HOLD through the turn
     * that confirms release. Even a brief false lock can hide a held
     * key, so ignore the first raw open sample after it too. */
    int blocked = locked || raw || (previous & PSP_CTRL_HOLD);
    /* ~ flips each old bit. The & keeps a button only if it is down now
     * and was up last time. Remember releases too, even on a quiet turn. */
    unsigned int pressed = pad.Buttons & ~previous;
    /* Include the release sample so the idle wait starts when the
     * listener lifts a finger. Keep the digital controls in the low
     * 16 bits and the listed system keys when firmware reports them.
     * A Memory Stick or WLAN status bit can stay on all day and must
     * never keep Browse open. HOLD also restarts the wait on unlock. */
    const unsigned int keys = 0xffffu | PSP_CTRL_HOLD | PSP_CTRL_HOME |
        PSP_CTRL_NOTE | PSP_CTRL_SCREEN | PSP_CTRL_VOLUP | PSP_CTRL_VOLDOWN;
    sample->active = locked || ((pad.Buttons | previous) & keys) != 0;
    previous = pad.Buttons;
    sample->actions = 0;
    /* The caller can redraw the padlock without acting on a held key.
     * Main polls the separate sound service only after HOLD is confirmed. */
    if (blocked) return 1;
    /* Most turns have no new press. Main can still update the indicators. */
    if (!pressed) return 1;

    /* A modal always borrows navigation keys, even over Now Playing.
     * Choose the section after detecting edges. Holding Circle across a
     * change of meaning cannot produce a second physical press. */
    int player = app_state.active_screen == AUDIO_PLAYER && !menu;
    /* Exit takes precedence even if Confirm arrived at the same time.
     * Main still gives a keyboard or menu its own complete reading. */
    if (pressed & key_mask(player ? PLAYER_EXIT : NAV_EXIT)) {
        sample->actions = ACTION_EXIT;
        return 1;
    }

    /* Consume the context key before a simultaneous press changes rows. */
    if (app_state.active_screen != SETTINGS &&
        (pressed & key_mask(player ? PLAYER_CONTEXT : NAV_CONTEXT))) {
        sample->actions = ACTION_CONTEXT;
        return 1;
    }

    /* Compare only the two tab keys. They may no longer be the shoulders. */
    unsigned int left = key_mask(player ? PLAYER_TAB_LEFT : NAV_TAB_LEFT);
    unsigned int right = key_mask(player ? PLAYER_TAB_RIGHT : NAV_TAB_RIGHT);
    unsigned int tabs = pressed & (left | right);
    /* Consume both directions together without turning a page. */
    if (tabs) {
        /* A single direction wins over an unrelated simultaneous press. */
        if (tabs == left) sample->actions = ACTION_TAB_LEFT;
        /* Checking for equality excludes a second direction here too. */
        else if (tabs == right) sample->actions = ACTION_TAB_RIGHT;
        return 1;
    }
    /* Settings uses arrows and face buttons without changing the song.
     * Back wins over Confirm so opposite directions cannot apply a
     * pending choice. Limit each reading to a single menu action. */
    if (app_state.active_screen == SETTINGS) {
        /* Both Parent and Back cancel the current preview. */
        if (pressed & (key_mask(NAV_BACK) | key_mask(NAV_PARENT))) sample->actions = ACTION_BACK;
        /* Open Folder and Confirm both choose the highlighted row here. */
        else if (pressed & (key_mask(NAV_CONFIRM) | key_mask(NAV_OPEN_FOLDER))) sample->actions = ACTION_CONFIRM;
        /* Prefer the previous row if both vertical directions arrive. */
        else if (pressed & key_mask(NAV_UP)) sample->actions = ACTION_UP;
        /* Down advances only when no other command won. */
        else if (pressed & key_mask(NAV_DOWN)) sample->actions = ACTION_DOWN;
        /* Even unused buttons must never reach the playback bindings. */
        return 1;
    }

    /* On Now Playing, one command wins. Leaving takes priority over
     * Stop, then Play/Pause, then Previous and finally Next. */
    /* A modal over the player needs the same Up, Down, Cross and Back
     * actions as Playlist. Let it use the list bindings below. Otherwise
     * pressing Cross on Shuffle would pause the song instead. */
    if (player) {
        /* Back is a shortcut to the existing browser. */
        if (pressed & key_mask(PLAYER_BACK)) sample->actions = ACTION_BACK;
        /* Stopping must win over replay when both face buttons go down. */
        else if (pressed & key_mask(PLAYER_STOP)) sample->actions = ACTION_STOP;
        /* The screen knows whether Play means start, pause or resume. */
        else if (pressed & key_mask(PLAYER_PLAY_PAUSE)) sample->actions = ACTION_PLAY_PAUSE;
        /* Opposite directions together choose the preceding song. */
        else if (pressed & key_mask(PLAYER_PREVIOUS)) sample->actions = ACTION_PREVIOUS;
        /* Only a remaining Right press can advance the queue. */
        else if (pressed & key_mask(PLAYER_NEXT)) sample->actions = ACTION_NEXT;
        /* Even an unassigned button ends here. Never apply the browser
         * meaning of Square or Cross to this same press. */
        return 1;
    }

    /* In Browse and Playlist a playback command can accompany navigation.
     * |= adds a request without erasing earlier ones from this reading. */
    if (pressed & key_mask(NAV_PLAY_PAUSE)) sample->actions |= ACTION_PLAY_PAUSE;
    /* Stop blocks a folder change too. For example, when the thumb
     * brushes Right while pressing Triangle, the folder stays put. */
    if (pressed & key_mask(NAV_STOP)) sample->actions |= ACTION_STOP;

    /* Parent and Back both return one level. Back wins over Open Folder
     * so opposite directions cannot immediately reopen the folder. */
    if (pressed & (key_mask(NAV_BACK) | key_mask(NAV_PARENT))) sample->actions |= ACTION_BACK;
    /* Open Folder grants permission to descend only. A song still needs
     * an explicit Confirm press, even if it is already playing. */
    else if ((pressed & key_mask(NAV_OPEN_FOLDER)) && !(pressed & key_mask(NAV_STOP)))
        sample->actions |= ACTION_OPEN_FOLDER;
    /* Keep both directions so Browse can apply the bounds of its list. */
    if (pressed & key_mask(NAV_UP)) sample->actions |= ACTION_UP;
    /* Down may move the highlight before a simultaneous Confirm. */
    if (pressed & key_mask(NAV_DOWN)) sample->actions |= ACTION_DOWN;
    /* Confirm chooses the row under the highlight. */
    if (pressed & key_mask(NAV_CONFIRM)) sample->actions |= ACTION_CONFIRM;
    /* Unassigned buttons leave the action bits clear. The switch reading
     * is still valid, just as on a turn with no button down. */
    return 1;
}
```

</details>

## `tests/check-controls.c`

### [`sceCtrlReadBufferPositive`](../../tests/check-controls.c#L57)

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

### [`expect_input`](../../tests/check-controls.c#L77)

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
    /* Keep the idle timer reset through release, even if the PSP
     * reports no buttons for several turns while confirming unlock. */
    if (down || app_state.hold != HOLD_OPEN) assert(sample.active);
    /* Main stores the new phase before asking for the next reading.
     * Keeping it here lets the next test step see a dim or black screen. */
    app_state.hold = controls_hold_phase(app_state.hold, sample.hold, clock_us);
}
```

</details>

### [`main`](../../tests/check-controls.c#L102)

Holding Right while opening a folder should yield Open Folder once, then no action.
Read two neighboring calls together. Unlock with SELECT held and then
press Cross while still holding SELECT. The new press should pause the
song and the old press should never exit. The test changes to Playlist with R still down and tries buttons
in Playlist and Settings. Later it checks that keeping a shoulder down across
a change to Now Playing cannot trigger a second move. Either transition would undo itself or start a song if the
reader forgot the earlier press. This test checks the requests. The
[emulator test](../003-playback-tests.md#checkfolders) checks what the
screens actually do with them.

<details>
<summary>Read the full function</summary>

```c
int main(void) {
    /* Create the first editable copy away from any real settings. The
     * operating system replaces XXXXXX with a unique directory suffix. */
    char dir[] = "/tmp/yapmp-keys-XXXXXX";
    assert(mkdtemp(dir) && chdir(dir) == 0);
    controls_load();
    assert(access("store/controls.ini", R_OK) == 0);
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
    /* A momentary lock blocks SELECT immediately but never dims.
     * A second press hidden by the switch cannot skip on release. */
    expect_input(PSP_CTRL_HOLD | PSP_CTRL_SELECT, 0, 0);
    clock_us = 29999;
    expect_input(PSP_CTRL_HOLD, 0, 0);
    expect_input(PSP_CTRL_RIGHT, 0, 0);
    assert(app_state.hold == HOLD_OPEN);
    expect_input(0, 0, 0);

    /* A real lock begins at 100 ms and dims at 130 ms. Interrupt
     * release just before its deadline, then check that the original
     * countdown still turns the picture black at 10.130 seconds. */
    clock_us = 100000;
    expect_input(PSP_CTRL_HOLD | PSP_CTRL_SELECT, 0, 0);
    clock_us += 30000;
    expect_input(PSP_CTRL_HOLD, 0, 1);
    assert(app_state.hold == HOLD_DIM);
    clock_us = 10000000;
    expect_input(0, 0, 1);
    clock_us += 59999;
    expect_input(PSP_CTRL_RIGHT, 0, 1);
    expect_input(PSP_CTRL_HOLD, 0, 1);
    clock_us = 10129999;
    expect_input(PSP_CTRL_HOLD, 0, 1);
    assert(app_state.hold == HOLD_DIM);
    clock_us++;
    expect_input(PSP_CTRL_HOLD, 0, 1);
    assert(app_state.hold == HOLD_DARK);

    /* A failed read breaks the streak of open samples. The next good
     * one must begin another 60 ms wait, even while SELECT is held. */
    expect_input(0, 0, 1);
    result = -1;
    assert(!controls_read(&untouched, 0));
    result = 1;
    clock_us += 60000;
    expect_input(PSP_CTRL_SELECT, 0, 1);
    assert(app_state.hold == HOLD_DARK);
    expect_input(PSP_CTRL_HOLD, 0, 1);

    /* Start 30 ms before wrap. At 29,999 after wrap only 59,999 us
     * have passed. Keep SELECT down through wake, then use a fresh
     * Cross immediately. Only a later new SELECT should request exit. */
    clock_us = 0u - 30000u;
    expect_input(0, 0, 1);
    clock_us = 29999;
    expect_input(PSP_CTRL_SELECT, 0, 1);
    assert(app_state.hold == HOLD_DARK);
    clock_us++;
    expect_input(PSP_CTRL_SELECT, 0, 0);
    assert(app_state.hold == HOLD_OPEN);
    expect_input(PSP_CTRL_SELECT | PSP_CTRL_CROSS, ACTION_PLAY_PAUSE, 0);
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
    /* The player should pause on Square,
     * but a menu covering that player should confirm with Circle. */
    FILE *mapping = fopen("store/controls.ini", "w");
    assert(mapping);
    fputs("[navigation]\r\nconfirm = circle ; accept\r\nback=CROSS\r\n"
          "[now_playing]\nplay_pause=SQUARE\nstop=CROSS", mapping);
    assert(fclose(mapping) == 0);
    controls_load();
    app_state.active_screen = AUDIO_PLAYER;
    expect_input(0, 0, 0);
    expect_input(PSP_CTRL_SQUARE, ACTION_PLAY_PAUSE, 0);
    expect_input(PSP_CTRL_CROSS, ACTION_STOP, 0);
    buttons = PSP_CTRL_CIRCLE;
    assert(controls_read(&menu, 1) && menu.actions == ACTION_CONFIRM);
    assert(controls_button(NAV_CONFIRM) == BUTTON_CIRCLE);
    assert(controls_button(PLAYER_PLAY_PAUSE) == BUTTON_SQUARE);
    /* Crossing the menu boundary while holding Circle must not go Back. */
    expect_input(PSP_CTRL_CIRCLE, 0, 0);
    /* Conflict with an omitted default, bad name, duplicate role and
     * extra value all invalidate navigation while preserving playback. */
    const char *bad[] = {"confirm=CIRCLE", "stop=HOLD", "up=UP\nup=DOWN", "back=CROSS CIRCLE"};
    /* Each launch supplies one bad setting beside a valid swap. */
    for (unsigned int i = 0; i < sizeof(bad) / sizeof(*bad); ++i) {
        mapping = fopen("store/controls.ini", "w");
        assert(mapping);
        fprintf(mapping, "[navigation]\nup=DOWN\ndown=UP\n%s\n"
                         "[now_playing]\nplay_pause=TRIANGLE\n", bad[i]);
        assert(fclose(mapping) == 0);
        controls_load();
        assert(controls_button(NAV_UP) == BUTTON_UP);
        assert(controls_button(PLAYER_PLAY_PAUSE) == BUTTON_TRIANGLE);
    }
    /* Remove only the files created under this test's private name. */
    assert(unlink("store/controls.ini") == 0 && rmdir("store") == 0);
    assert(chdir("/") == 0 && rmdir(dir) == 0);
    /* Reaching this line means every requested action matched exactly. */
    puts("PASS mappings, section fallback, screen controls, held buttons, failed reads, HOLD, idle fade and simultaneous presses");
    return 0;
}
```

</details>

### [`write_controls`](../../src/input/controls.c#L112)

On the first launch the same table supplies the file and the working buttons. Try a read-only installation. Opening the new file fails, but the player already knows all 21 assignments.

<details>
<summary>Read the full function</summary>

```c
static void write_controls(void) {
    mkdir("store", 0777); /* A directory created for other preferences is fine. */
    FILE *file = fopen(CONTROLS_PATH, "a");
    /* The controls already work even when the card cannot store a copy. */
    if (!file) return;
    fprintf(file, "; Swap both assignments in a section, then restart YAPMP.\n;"
                  " CROSS CIRCLE SQUARE TRIANGLE UP DOWN LEFT RIGHT L R START SELECT\n");
    /* Each role contributes one line. Write a header at each group boundary. */
    for (int i = 0; i < CONTROL_ROLE_COUNT; ++i) {
        /* List controls apply to the menu even when it covers Now Playing. */
        if (i == NAV_CONFIRM) fputs("\n[navigation]\n", file);
        /* Repeated names such as stop now belong to the second section. */
        if (i == PLAYER_PLAY_PAUSE) fputs("\n[now_playing]\n", file);
        fprintf(file, "%s=%s\n", roles[i].name, buttons[roles[i].standard].name);
    }
    fclose(file); /* Only the next launch needs this copy. */
}
```

</details>

### [`validate_controls`](../../src/input/controls.c#L140)

Change just confirm to Circle. Back still owns Circle, so the second visit to the same bit resets navigation. Change back to Cross too and now each key has its own bit. The player section is checked separately.

<details>
<summary>Read the full function</summary>

```c
static void validate_controls(int first, int end, int invalid) {
    unsigned int taken = 0; /* One bit for each button already claimed here. */
    /* Stop on the first conflict or when the last assignment has passed. */
    for (int i = first; !invalid && i < end; ++i) {
        unsigned int bit = buttons[assigned[i]].bit;
        invalid = (taken & bit) != 0;
        taken |= bit;
    }
    /* Undo every edit in just this section. Keep the user's file intact. */
    if (invalid) {
        /* Restore every role through the last one, including unedited keys. */
        for (int i = first; i < end; ++i) assigned[i] = roles[i].standard;
    }
}
```

</details>

### [`controls_load`](../../src/input/controls.c#L163)

Read “back = CROSS” from left to right. Remember where the name ends, step past spaces to find the equals sign, then end the name with a zero. Only the small button number survives reuse of the line buffer.

<details>
<summary>Read the full function</summary>

```c
void controls_load(void) {
    /* Supply every missing setting before attempting any file access. */
    for (int i = 0; i < CONTROL_ROLE_COUNT; ++i) assigned[i] = roles[i].standard;
    FILE *file = fopen(CONTROLS_PATH, "r");
    /* A read error on an existing card must never replace personal edits. */
    if (!file) {
        /* Only a missing file needs the initial copy. */
        if (errno == ENOENT) write_controls();
        return;
    }
    char line[128]; /* A normal assignment fits in 24 bytes. Allow extra spaces. */
    int section = -1; /* Ignore other sections and text before the first header. */
    int invalid[2] = {0}; /* Navigation and playback can fail independently. */
    unsigned int seen = 0; /* One bit for each of the 21 roles across both groups. */
    /* Read through the last line. Copy button numbers before reusing line. */
    while (fgets(line, sizeof(line), file)) {
        /* Discard a long line as a unit. A fragment must never become a key. */
        if (!strchr(line, '\n') && !feof(file)) {
            /* Reject only the group that contained the cut line. */
            if (section >= 0) invalid[section] = 1;
            /* Consume the rest until its newline or the end of the file. */
            while (fgets(line, sizeof(line), file) && !strchr(line, '\n')) {}
            continue;
        }
        /* A comment can follow a button. Strip it and the line ending first. */
        line[strcspn(line, ";#\r\n")] = 0;
        char *key = line + strspn(line, " \t");
        /* Empty lines and comments do not affect the current section. */
        if (!*key) continue;
        /* A header changes which set of action names we search. */
        if (*key == '[') {
            key[strcspn(key, " \t")] = 0;
            section = !strcasecmp(key, "[navigation]") ? 0 :
                      !strcasecmp(key, "[now_playing]") ? 1 : -1;
            continue;
        }
        /* Leave an unknown future section alone until another header. */
        if (section < 0) continue;
        /* Separate the two words in place. For "back = CROSS" skip the
         * spaces after back to check for '=' before terminating the key.
         * Reject a missing separator or extra words like "CROSS CIRCLE". */
        char *end_name = key + strcspn(key, " \t=");
        char *equals = end_name + strspn(end_name, " \t");
        /* Anything but '=' here is a broken assignment. */
        if (*equals != '=') {
            invalid[section] = 1;
            continue;
        }
        *end_name = 0;
        char *value = equals + 1;
        value += strspn(value, " \t");
        char *end_value = value + strcspn(value, " \t");
        /* Trailing whitespace is harmless, another button is ambiguous. */
        if (end_value[strspn(end_value, " \t")]) {
            invalid[section] = 1;
            continue;
        }
        *end_value = 0;
        int role = section ? PLAYER_PLAY_PAUSE : NAV_CONFIRM;
        int end = section ? CONTROL_ROLE_COUNT : PLAYER_PLAY_PAUSE;
        /* Stop at the named action or the first slot in the next group. */
        while (role < end && strcasecmp(key, roles[role].name)) ++role;
        int button = 0;
        /* A name absent from the twelve game buttons cannot claim HOLD or POWER. */
        while (button < CONTROL_BUTTON_COUNT && strcasecmp(value, buttons[button].name)) ++button;
        /* Only known, unique rows enter the live table. Short circuiting
         * keeps the shift within the 21 meaningful positions. */
        if (role == end || button == CONTROL_BUTTON_COUNT || (seen & (1u << role))) {
            invalid[section] = 1;
            continue;
        }
        seen |= 1u << role;
        assigned[role] = button;
    }
    /* A device error can hide an entire section, so trust neither half. */
    int failed = ferror(file);
    fclose(file);
    validate_controls(NAV_CONFIRM, PLAYER_PLAY_PAUSE, failed || invalid[0]);
    validate_controls(PLAYER_PLAY_PAUSE, CONTROL_ROLE_COUNT, failed || invalid[1]);
}
```

</details>

### [`controls_button`](../../src/input/controls.c#L252)

Ask for NAV_CONFIRM from a menu over Now Playing. The prompt comes from navigation even when the playback section assigns a different button to play or pause.

<details>
<summary>Read the full function</summary>

```c
ControlButton controls_button(ControlRole role) {
    return assigned[role];
}
```

</details>

### [`key_mask`](../../src/input/controls.c#L264)

A physical button number is an index into a table. The corresponding PSP bit lets the reader tell a new Circle press from a held key without interpreting the INI again.

<details>
<summary>Read the full function</summary>

```c
static unsigned int key_mask(ControlRole role) {
    return buttons[assigned[role]].bit;
}
```

</details>

### [`sceKernelGetSystemTimeLow`](../../tests/check-controls.c#L41)

Set the fake time to 29,999 microseconds after the clock wraps. An open reading that started 30,000 microseconds before the wrap is now one tick short of confirmation. Only advancing the test clock can change that result.

<details>
<summary>Read the full function</summary>

```c
unsigned int sceKernelGetSystemTimeLow(void) {
    /* Reading the clock twice must never extend a simulated lock. */
    return clock_us;
}
```

</details>

## Replay a flickering switch

Build the diagnostic with `./pspdev.sh make all tmp/psplayer-hold.prx`.
Copy that PRX, `tmp/themes`, `tmp/languages` and `tmp/codecs` to a fresh
writable directory. Use the default controls and an empty store. Run
the copy in PPSSPP first, then launch a second fresh copy through PSPLink.
Keep the real switch in the middle. This test supplies its own buttons
and exits after about twelve seconds.

Read `hold-test.txt` beside each copy. Require `errors=0`, `playlist=1`,
at least one `black_pulses` and four nonzero times in increasing order.
Subtract `dim` from `dark` for the ten-second interval. Subtract `release`
from `wake` to measure the observed delay, including the next sample.
The [test record](../003-device-status.md#listening-with-hold) lists both runs.

### [`__wrap_sceCtrlReadBufferPositive`](../../tests/psplink/hold_probe.c#L45)

During the lock, R arrives together with a momentary open reading every twenty turns. If the app trusted a single open reading, each pulse would restart the countdown and the screen would stay lit. After the final steady release, the first fresh R must reach Playlist. This executable has its own controller wrapper, separate from the USB button test.

<details>
<summary>Read the full function</summary>

```c
int __wrap_sceCtrlReadBufferPositive(SceCtrlData *pad, int count) {
    /* Zeroed once at launch. Times are microseconds from the first good
     * read. Zero for a transition means we have yet to see it. */
    static unsigned int turn, start, dim, dark, release, wake;
    /* Count actual test pulses and unexpected frames before reporting. */
    static unsigned int glitches, dark_glitches, errors;
    int readings = __real_sceCtrlReadBufferPositive(pad, count);
    /* No valid destination means no step or change to the script. */
    if (readings != 1) return readings;
    unsigned int now = sceKernelGetSystemTimeLow();
    /* Take the origin once. Unsigned subtraction tolerates clock wrap. */
    if (!turn) start = now;
    unsigned int elapsed = now - start;
    turn++;
    pad->Buttons = 0;

    /* Give startup a second. One lock pulse must leave the screen lit. */
    if (elapsed < 1000000u) {
        /* Even a single wrong frame would look like a flash. */
        if (app_state.hold != HOLD_OPEN) errors++;
        /* The following turn supplies a release without a real lock. */
        if (turn == 5) pad->Buttons = PSP_CTRL_HOLD;
    } else if (elapsed < 12000000u) {
        /* Observe each transition only once, even if it later reverses. */
        if (!dim && app_state.hold == HOLD_DIM) dim = elapsed;
        /* A steady lock should reach black about ten seconds after dim. */
        if (!dark && app_state.hold == HOLD_DARK) dark = elapsed;
        /* After dim, any bright frame is wrong. Once black, dim is too. */
        if ((dim && app_state.hold == HOLD_OPEN) ||
            (dark && app_state.hold != HOLD_DARK)) errors++;
        /* Interrupt a settled lock for one sample at a time. */
        if (dim && elapsed < 11800000u && turn % 20 == 0) {
            pad->Buttons = PSP_CTRL_RTRIGGER;
            glitches++;
            /* At least one pulse must test a genuinely black screen. */
            if (dark) dark_glitches++;
        } else {
            /* Between glitches the switch stays down. */
            pad->Buttons = PSP_CTRL_HOLD;
        }
    } else if (!wake && elapsed < 13000000u) {
        /* Leave HOLD clear and allow up to a second for the picture. */
        if (!release) release = elapsed;
        /* A fresh R as soon as main wakes must switch to Playlist. */
        if (app_state.hold == HOLD_OPEN) {
            wake = elapsed;
            pad->Buttons = PSP_CTRL_RTRIGGER;
        }
    } else {
        /* The next turn shows whether R worked. Record raw times so
         * the reader can see the cost of waiting for the next frame. */
        FILE *report = fopen("hold-test.txt", "w");
        /* Even an unwritable test folder must allow a normal exit. */
        if (report) {
            fprintf(report, "dim=%u dark=%u release=%u wake=%u pulses=%u black_pulses=%u errors=%u playlist=%d\n",
                    dim, dark, release, wake, glitches, dark_glitches, errors,
                    app_state.active_screen == PLAYLIST);
            fclose(report);
        }
        pad->Buttons = PSP_CTRL_SELECT;
    }
    /* Only the final deliberate press may leave Now Playing. */
    if (!wake && app_state.active_screen != AUDIO_PLAYER) errors++;
    /* Main receives the edited buttons through its usual one-sample call. */
    return readings;
}
```

</details>
