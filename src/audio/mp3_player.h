/**
 * @file
 * @brief Control one native PSP MP3 decoder from the UI thread.
 *
 * The audio worker owns the file, codec handle and output channel. The UI
 * owns requests and reads status. See specs/playback-review.md for the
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
    PLAYBACK_PAUSED,    /**< UI view of a playing worker with pause requested. */
    PLAYBACK_FINISHED,  /**< Natural end after output. The queue may advance. */
    PLAYBACK_ERROR      /**< Setup, reading, decoding or output failed. */
} PlaybackState;

/**
 * @brief Stop the previous worker and request a new stream from the beginning.
 * @param path Terminated device path or path relative to the UI working directory.
 *
 * Copies the resolved path before starting the worker. The caller retains
 * its input and can reuse it on return. A NULL or oversized path, failed
 * resolution or worker startup leaves PLAYBACK_ERROR. Poll mp3_state() for
 * later failures. Replacing a track can block while the old channel drains.
 */
void mp3_play(const char *path);

/**
 * @brief Toggle pause for a playing stream, preserving decoder position.
 *
 * Ignored during loading, after completion and when idle or in error.
 * The worker observes the flag between blocks. Queued audio can still drain.
 */
void mp3_toggle_pause(void);

/**
 * @brief Request shutdown, wait for the worker and return to idle.
 *
 * Safe with no worker. Resets elapsed time and pause, leaving the queue
 * available for replay. Call before disposing of application state.
 */
void mp3_stop(void);

/**
 * @brief Read the worker state with the UI pause request applied.
 * @return Current playback state. A later read may observe a new block.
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
