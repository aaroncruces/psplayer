/**
 * @file controls.h
 * @brief Tell the player what the listener wants to do on this screen.
 *
 * Main calls controls_load() once before the first frame. By default,
 * Cross opens a folder. Swap confirm and back in [navigation] and the
 * same action comes from Circle. Draw the NAV_CONFIRM prompt to follow
 * the edit automatically. Menu and list controls share that section.
 * Settings can also arm controls_listen() for one action. The next
 * single button belongs to the prompt, even SELECT. Main calls
 * controls_save() at normal exit. All changes stay on the main thread.
 * The worker can call controls_check() on a separate scratch map.
 * A failed inspection warns about the file without resetting a button.
 * The examples below use the original assignments.
 *
 * Main asks for one reading per turn, before changing screens. For example,
 * Cross gives Browse a Confirm action. Hold it as an album opens and
 * the next reading has no new action. The highlighted song stays silent.
 * A held button still counts as activity so the folder stays on screen.
 * Up and Down are the exception to the one-press rule. A short tap moves
 * one item. Hold the same direction to scroll through a longer album.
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
    NAV_TAB_RIGHT, NAV_CONTEXT,
    PLAYER_PLAY_PAUSE, PLAYER_BACK, PLAYER_STOP,
    PLAYER_PREVIOUS, PLAYER_NEXT, PLAYER_TAB_LEFT,
    PLAYER_TAB_RIGHT, PLAYER_CONTEXT,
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
 * Keep the accepted bindings for comparison at normal exit.
 */
void controls_load(void);

/**
 * @brief Check store/controls.ini on the worker without changing a key.
 *
 * Confirm and Play may both use Cross. Confirm and Back in the same
 * group may not. The worker evaluates a temporary map with the same
 * rules as startup, even if the listener has unsaved edits.
 * @return One for a usable saved map, zero to identify this file in Settings.
 */
int controls_check(void);

/**
 * @brief Choose the physical picture for an action on a particular screen.
 *
 * For a menu over the player use NAV_CONFIRM, even when the underlying
 * blue button uses PLAYER_PLAY_PAUSE. The two can have different keys.
 * @param role One of the named roles above, excluding CONTROL_ROLE_COUNT.
 * @return Physical button currently assigned. No file or texture is opened.
 */
ControlButton controls_button(ControlRole role);

/**
 * @brief Give the next single game button to a Settings row.
 *
 * Call on main after the opening press has been handled. For example,
 * listen for PLAYER_PLAY_PAUSE, then press Square. Stop inherits the
 * old Play key. Press the original Play key instead to leave both alone.
 * @param role Row in Navigation or Now Playing, excluding CONTROL_ROLE_COUNT.
 */
void controls_listen(ControlRole role);

/**
 * @brief Check whether Settings still needs its button prompt.
 *
 * A held opening key, HOLD and simultaneous presses cannot complete
 * the assignment. Draw the prompt again if a background task repaints.
 * @return One while waiting for a new key, zero during normal navigation.
 */
int controls_listening(void);

/**
 * @brief Save both lists to store/controls.ini on normal exit.
 *
 * Call on main after stopping file work. Returning every key to its
 * original action leaves the listener's existing file untouched.
 * @return One when unchanged or written, zero if the card failed.
 */
int controls_save(void);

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
    ACTION_OPEN_FOLDER = 1u << 10, /**< Enter a directory without activating a song. */
    ACTION_TAB_RIGHT   = 1u << 11, /**< R moves to the tab on the right. */
    ACTION_CONTEXT     = 1u << 12, /**< START requests the highlighted item's menu. */
    ACTION_REMAPPED    = 1u << 13, /**< A new binding is already active. */
    ACTION_KEPT        = 1u << 14  /**< The original button closed the prompt. */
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
 * @brief Choose a neighboring list entry, wrapping at either end.
 *
 * Pass the actual row numbers, skipping any headings. For example a
 * Playlist shortcut uses -1, followed by albums 0 and 1. With first
 * set to -1 and end set to 2, Up on the shortcut selects album 1.
 * Call only for list navigation. The player handles song changes separately.
 *
 * @param actions Input bits from the main thread. Only Up and Down matter.
 * @param current Highlighted row, within the range when it is nonempty.
 * @param first First selectable row, which can be negative.
 * @param end One beyond the last selectable row.
 * @return New row or current for an empty list or no single direction.
 */
int controls_list_row(unsigned int actions, int current, int first, int end);

/**
 * @brief Read one controller sample for the screen currently in app_state.
 *
 * Call only from the main thread, including while checking for the demo.
 * This keeps a button held during startup from acting on the first screen.
 * A navigation arrow acts immediately and again after 400 ms, then
 * every 80 ms at most. Only a fresh press can arm this timer. Holding
 * a key through HOLD or changing tabs cannot generate a new command.
 * Check the result before using any field. A failed read says nothing
 * about whether the listener released a button. It also cancels any
 * switch change still being checked. HOLD blocks commands immediately.
 * The picture dims after 30 ms of consistent lock readings and returns
 * after 60 ms of consistent open readings. A held Cross cannot confirm on
 * release. Fresh presses work from the reading after the screen wakes.
 *
 * @param menu Nonzero when a context menu owns Cross and the arrows.
 * @param[out] sample Writable record belonging to the caller. Never retained.
 * @return 1 for a fresh reading, 0 with the record unchanged on failure.
 */
int controls_read(InputSample *sample, int menu);
