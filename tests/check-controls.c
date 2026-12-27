/**
 * @file check-controls.c
 * @brief Try short sequences of button presses without needing a PSP.
 *
 * Start at main(). Each expect_input() gives the real controls_read() one
 * reading. Replace the controller and clock calls so we can reproduce a
 * brief flicker in the switch without having to touch a real latch at
 * exactly the right time. A failed reading can interrupt a release too.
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
static unsigned int clock_us; /* Simulated microseconds, advanced by main. */

/**
 * @brief Give the input reader a repeatable clock for the release delay.
 *
 * The clock stands still between calls until the test moves it. That lets
 * two successive samples fall just one microsecond apart at the deadline.
 *
 * @return The low 32 bits of simulated time, including a possible wrap.
 */
unsigned int sceKernelGetSystemTimeLow(void) {
    /* Reading time has no side effects, just like checking a watch. */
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
 * @param hold Expected switch position, 1 for on or 0 for off.
 */
static void expect_input(unsigned int down, unsigned int actions, int hold) {
    /* Use fresh storage. The input reader itself must remember the last
     * good reading, even when main has changed the active screen. */
    InputSample sample;
    buttons = down;
    assert(controls_read(&sample) == 1);
    assert(sample.actions == actions);
    assert(sample.hold == hold);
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
