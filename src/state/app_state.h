/**
 * @file app_state.h
 * @brief Describe the information that the player's screens share.
 *
 * Suppose Files highlights a different album while song 2 of 8 keeps
 * playing. The highlight belongs to Files, so moving it leaves
 * app_state.queue.position at 2. Returning to Now Playing shows the same
 * song and time. Five quiet seconds in Browse bring you back during playback.
 * Pause or Stop leaves the list open. Main also keeps the repeat mode
 * with this order. A fresh queue starts with repeat turned off.
 * The timer lives in RAM and never changes the exit bookmark.
 *
 * AppState describes which screen to draw, which song is selected and what
 * to show about it. app_state.c creates the one shared variable. Only the
 * main thread changes it. The file and audio threads report their results to
 * main instead of changing a screen while it is being drawn.
 */
#pragma once

#include <stdatomic.h>

#include "audio/mp3_player.h"
#include "audio/track_info.h"
#include "input/controls.h"

/** The numbers also give the left-to-right order. Main moves by one
 * on each shoulder press. The final count is a boundary, never a screen. */
typedef enum active_screen {
    AUDIO_PLAYER, /**< First on every launch, including an empty queue. */
    PLAYLIST,     /**< Albums, saved mixes and the independent queue. */
    FILE_BROWSER, /**< Browse keeps its own folder and cursor. */
    SETTINGS,     /**< Global preferences and their categories. */
    SCREEN_COUNT  /**< Four steps in either direction return to the start. */
} ActiveScreen;

/** These values double as the cursor rows in both Repeat menus. A zeroed
 * player runs through the list once. Only a natural ending uses the mode,
 * so pressing Right can still escape a song you have on repeat. */
typedef enum repeat_mode {
    REPEAT_OFF,      /**< Leave the player empty after the final song. */
    REPEAT_PLAYLIST, /**< Return to the first occurrence after the last. */
    REPEAT_ONE       /**< Restart this occurrence, even in the middle of a mix. */
} RepeatMode;

/** Zero in both fields means empty. Otherwise 1 <= position <= count. */
typedef struct queue_selection {
    int position; /**< Song number shown to the listener, starting at one. */
    int count;    /**< Number of saved MP3 names, at most FOLDER_CAPACITY. */
} QueueSelection;

/** The first row starts the list over. The second restarts just the
 * last song and is the default. Each number is a cursor position only.
 * Settings saves a word so adding a row cannot reinterpret older saves. */
typedef enum playback_start {
    START_FIRST,     /**< Select the first song in the saved order at zero. */
    START_BEGINNING, /**< Keep the selected song and queue, rewind to zero. */
    START_EMPTY,     /**< Skip the saved queue completely on this launch. */
    START_MODE_COUNT /**< End of the list, never a selectable choice. */
} PlaybackStart;

/** A struct groups related values. app_state.track.title means "look in
 * app_state, then in its track, then read that track's title". */
typedef struct app_state {
    RepeatMode repeat; /**< Main retains this choice until another queue replaces this one. */
    PlaybackStart startup; /**< Main applies this choice only at the next launch. */
    unsigned int return_seconds; /**< Display setting in seconds. Zero keeps the tab open. */
    unsigned int idle_since; /**< Low clock reading in microseconds at the last activity. */
    unsigned int fade_alpha; /**< Opacity of the theme fade color, from clear (0) to solid (255). */
    unsigned int art_phase; /**< Main owns the footer indicator. Zero hides it, 1 through 8 select frames in the spinner PNG. */
    ActiveScreen active_screen; /**< Which screen should handle the next button and draw the next picture? */
    /* Main confirms both choices. The power callback can interrupt a
     * redraw, so give it one complete number even during a change. */
    atomic_uint power_ms; /**< Milliseconds after unlock in which a POWER push may start. */
    int hold_volume; /**< Main polls the three sound buttons while locked only when set. */
    HoldPhase hold;             /**< Live switch and display phase, never saved with the song. */
    QueueSelection queue;       /**< Preserved across Stop and browsing. */
    TrackInfo track;            /**< Title, artist and album text plus the address of the cover. */
    /* Keep the playback label and the number of seconds from the same
     * trip through main's loop. A change to either tells main to draw
     * again. */
    PlaybackState playback;     /**< Status used for the last screen update. */
    unsigned int elapsed;       /**< Displayed whole seconds, zero when hidden. */
} AppState;

/** extern lets any file that includes this header refer to the same
 * variable. The line in app_state.c is what allocates the memory. */
extern AppState app_state;

/**
 * @brief Return from Browse or Playlist after the chosen time without input.
 *
 * Call on the main thread even when paused. Only PLAYBACK_PLAYING counts
 * toward the delay. A saved track or a paused decoder leaves the cursor
 * where it is. Resume starts a fresh delay.
 * Call before dispatching this turn's buttons. Pass
 * busy while a key is down, on release and during a folder scan. A menu
 * or modal over a timed tab must also pass busy while it owns input.
 * A press halfway through darkening cancels the return, so Down still
 * moves the Browse cursor. Once Now Playing is visible it owns the keys.
 *
 * @param busy Nonzero to restart the wait and discard any partial fade.
 * @param now Low 32 bits of the PSP system clock in microseconds.
 * @return 1 to redraw after a brightness or tab change, 0 to keep this frame.
 */
int app_state_idle(int busy, unsigned int now);
