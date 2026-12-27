/**
 * @file app_state.h
 * @brief Describe the information that the player's screens share.
 *
 * Suppose Files highlights a different album while song 2 of 8 keeps
 * playing. The highlight belongs to Files, so moving it leaves
 * app_state.queue.position at 2. Returning to Now Playing shows the same
 * song and time.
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

/** Main uses the same screen choice for both buttons and drawing. */
typedef enum active_screen {
    FILE_BROWSER, /**< Browse opens by default and keeps its own cursor. */
    AUDIO_PLAYER  /**< Now Playing, including the silent Ready state. */
} ActiveScreen;

/** Zero in both fields means empty. Otherwise 1 <= position <= count. */
typedef struct queue_selection {
    int position; /**< Song number shown to the listener, starting at one. */
    int count;    /**< Number of saved MP3 names, at most FOLDER_CAPACITY. */
} QueueSelection;

/** A struct groups related values. app_state.track.title means "look in
 * app_state, then in its track, then read that track's title". */
typedef struct app_state {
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
