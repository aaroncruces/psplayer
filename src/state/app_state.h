/**
 * @file app_state.h
 * @brief Describe the information that the player's screens share.
 *
 * Suppose Files highlights a different album while song 2 of 8 keeps
 * playing. The highlight belongs to Files, so moving it leaves
 * app_state.queue.position at 2. Returning to Now Playing shows the same
 * song and time. By default, five quiet seconds in Browse bring you back.
 * The timer lives in RAM and never changes the exit bookmark.
 *
 * AppState describes which screen to draw, which song is selected and what
 * to show about it. app_state.c creates the one shared variable. Only the
 * main thread changes it. The file and audio threads report their results to
 * main instead of changing a screen while it is being drawn.
 */
#pragma once

#include "audio/mp3_player.h"
#include "audio/track_info.h"
#include "input/controls.h"

/** The numbers also give the left-to-right order. Main moves by one
 * on each shoulder press. The final count is a boundary, never a screen. */
typedef enum active_screen {
    AUDIO_PLAYER, /**< First on every launch, including an empty queue. */
    PLAYLIST,     /**< Reserved for the playlist. No list commands yet. */
    FILE_BROWSER, /**< Browse keeps its own folder and cursor. */
    SETTINGS,     /**< Global preferences and their categories. */
    SCREEN_COUNT  /**< Four steps in either direction return to the start. */
} ActiveScreen;

/** Zero in both fields means empty. Otherwise 1 <= position <= count. */
typedef struct queue_selection {
    int position; /**< Song number shown to the listener, starting at one. */
    int count;    /**< Number of saved MP3 names, at most FOLDER_CAPACITY. */
} QueueSelection;

/** A struct groups related values. app_state.track.title means "look in
 * app_state, then in its track, then read that track's title". */
typedef struct app_state {
    unsigned int return_seconds; /**< Display setting in seconds. Zero keeps the tab open. */
    unsigned int idle_since; /**< Low clock reading in microseconds at the last activity. */
    unsigned int fade_alpha; /**< Black over the current screen, from clear (0) to solid (255). */
    unsigned int art_phase; /**< Main owns the footer indicator. Zero hides it, 1 through 8 move its leading dot. */
    ActiveScreen active_screen; /**< Which screen should handle the next button and draw the next picture? */
    HoldPhase hold;             /**< Live switch and display phase, never saved with the song. */
    QueueSelection queue;       /**< Preserved across Stop and browsing. */
    TrackInfo track;            /**< Title, artist and album text plus the address of the cover. */
    /* Keep the playback label and the number of seconds from the same
     * trip through main's loop. A change to either tells main to draw
     * again. */
    PlaybackState playback;     /**< Status used for the last screen update. */
    unsigned int resume_seconds; /**< Saved clock until sound starts, Stop or a different song. */
    unsigned int elapsed;       /**< Displayed whole seconds, zero when hidden. */
} AppState;

/** extern lets any file that includes this header refer to the same
 * variable. The line in app_state.c is what allocates the memory. */
extern AppState app_state;

/**
 * @brief Return from Browse or Playlist after the chosen time without input.
 *
 * Call on the main thread before dispatching this turn's buttons. Pass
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
