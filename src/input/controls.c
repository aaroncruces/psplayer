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
 */
#include "controls.h"
#include "state/app_state.h"
#include <pspctrl.h>

/**
 * @brief Pick out new presses and translate them using the current screen.
 *
 * Hold Cross and then press Right. Both bits are present in the new reading,
 * but Cross was already down, so only Right requests an action. HOLD works
 * differently. We copy its current position even if it has been on all day.
 *
 * @param[out] sample Main's storage for the actions and switch position.
 * @return 1 when both fields are ready, 0 if the PSP supplied no reading.
 */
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

    /* START takes priority even if Cross arrived in the same reading.
     * Return immediately so an exit never starts a song. */
    if (pressed & PSP_CTRL_START) {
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

    /* Home and Files can return to a song only after one was selected.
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

    /* Only Files has a parent folder and a cursor. Its handler processes
     * Back before movement and movement before Confirm. */
    if (app_state.active_screen == FILE_BROWSER) {
        /* Back also works while the file worker is still looking for rows. */
        if (pressed & PSP_CTRL_CIRCLE) sample->actions |= ACTION_BACK;
        /* Keep both directions so Files can apply the bounds of its list. */
        if (pressed & PSP_CTRL_UP) sample->actions |= ACTION_UP;
        /* Down may move the highlight before a simultaneous Confirm. */
        if (pressed & PSP_CTRL_DOWN) sample->actions |= ACTION_DOWN;
    }
    /* Home opens Files. Files chooses the row under the highlight. */
    if (pressed & PSP_CTRL_CROSS) sample->actions |= ACTION_CONFIRM;
    /* Unassigned buttons leave the action bits clear. The switch reading
     * is still valid, just as on a turn with no button down. */
    return 1;
}
