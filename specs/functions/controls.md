# How a press becomes an action

[Function index](README.md) · [Current bindings](../controls.md#current-player)

## One key in two places

A button needs a unique job only among commands available together.
Try assigning Cross to Confirm in Navigation and Play in Now Playing.
A press on a highlighted song sends only Confirm. The browser can now
start that selection or pause it exactly once. Switch tabs and Cross
sends Play / Pause directly. The [desktop example](#main) checks each
reading along with the independent Square shortcut in Browse.

## Follow a swapped button

Set `confirm=CIRCLE` and `back=CROSS` under `[navigation]`. At launch
[controls_load](#controls_load) fills missing keys from the defaults,
then [checks the entire section](#validate_controls). Omitting the second
line would leave Circle assigned twice and bring back default navigation.
The 21 active assignments occupy 21 bytes. [Settings](../controls.md#remapping-buttons)
can exchange two of them after a single press. One more 21-byte copy
records the launch state for saving. A third records how the current
list looked on entry, so the screen can mark changed rows in bold.

```mermaid
flowchart LR
    F[controls.ini] --> V[Check both sections once]
    V --> M[Button numbers in RAM]
    E[Settings swaps two actions] --> M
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

### [`controls_hold_phase`](../../src/input/controls.c#L451)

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

### [`controls_list_row`](../../src/input/controls.c#L477)

In Format Battery the last index is 70, since C counts from zero.
Up at zero selects index 70 and the listener sees 71/71. Down there
returns to 1/71. In Playlist a visible shortcut changes the first index
to -1. An empty list has no valid destination, so the function leaves
the old value untouched and the caller keeps its empty view.

```c
int controls_list_row(unsigned int actions, int current, int first, int end) {
    /* Never manufacture a row for an empty list or move a lone item. */
    if (end - first <= 1) return current;
    unsigned int direction = actions & (ACTION_UP | ACTION_DOWN);
    /* Jump directly to the other end instead of stepping into a heading. */
    if (direction == ACTION_UP) return current == first ? end - 1 : current - 1;
    /* The final visible index is one less than the exclusive limit. */
    if (direction == ACTION_DOWN) return current == end - 1 ? first : current + 1;
    /* Neither direction, or both at once, leaves the selection intact. */
    return current;
}
```

### [`controls_read`](../../src/input/controls.c#L510)

Hold Down in Browse. At 0 ms the newly pressed bit moves one row.
At 399 ms the held bit still counts as activity but requests nothing.
At the first poll at or after 400 ms the timer sends one Down again.
After that it needs 80 ms per step. A release, another game button,
HOLD or a failed reading disarms the key. Holding Cross to open an
album never repeats Confirm, and holding Next never repeats a skip.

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
Settings and an empty Now Playing offer Exit alone on START. With the
defaults, SELECT plus Cross has the same effect as Cross. The [Exit
confirmation](../controls.md#leaving-yapmp) needs a fresh press, so holding
Cross cannot choose Exit and accept it on the next frame.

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
    /* Only the main thread reads these. Zero means no key is repeating.
     * A new direction gets a longer pause than later steps so a normal
     * tap can be released comfortably. The clock and delays use microseconds. */
    enum { FIRST_WAIT = 400000, NEXT_WAIT = 80000 };
    static unsigned int repeat_key, last_step, wait_us;
    /* Only the main thread reads the pad. While checking a change,
     * began holds the first contrary reading's time in microseconds.
     * A separate flag lets zero be a valid time when the clock wraps. */
    static unsigned int began;
    static int checking;
    SceCtrlData pad;
    /* A gap breaks the run of matching readings. Keep the last good
     * buttons and the confirmed phase, so a failed read cannot unlock. */
    if (sceCtrlReadBufferPositive(&pad, 1) <= 0) {
        /* A missing sample breaks continuity. Wait for a fresh press
         * rather than moving a cursor after an uncertain release. */
        repeat_key = 0;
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
    /* A START panel uses list bindings even over Now Playing. Outside
     * the panel the same physical key may be Next, which must never repeat. */
    int player = app_state.active_screen == AUDIO_PLAYER && !menu;
    unsigned int down = pad.Buttons & 0xffffu; /* Only assignable game buttons. */
    /* Cancel on release, a second button, HOLD or a remapping prompt.
     * The key still down after a tab change cannot start a new timer. */
    if (blocked || player || controls_listening() || down != repeat_key) repeat_key = 0;
    /* Stop before any action can pass through the physical lock. */
    if (blocked) return 1;
    /* Arm only a newly pressed, solitary navigation key. Comparing
     * the full mask excludes Down plus Confirm on the same reading. */
    if (!player && !controls_listening() && (pressed & down) &&
        (down == key_mask(NAV_UP) || down == key_mask(NAV_DOWN))) {
        repeat_key = down;
        last_step = sceKernelGetSystemTimeLow();
        wait_us = FIRST_WAIT;
    } else if (repeat_key) {
        /* Subtract unsigned times so a press across the clock's rollover
         * still measures the interval correctly. Never sleep in this loop. */
        unsigned int now = sceKernelGetSystemTimeLow();
        /* Add one press only when due. Starting the next interval here
         * prevents a slow disk read from causing several steps at once. */
        if (now - last_step >= wait_us) {
            pressed |= repeat_key;
            last_step = now;
            wait_us = NEXT_WAIT;
        }
    }
    /* Most turns have no new press. Main can still update the indicators. */
    if (!pressed) return 1;

    /* Capture before Exit, tab changes or ordinary commands. Assigning
     * SELECT must leave the player open and assigning L must keep Settings. */
    if (controls_listening()) {
        sample->actions = capture_button(pressed, pad.Buttons);
        return 1;
    }

    /* Consume the context key before a simultaneous press changes rows. */
    if (pressed & key_mask(player ? PLAYER_CONTEXT : NAV_CONTEXT)) {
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
    if (app_state.active_screen == SETTINGS && !menu) {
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

### [`sceCtrlReadBufferPositive`](../../tests/check-controls.c#L86)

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

### [`expect_input`](../../tests/check-controls.c#L106)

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

### [`main`](../../tests/check-controls.c#L131)

The clock starts 200 ms before the 32-bit counter rolls over. A press
that crosses zero must still wait the same 400 ms. Advancing another
900 ms in one call should produce only one action. The next immediate
read verifies that no delayed commands remain.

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
    expect_input(PSP_CTRL_SELECT, 0, 0);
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
    expect_input(PSP_CTRL_SELECT, 0, 0);
    expect_input(0, 0, 0);

    /* Start just before the clock rolls over. Check the first wait
     * and the shorter interval separately, down to the microsecond. */
    clock_us = 0u - 200000u;
    expect_input(PSP_CTRL_DOWN, ACTION_DOWN, 0);
    clock_us += 399999;
    expect_input(PSP_CTRL_DOWN, 0, 0);
    ++clock_us;
    expect_input(PSP_CTRL_DOWN, ACTION_DOWN, 0);
    clock_us += 79999;
    expect_input(PSP_CTRL_DOWN, 0, 0);
    ++clock_us;
    expect_input(PSP_CTRL_DOWN, ACTION_DOWN, 0);
    /* A long frame moves once. Releasing an extra button cannot
     * restart Down inside the newly opened list. */
    clock_us += 900000;
    expect_input(PSP_CTRL_DOWN, ACTION_DOWN, 0);
    expect_input(PSP_CTRL_DOWN, 0, 0);
    expect_input(PSP_CTRL_DOWN | PSP_CTRL_CROSS, ACTION_CONFIRM, 0);
    clock_us += 500000;
    expect_input(PSP_CTRL_DOWN, 0, 0);
    expect_input(0, 0, 0);
    /* The first hint of HOLD disarms Up even when the brief touch
     * does not last long enough to put the padlock on screen. */
    expect_input(PSP_CTRL_UP, ACTION_UP, 0);
    expect_input(PSP_CTRL_UP | PSP_CTRL_HOLD, 0, 0);
    expect_input(PSP_CTRL_UP, 0, 0);
    clock_us += 500000;
    expect_input(PSP_CTRL_UP, 0, 0);
    expect_input(0, 0, 0);
    clock_us = 0;
    /* The end is exclusive. Check an album, a queue shortcut, hidden
     * folders, an empty page, a single choice and opposing arrows. */
    assert(controls_list_row(ACTION_UP, 0, 0, 71) == 70);
    assert(controls_list_row(ACTION_DOWN, 3, -1, 4) == -1);
    assert(controls_list_row(ACTION_UP, -1, -1, 4) == 3);
    assert(controls_list_row(ACTION_DOWN, 70, 2, 71) == 2);
    assert(controls_list_row(ACTION_UP, 0, 0, 0) == 0);
    assert(controls_list_row(ACTION_DOWN, 0, 0, 1) == 0);
    assert(controls_list_row(ACTION_DOWN | ACTION_UP, 2, 0, 4) == 2);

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
     * Cross immediately. SELECT alone stays idle after release. */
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
     * the buttons that do nothing here. SELECT is free by default. */
    expect_input(PSP_CTRL_CROSS, ACTION_PLAY_PAUSE, 0);
    expect_input(PSP_CTRL_TRIANGLE | PSP_CTRL_DOWN, 0, 0);
    expect_input(PSP_CTRL_SQUARE | PSP_CTRL_CROSS, ACTION_STOP, 0);
    expect_input(PSP_CTRL_LEFT | PSP_CTRL_RIGHT, ACTION_PREVIOUS, 0);
    expect_input(PSP_CTRL_CIRCLE | PSP_CTRL_SQUARE, ACTION_BACK, 0);
    expect_input(PSP_CTRL_RIGHT, ACTION_NEXT, 0);
    expect_input(PSP_CTRL_LTRIGGER, ACTION_TAB_LEFT, 0);
    /* START requests queue options here. SELECT leaves Play alone. */
    expect_input(PSP_CTRL_START, ACTION_CONTEXT, 0);
    expect_input(PSP_CTRL_SELECT | PSP_CTRL_CROSS, ACTION_PLAY_PAUSE, 0);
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
    fputs("[navigation]\r\nexit=SELECT\r\nconfirm = circle ; accept\r\nback=CROSS\r\n"
          "[now_playing]\nexit=SELECT\nplay_pause=SQUARE\nstop=CROSS", mapping);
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
    /* The current map has Play on Square and Stop on Cross. Capture
     * must ignore the opener, a chord, and the release of half a chord. */
    app_state.active_screen = SETTINGS;
    controls_listen(PLAYER_PLAY_PAUSE);
    expect_input(PSP_CTRL_CIRCLE, 0, 0);
    expect_input(0, 0, 0);
    expect_input(PSP_CTRL_SELECT | PSP_CTRL_CROSS, 0, 0);
    expect_input(PSP_CTRL_SELECT, 0, 0);
    expect_input(0, 0, 0);
    assert(controls_listening());
    expect_input(PSP_CTRL_CROSS, ACTION_REMAPPED, 0);
    assert(!controls_listening());
    assert(controls_button(PLAYER_STOP) == BUTTON_SQUARE);
    assert(controls_button(NAV_BACK) == BUTTON_CROSS);
    /* The same key cancels. An unused Triangle instead moves the action
     * without displacing Stop or changing Navigation's Triangle. */
    controls_listen(PLAYER_PLAY_PAUSE);
    expect_input(0, 0, 0);
    expect_input(PSP_CTRL_CROSS, ACTION_KEPT, 0);
    controls_listen(PLAYER_PLAY_PAUSE);
    expect_input(PSP_CTRL_TRIANGLE, ACTION_REMAPPED, 0);
    assert(controls_button(PLAYER_STOP) == BUTTON_SQUARE);
    assert(controls_button(NAV_STOP) == BUTTON_TRIANGLE);
    /* SELECT and a shoulder both belong to the prompt. No exit or tab
     * action can leak through to main on these readings. */
    controls_listen(PLAYER_PLAY_PAUSE);
    expect_input(PSP_CTRL_SELECT, ACTION_REMAPPED, 0);
    assert(controls_button(PLAYER_PLAY_PAUSE) == BUTTON_SELECT);
    controls_listen(PLAYER_PLAY_PAUSE);
    expect_input(PSP_CTRL_RTRIGGER, ACTION_REMAPPED, 0);
    assert(controls_button(PLAYER_TAB_RIGHT) == BUTTON_SELECT);
    /* Losing the second move must still leave the original usable. */
    fail_move = 2;
    assert(!controls_save());
    controls_load();
    assert(controls_button(PLAYER_PLAY_PAUSE) == BUTTON_SQUARE);
    controls_listen(PLAYER_PLAY_PAUSE);
    expect_input(PSP_CTRL_CROSS, ACTION_REMAPPED, 0);
    assert(controls_save());
    controls_load();
    assert(controls_button(PLAYER_PLAY_PAUSE) == BUTTON_CROSS);
    assert(controls_button(PLAYER_STOP) == BUTTON_SQUARE);
    assert(controls_button(NAV_CONFIRM) == BUTTON_CIRCLE);
    /* Make Cross both Confirm and Play. Binding it in Navigation must
     * leave the player alone. A list press on a song selects the row
     * and does not also toggle the separate current-song shortcut. */
    controls_listen(NAV_CONFIRM);
    expect_input(0, 0, 0);
    expect_input(PSP_CTRL_CROSS, ACTION_REMAPPED, 0);
    assert(controls_button(PLAYER_PLAY_PAUSE) == BUTTON_CROSS);
    assert(controls_button(NAV_CONFIRM) == BUTTON_CROSS);
    assert(controls_button(NAV_PLAY_PAUSE) == BUTTON_SQUARE);
    app_state.active_screen = FILE_BROWSER;
    expect_input(0, 0, 0);
    expect_input(PSP_CTRL_CROSS, ACTION_CONFIRM, 0);
    expect_input(PSP_CTRL_SQUARE, ACTION_PLAY_PAUSE, 0);
    app_state.active_screen = AUDIO_PLAYER;
    expect_input(PSP_CTRL_CROSS, ACTION_PLAY_PAUSE, 0);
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

### [`write_controls`](../../src/input/controls.c#L130)

On the first launch the same table supplies the file and the working buttons. Try a read-only installation. Opening the new file fails, but the player already knows all 21 assignments.

<details>
<summary>Read the full function</summary>

```c
static int write_controls(const char *path, const char *mode) {
    mkdir("store", 0777); /* A directory created for other preferences is fine. */
    FILE *file = fopen(path, mode);
    /* A read-only card leaves the current assignments working in RAM. */
    if (!file) return 0;
    fprintf(file, "; Swap both assignments in a section, then restart YAPMP.\n;"
                  " CROSS CIRCLE SQUARE TRIANGLE UP DOWN LEFT RIGHT L R START SELECT\n");
    /* Each role contributes one line. Write a header at each group boundary. */
    for (int i = 0; i < CONTROL_ROLE_COUNT; ++i) {
        /* List controls apply to the menu even when it covers Now Playing. */
        if (i == NAV_CONFIRM) fputs("\n[navigation]\n", file);
        /* Repeated names such as stop now belong to the second section. */
        if (i == PLAYER_PLAY_PAUSE) fputs("\n[now_playing]\n", file);
        fprintf(file, "%s=%s\n", roles[i].name, buttons[assigned[i]].name);
    }
    int failed = ferror(file); /* Closing can report a second, later error. */
    /* Always close the file before allowing a rename. */
    return fclose(file) == 0 && !failed;
}
```

</details>

### [`validate_controls`](../../src/input/controls.c#L265)

Change just confirm to Circle. Back still owns Circle, so the second visit to the same bit resets navigation. Change back to Cross too and now each key has its own bit. The player section is checked separately.

<details>
<summary>Read the full function</summary>

```c
static int validate_controls(unsigned char *map, int first, int end, int invalid) {
    unsigned int taken = 0; /* One bit for each button already claimed here. */
    /* Stop on the first conflict or when the last assignment has passed. */
    for (int i = first; !invalid && i < end; ++i) {
        unsigned int bit = buttons[map[i]].bit;
        invalid = (taken & bit) != 0;
        taken |= bit;
    }
    /* Undo every edit in just this section. Keep the user's file intact. */
    if (invalid) {
        /* Restore every role through the last one, including unedited keys. */
        for (int i = first; i < end; ++i) map[i] = roles[i].standard;
    }
    return !invalid; /* Report a conflict even after fixing the trial map. */
}
```

</details>

### [`controls_load`](../../src/input/controls.c#L408)

[The saved map reader](../integrity.md#read_controls) handles each assignment.
Main keeps the resolved result as its starting point. Even after a conflict
has restored defaults in RAM, leaving the controls unchanged preserves the
original file for repair.

<details>
<summary>Read the full function</summary>

```c
void controls_load(void) {
    read_controls(assigned, 1);
    /* Compare future edits to the working map, including any fallback. */
    memcpy(loaded, assigned, sizeof(loaded));
}
```

</details>

### [`controls_button`](../../src/input/controls.c#L422)

Ask for NAV_CONFIRM from a menu over Now Playing. The prompt comes from navigation even when the playback section assigns a different button to play or pause.

<details>
<summary>Read the full function</summary>

```c
ControlButton controls_button(ControlRole role) {
    return assigned[role];
}
```

</details>

### [`key_mask`](../../src/input/controls.c#L434)

A physical button number is an index into a table. The corresponding PSP bit lets the reader tell a new Circle press from a held key without interpreting the INI again.

<details>
<summary>Read the full function</summary>

```c
static unsigned int key_mask(ControlRole role) {
    return buttons[assigned[role]].bit;
}
```

</details>

### [`sceKernelGetSystemTimeLow`](../../tests/check-controls.c#L70)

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
Copy that PRX, `tmp/themes`, `tmp/language` and `tmp/codecs` to a fresh
writable directory. Use the default controls and an empty store. Run
the copy in PPSSPP first, then launch a second fresh copy through PSPLink.
Keep the real switch in the middle. This test supplies its own buttons
and exits after about twelve seconds.

Read `hold-test.txt` beside each copy. Require `errors=0`, `playlist=1`,
at least one `black_pulses` and four nonzero times in increasing order.
Subtract `dim` from `dark` for the ten-second interval. Subtract `release`
from `wake` to measure the observed delay, including the next sample.
The [test record](../003-device-status.md#listening-with-hold) lists both runs.

### [`__wrap_sceCtrlReadBufferPositive`](../../tests/psplink/hold_probe.c#L46)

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
        psp_request_exit();
    }
    /* Only the final deliberate press may leave Now Playing. */
    if (!wake && app_state.active_screen != AUDIO_PLAYER) errors++;
    /* Main receives the edited buttons through its usual one-sample call. */
    return readings;
}
```

</details>

## Assign a button and save on exit

### [`controls_save`](../../src/input/controls.c#L158)

Play and Stop can trade buttons twice. When the second swap undoes the first, the comparison succeeds and the player never opens a file. Otherwise the old and new copies have separate names until writing succeeds.

<details>
<summary>Read the full function</summary>

```c
int controls_save(void) {
    /* A plain visit must preserve even a hand-edited file's comments. */
    if (!memcmp(loaded, assigned, sizeof(loaded))) return 1;
    /* Do not move the good file after a failed or partial write. */
    if (!write_controls(CONTROLS_NEW, "w")) return 0;
    /* Keep one recoverable copy during the switch. Read failure other
     * than a missing original must leave that original in place. */
    struct stat info;
    int exists = stat(CONTROLS_PATH, &info) == 0;
    /* If the original cannot be inspected, do not risk replacing it. */
    if (!exists && errno != ENOENT) return 0;
    /* A new installation might have no previous file to preserve. */
    if (exists) {
        remove(CONTROLS_OLD);
        /* Leave the original where it is if the backup cannot be made. */
        if (!cache_rename(CONTROLS_PATH, CONTROLS_OLD)) return 0;
    }
    /* If installation fails the backup remains useful even if restoring fails. */
    if (!cache_rename(CONTROLS_NEW, CONTROLS_PATH)) {
        /* A first save has nothing to restore. */
        if (exists) cache_rename(CONTROLS_OLD, CONTROLS_PATH);
        return 0;
    }
    /* With the new file in place we no longer need the old mapping. */
    if (exists) remove(CONTROLS_OLD);
    memcpy(loaded, assigned, sizeof(loaded));
    /* A second save without another edit now skips all file work. */
    return 1;
}
```

</details>

### [`controls_listen`](../../src/input/controls.c#L195)

Confirm opens the prompt. Remember just the row number. Because that reading has already been consumed, keeping Confirm down cannot answer the prompt.

<details>
<summary>Read the full function</summary>

```c
void controls_listen(ControlRole role) {
    listening = role;
}
```

</details>

### [`controls_listening`](../../src/input/controls.c#L206)

A fresh frame may arrive because an album was indexed. The prompt remains visible until the reader has accepted a single key.

<details>
<summary>Read the full function</summary>

```c
int controls_listening(void) {
    return listening != CONTROL_ROLE_COUNT;
}
```

</details>

### [`capture_button`](../../src/input/controls.c#L220)

Try Play on Circle, Stop on Square. On a fresh Square press the loop finds Stop, hands it Circle, then changes Play to Square. The same Square in Navigation remains untouched. A chord leaves the prompt open.

<details>
<summary>Read the full function</summary>

```c
static unsigned int capture_button(unsigned int pressed, unsigned int down) {
    int key = -1; /* No game key found yet. Ignore system buttons. */
    /* Check all twelve keys so a chord cannot choose an arbitrary winner. */
    for (int i = 0; i < CONTROL_BUTTON_COUNT; ++i) {
        /* A released key has no claim on this assignment. */
        if (!(down & buttons[i].bit)) continue;
        /* Wait for a clean press after a chord or a held opening button. */
        if (key >= 0 || !(pressed & buttons[i].bit)) return 0;
        key = i;
    }
    /* A volume adjustment, for example, leaves the dialog open. */
    if (key < 0) return 0;
    int role = listening;
    listening = CONTROL_ROLE_COUNT; /* Consume this press even on cancellation. */
    int old = assigned[role];
    /* The existing key doubles as Cancel so Back can itself be remapped. */
    if (old == key) return ACTION_KEPT;
    int first = role < PLAYER_PLAY_PAUSE ? NAV_CONFIRM : PLAYER_PLAY_PAUSE;
    int end = first == NAV_CONFIRM ? PLAYER_PLAY_PAUSE : CONTROL_ROLE_COUNT;
    /* A validated group has at most one previous owner. Never search the
     * other group, where the same button is allowed to do another job. */
    for (int i = first; i < end; ++i) {
        /* Give the old key to the displaced action before leaving the loop. */
        if (assigned[i] == key) {
            assigned[i] = old;
            break;
        }
    }
    assigned[role] = key;
    /* The next frame and the next controller reading see the same map. */
    return ACTION_REMAPPED;
}
```

</details>

### [`cache_rename`](../../tests/check-controls.c#L55)

Set fail_move to 2. Moving the original succeeds, installing its replacement fails and restoring the original succeeds. The test reads the file again to check the result.

<details>
<summary>Read the full function</summary>

```c
int cache_rename(const char *source, const char *target) {
    /* At zero, later moves including the rollback are allowed again. */
    if (fail_move && --fail_move == 0) return 0;
    /* The C library reports success as zero. The player expects one. */
    return rename(source, target) == 0;
}
```

</details>
