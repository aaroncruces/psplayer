/**
 * @file controls.c
 * @brief Translate the PSP buttons into actions for one turn of the player.
 *
 * Imagine pressing Square in Files. The song pauses. Press Square on Now
 * Playing and it stops instead. Main calls controls_read() before acting on
 * either request, so the screen visible at the start decides the meaning.
 *
 * The PSP reports all buttons currently down. Keep just the previous good
 * reading between calls to tell a new press from a held button. The caller
 * owns the result and decides which actions can run together. Reading the
 * controller here never starts a song, changes screens or allocates memory.
 * A loose HOLD switch may briefly report an unlocked position. Keep the
 * picture and commands locked until the release lasts a full second.
 */
#include "controls.h"
#include "state/app_state.h"
#include <pspctrl.h>
#include <pspthreadman.h>

/**
 * @brief Start a fresh ten-second countdown each time HOLD engages.
 *
 * One second of the PSP clock is a million ticks. Subtracting two
 * unsigned readings still gives the elapsed time if the counter rolls
 * through zero during these ten seconds. Once dark, stop comparing
 * times so another wrap cannot light the screen during a long album.
 *
 * @param previous Phase retained by main after the last reading.
 * @param locked Current switch position, nonzero for HOLD.
 * @param now System time in microseconds, truncated to 32 bits.
 * @return Normal on unlock, otherwise dim until the deadline, then dark.
 */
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

/**
 * @brief Pick out new presses and translate them using the current screen.
 *
 * Hold Cross and then press Right. Both bits are present in the new reading,
 * but Cross was already down, so only Right requests an action. HOLD works
 * differently. One locked reading protects the controls immediately.
 * Releasing for only 80 milliseconds and locking again leaves the screen
 * dark and keeps a pocket press of Right from changing the song.
 *
 * @param[out] sample Main's storage for the actions and switch position.
 * @return 1 when both fields are ready, 0 if the PSP supplied no reading.
 */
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
