/**
 * @file
 * @brief Shared application state for the main thread.
 *
 * Input handlers choose the screen. The folder queue changes selection
 * and sets fallback labels. Main applies matching file results. Neither
 * the file worker nor the audio worker accesses this object.
 */
#pragma once

#include "audio/mp3_player.h"
#include "audio/track_info.h"

/** UI destinations. Each value has an input handler and a renderer. */
typedef enum active_screen {
    HOME,         /**< Initial screen when there is no demo. */
    FILE_BROWSER, /**< Its cursor can move independently of playback. */
    AUDIO_PLAYER  /**< Now Playing, including the silent Ready state. */
} ActiveScreen;

/** Zero in both fields means empty. Otherwise 1 <= position <= count. */
typedef struct queue_selection {
    int position; /**< Song number shown to the listener, starting at one. */
    int count;    /**< Number of saved MP3 names, at most FOLDER_CAPACITY. */
} QueueSelection;

/** Small shared values have one home. Large buffers stay with their owners. */
typedef struct app_state {
    ActiveScreen active_screen; /**< Destination for the next UI dispatch. */
    QueueSelection queue;       /**< Preserved across Stop and browsing. */
    TrackInfo track;            /**< Selected song's labels and borrowed cover. */
    /* Main samples these once for drawing. They replace its old comparison
     * variables and keep all labels in a frame on the same reading. */
    PlaybackState playback;     /**< Status used for the last UI update. */
    unsigned int elapsed;       /**< Displayed whole seconds, zero when hidden. */
} AppState;

/** A declaration in each translation unit refers to one definition in app_state.c. */
extern AppState app_state;
