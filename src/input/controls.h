/**
 * @file controls.h
 * @brief Tell the player what the listener wants to do on this screen.
 *
 * Main asks for one reading per turn, before changing screens. For example,
 * Cross gives Browse a Confirm action. Hold it as an album opens and
 * the next reading has no new action. The highlighted song stays silent.
 * A held button still counts as activity so the folder stays on screen.
 * Right in Browse sends Open Folder, which never selects a song. In
 * Now Playing those same buttons mean play or pause, and next track.
 *
 * START requests options in Now Playing, Playlist and Browse. Main lets a visible menu take
 * the entire sample so a closing press cannot start a hidden song.
 * L and R move one tab on every screen outside a menu. Playlist shares Browse controls.
 * Open a list before using Cross to play one of its songs. In Settings, Cross and Right both choose a row. Circle and
 * Left cancel. Neither screen can start a hidden Browse song.
 * The caller supplies a small record for this turn. Screens use the actions
 * in that record without knowing which PSP buttons produced them. HOLD is
 * separate so the display timer keeps running while all actions are locked.
 */
#pragma once

/** Each action gets one bit. Shifting 1 left by two places gives 4.
 * Combining that with 8 gives 12, so a single reading can ask Files to
 * move down (4) and confirm (8). Testing each bit recovers both requests. */
typedef enum input_action {
    ACTION_BACK        = 1u << 0, /**< Leave the player or go up a folder. */
    ACTION_UP          = 1u << 1, /**< Move to the preceding row. */
    ACTION_DOWN        = 1u << 2, /**< Move to the following row. */
    ACTION_CONFIRM     = 1u << 3, /**< Choose the highlighted folder or song. */
    ACTION_TAB_LEFT    = 1u << 4, /**< L moves to the tab on the left. */
    ACTION_PLAY_PAUSE  = 1u << 5, /**< Toggle pause. Now Playing can also start a song. */
    ACTION_STOP        = 1u << 6, /**< Stop and keep the selection for replay. */
    ACTION_PREVIOUS    = 1u << 7, /**< Request the preceding song in the queue. */
    ACTION_NEXT        = 1u << 8, /**< Request the following song in the queue. */
    ACTION_EXIT        = 1u << 9, /**< Leave the app, even during startup. */
    ACTION_OPEN_FOLDER = 1u << 10, /**< Enter a directory without activating a song. */
    ACTION_TAB_RIGHT   = 1u << 11, /**< R moves to the tab on the right. */
    ACTION_CONTEXT     = 1u << 12  /**< START requests the highlighted item's menu. */
} InputAction;

/** A successful reading can have zero actions and still report HOLD. */
typedef struct input_sample {
    unsigned int actions; /**< Combine InputAction bits only for this turn. */
    int hold;             /**< 1 while the last good sample has HOLD down. */
    int active;           /**< A button is down or just released. Restart the idle timer. */
} InputSample;

/** HOLD changes the screen in two stages. The initial zero leaves the
 * screen alone until the listener actually moves the switch. */
typedef enum hold_phase {
    HOLD_OPEN, /**< Normal brightness and controls. */
    HOLD_DIM,  /**< Keep the current tab readable for ten seconds. */
    HOLD_DARK  /**< Keep the picture black until the switch moves back. */
} HoldPhase;

/**
 * @brief Decide whether to show the tab normally, dim it or leave it dark.
 *
 * On each good reading pass the previous result and the current switch.
 * Use the PSP system clock even when the song is paused. Releasing HOLD
 * at nine seconds cancels that countdown. The next lock gets ten seconds.
 *
 * @param previous Last phase on the main thread, initially HOLD_OPEN.
 * @param locked Nonzero if the switch is down.
 * @param now Low 32 bits of the system clock in microseconds.
 * @return The phase to keep until the next good reading.
 */
HoldPhase controls_hold_phase(HoldPhase previous, int locked, unsigned int now);

/**
 * @brief Read one controller sample for the screen currently in app_state.
 *
 * Call only from the main thread, including while checking for the demo.
 * This keeps a button held during startup from acting on the first screen.
 * Check the result before using any field. A failed read says nothing
 * about whether the listener released a button. HOLD locks immediately.
 * The first open sample restores the picture without triggering SELECT
 * or other held keys. Fresh presses work from the next reading onward.
 *
 * @param menu Nonzero when a context menu owns Cross and the arrows.
 * @param[out] sample Writable record belonging to the caller. Never retained.
 * @return 1 for a fresh reading, 0 with the record unchanged on failure.
 */
int controls_read(InputSample *sample, int menu);
