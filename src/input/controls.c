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
 * A held key keeps the idle timer from returning to Now Playing. Only
 * the first reading requests a command, so one press opens one folder.
 * Right in Browse can enter an album. Only Now Playing gives that press
 * to the queue as Next, even if music continues beneath the folder list.
 * Slide HOLD back to the middle and the first good unlocked reading
 * wakes the display. A fresh button press works on the very next reading.
 * START takes a whole reading on the player and both lists, even if Cross arrives with
 * it. A second press closes the menu without changing songs.
 * The system power switch is handled separately from game controls.
 */
#include "controls.h"
#include "state/app_state.h"
#include <pspctrl.h>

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
 * The first open reading restores the picture. Right already down at
 * that moment cannot skip a song, but a fresh press works immediately.
 *
 * @param menu Nonzero when a context menu owns Cross and the arrows.
 * @param[out] sample Main's storage for the actions and switch position.
 * @return 1 when all fields are ready, 0 if the PSP supplied no reading.
 */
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
