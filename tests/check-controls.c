/**
 * @file check-controls.c
 * @brief Try short sequences of button presses without needing a PSP.
 *
 * Start at main(). Each expect_input() gives the real controls_read() one
 * reading. Unlock and press Cross on the very next reading. The player
 * should pause immediately. Keep Cross down through unlock instead and the
 * song must continue. Supply the display clock directly to the timer.
 *
 * These variables live only in the desktop test. The player links the PSP
 * controller library and never includes this file.
 */
#include "input/controls.h"
#include "state/app_state.h"
#include <assert.h>
#include <pspctrl.h>
#include <stdio.h>

/* The next reading is a complete set of held buttons. A result of one
 * supplies that reading. Zero means no data and a negative result fails. */
static unsigned int buttons;
static int result = 1;

/**
 * @brief Supply a controller reading from the test instead of hardware.
 *
 * A failed request leaves the destination alone. This matches the rule
 * the player must follow on the PSP, where reading a failed request's
 * output could turn arbitrary bits into commands.
 *
 * @param[out] pad Space provided by controls_read() for one reading.
 * @param count Number of readings requested. The player needs exactly one.
 * @return The count or error chosen for this test turn.
 */
int sceCtrlReadBufferPositive(SceCtrlData *pad, int count) {
    /* Catch a change in the caller before writing beyond our one sample. */
    assert(count == 1);
    /* The other fields, such as stick coordinates, start at zero. */
    if (result == 1) *pad = (SceCtrlData){.Buttons = buttons};
    /* The caller can use the sample only when the result is positive. */
    return result;
}

/**
 * @brief Compare the exact requests and HOLD position on one turn.
 *
 * Give this function all buttons currently down, including any that stayed
 * down from the last call. For example, two identical Cross readings must
 * produce a request on the first turn and none on the second.
 *
 * @param down PSP button bits to supply together, or zero to release all.
 * @param actions Expected action bits. An extra action also fails the test.
 * @param hold Expected switch position, 1 for on or 0 for off.
 */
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

/**
 * @brief Walk from Browse to Now Playing with the current bindings.
 *
 * The test sets the screen and the queue count just as the player would
 * after browsing and choosing a song. An explicit zero reading releases
 * the buttons so the following press can register again.
 *
 * @return Zero after every check passes. A failed assertion stops the test.
 */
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
