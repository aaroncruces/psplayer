/**
 * @file check-controls.c
 * @brief Try short sequences of button presses without needing a PSP.
 *
 * Start at main(). Each expect_input() gives the real controls_read() one
 * reading. Only the SDK call that would fetch buttons from the PSP is
 * replaced here. This lets us keep Cross down across a screen change and
 * even make a read fail between two good readings.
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
