/**
 * @file controls.h
 * @brief Tell the player what the listener wants to do on this screen.
 *
 * Main calls controls_load() once before the first frame. By default,
 * Cross opens a folder. Swap confirm and back in [navigation] and the
 * same action comes from Circle. Draw the NAV_CONFIRM prompt to follow
 * the edit automatically. Menu and list controls share that section.
 * The examples below use the original assignments.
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
 * Feed sample.hold to controls_hold_phase() and save its result in
 * app_state.hold before the next read. A momentary open contact then
 * leaves a black screen black and a dim screen on its original timer.
 */
#pragma once

/** Each row in controls.ini has a distinct role. The two ranges keep
 * a swap in the player independent of a menu opened over the player.
 * PLAYER_PLAY_PAUSE starts the second range. COUNT is one past its end. */
typedef enum control_role {
    NAV_CONFIRM, NAV_BACK, NAV_PLAY_PAUSE,
    NAV_STOP, NAV_UP, NAV_DOWN,
    NAV_PARENT, NAV_OPEN_FOLDER, NAV_TAB_LEFT,
    NAV_TAB_RIGHT, NAV_CONTEXT, NAV_EXIT,
    PLAYER_PLAY_PAUSE, PLAYER_BACK, PLAYER_STOP,
    PLAYER_PREVIOUS, PLAYER_NEXT, PLAYER_TAB_LEFT,
    PLAYER_TAB_RIGHT, PLAYER_CONTEXT, PLAYER_EXIT,
    CONTROL_ROLE_COUNT
} ControlRole;

/** Physical game keys accepted in the file. The ordinal here selects a
 * name and picture. Only controls.c needs the corresponding PSP bit. */
typedef enum control_button {
    BUTTON_CROSS, BUTTON_CIRCLE, BUTTON_SQUARE, BUTTON_TRIANGLE,
    BUTTON_UP, BUTTON_DOWN, BUTTON_LEFT, BUTTON_RIGHT,
    BUTTON_L, BUTTON_R, BUTTON_START, BUTTON_SELECT,
    CONTROL_BUTTON_COUNT
} ControlButton;

/**
 * @brief Read the two sections of store/controls.ini at launch.
 *
 * Call once on main before input, drawing or starting the file worker.
 * A missing file gets an editable copy if writable. A conflicting or
 * unknown key leaves the entire affected section on familiar defaults.
 * Neither saving a bookmark nor changing a preference touches this file.
 */
void controls_load(void);

/**
 * @brief Choose the physical picture for an action on a particular screen.
 *
 * For a menu over the player use NAV_CONFIRM, even when the underlying
 * blue button uses PLAYER_PLAY_PAUSE. The two can have different keys.
 * @param role One of the named roles above, excluding CONTROL_ROLE_COUNT.
 * @return Physical button assigned at launch. No file or texture is opened.
 */
ControlButton controls_button(ControlRole role);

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
    int hold;             /**< 1 while HOLD is confirmed, including a possible release. */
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
 * On each good reading pass the previous result and sample.hold.
 * Use the PSP system clock even when the song is paused. Releasing HOLD
 * at nine seconds cancels that countdown. The next lock gets ten seconds.
 *
 * @param previous Last phase on the main thread, initially HOLD_OPEN.
 * @param locked Confirmed position returned in sample.hold.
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
 * about whether the listener released a button. It also cancels any
 * switch change still being checked. HOLD blocks commands immediately.
 * The picture dims after 30 ms of consistent lock readings and returns
 * after 60 ms of consistent open readings. A held SELECT cannot exit on
 * release. Fresh presses work from the reading after the screen wakes.
 *
 * @param menu Nonzero when a context menu owns Cross and the arrows.
 * @param[out] sample Writable record belonging to the caller. Never retained.
 * @return 1 for a fresh reading, 0 with the record unchanged on failure.
 */
int controls_read(InputSample *sample, int menu);
