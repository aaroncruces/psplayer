/**
 * @file check-controls.c
 * @brief Try short sequences of button presses without needing a PSP.
 *
 * Use a disposable working folder for controls.ini so a test can never
 * change the real player settings. Start at main(). Each expect_input()
 * gives the real controls_read() one reading and saves the display phase
 * just as the player does. Advance the pretend clock by hand to try a
 * loose contact. After 59 ms open the picture must still be dark. At
 * 60 ms it can wake. A new Cross press can then pause the song.
 *
 * The same clock checks list movement. A 399 ms press moves one row.
 * After 400 ms it moves again, even if the clock passed zero between
 * those readings. A second button cancels the repeat timer.
 *
 * The same private folder lets us save a swapped mapping and reopen it.
 * For a failed replacement, simulate a card that accepts the backup
 * move but rejects the new file. The old controls should still work.
 *
 * These variables live only in the desktop test. The player links the PSP
 * controller library and never includes this file.
 */
/* Request a private temporary directory for the simulated application. */
#define _POSIX_C_SOURCE 200809L
#include "input/controls.h"
#include <stdlib.h>
#include <unistd.h>
#include "state/app_state.h"
#include <assert.h>
#include <pspctrl.h>
#include <stdio.h>

/* The next reading is a complete set of held buttons. A result of one
 * supplies that reading. Zero means no data and a negative result fails. */
static unsigned int buttons;
static int result = 1;

/* Only this program controls time. Two calls can share a timestamp. */
static unsigned int clock_us;

/* Count down only during the failure check. The second move installs
 * the new file. A third move restores the previous controls. */
static int fail_move;

/**
 * @brief Use the test's working directory as the PSP application folder.
 *
 * The real driver needs absolute destinations. Both test names refer
 * to our private store directory, so the host can rename them directly.
 * Fail the selected move once to exercise recovery without a real card.
 * @param source Existing closed file in the private folder.
 * @param target Destination name in that same folder.
 * @return One on success or zero for an injected or real failure.
 */
int cache_rename(const char *source, const char *target) {
    /* At zero, later moves including the rollback are allowed again. */
    if (fail_move && --fail_move == 0) return 0;
    /* The C library reports success as zero. The player expects one. */
    return rename(source, target) == 0;
}

/**
 * @brief Let each test choose the exact tick of a switch reading.
 *
 * The PSP clock normally advances between button samples. Returning the
 * value set by the test lets us inspect both sides of a deadline without
 * relying on how long the desktop takes to run the previous assertion.
 * @return Low 32 bits of the simulated time in microseconds.
 */
unsigned int sceKernelGetSystemTimeLow(void) {
    /* Reading the clock twice must never extend a simulated lock. */
    return clock_us;
}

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
 * @param hold Expected confirmed position, 1 for on or 0 for off.
 */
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
