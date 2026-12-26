/**
 * @file
 * @brief Control one native PSP MP3 decoder from the UI thread.
 *
 * The audio worker owns the file, codec handle and output channel. The UI
 * owns requests and consumes completion events. See specs/playback-review.md for the
 * lifecycle and the conversion from PCM bytes to stereo frames.
 */
#pragma once

/** Bytes for the longest stored folder and filename, slash and final zero. */
#define MP3_PATH_SIZE (1024 + 256)

/** The two screen label tables use this order as their array indexes. */
typedef enum playback_state {
    PLAYBACK_IDLE,      /**< No active playback. A queue selection may still exist. */
    PLAYBACK_LOADING,   /**< Worker requested, no successful output yet. */
    PLAYBACK_PLAYING,   /**< At least one block has reached the output API. */
    PLAYBACK_PAUSED,    /**< The worker sleeps at its next block boundary. */
    PLAYBACK_FINISHED,  /**< Natural end after output. The queue may advance. */
    PLAYBACK_ERROR      /**< Setup, reading, decoding or output failed. */
} PlaybackState;

/**
 * @brief Submit the latest selection and cancel any earlier request.
 * @param path Terminated device path or path relative to the UI working directory.
 *
 * The UI copies the path before returning. Only the newest replacement
 * survives while output drains. Invalid paths or launch failures report
 * PLAYBACK_ERROR. No UI playback command waits for a worker to finish.
 */
void mp3_play(const char *path);

/**
 * @brief Pause or resume the current stream. Ignore other states.
 *
 * Already submitted audio can drain. Stop also wakes a paused worker.
 */
void mp3_toggle_pause(void);

/** @brief Cancel active and pending playback. Retain the queue for replay. */
void mp3_stop(void);

/**
 * @brief Apply worker events on the UI after input and before auto-advance.
 *
 * Call once each frame, including on Home and after Stop, so finished
 * workers are collected and pending requests can start.
 */
void mp3_update(void);

/**
 * @brief Cancel playback and allow up to 500 ms for cleanup at process exit.
 *
 * Only call after the UI loop ends. On timeout a worker may still be
 * inside firmware. Proceed to process exit without restarting playback.
 */
void mp3_shutdown(void);

/**
 * @brief Read the UI's playback state without querying the worker.
 * @return Latest state after UI commands and the last mp3_update().
 */
PlaybackState mp3_state(void);

/**
 * @brief Read elapsed audio time, rounded down.
 * @return Whole seconds of stereo frames submitted at the decoded sample rate.
 *         This can lead the sound at the speakers by the output queue delay.
 */
unsigned int mp3_seconds(void);

/**
 * @brief Borrow the filename portion of the player's saved path.
 * @return A pointer into static storage. Empty initially and retained on Stop.
 *         The next play request may overwrite it, even if the request fails.
 */
const char *mp3_name(void);
