/**
 * @file mp3_player.h
 * @brief Tell the player which song to play and find out what happened.
 *
 * The mp3_ names date back to the first decoder. The same calls now
 * control WAV and FLAC. These calls are for the main thread, the part of the player that reads
 * buttons and draws the screens. The sound runs separately so the buttons
 * stay responsive. Before sleep call mp3_prepare_sleep() and after
 * wake call mp3_shutdown() to release any waiting MP3 worker. Calling mp3_play() starts a request. The file may still
 * be opening when that call returns.
 *
 * For example, after Cross, the screen may read Loading. Continue calling
 * mp3_update() once per trip through the main loop. Once the PSP accepts the
 * first bit of sound, mp3_state() can report Playing. If opening failed it
 * reports Error instead. Use mp3_seconds() for the clock on the same screen.
 */
#pragma once

/** Bytes for the longest stored folder and filename, slash and final zero. */
#define MP3_PATH_SIZE (1024 + 256)

/** The two screen label tables use this order as their array indexes. */
typedef enum playback_state {
    PLAYBACK_IDLE,      /**< Silent. The selected song can still be replayed. */
    PLAYBACK_LOADING,   /**< Opening a song. The PSP has yet to accept sound. */
    PLAYBACK_PLAYING,   /**< The PSP accepted the first block of sound. */
    PLAYBACK_PAUSED,    /**< The sound thread waits before sending more samples. */
    PLAYBACK_FINISHED,  /**< The song reached the end. Main may start the next song. */
    PLAYBACK_ERROR      /**< The player could not open, read or play this file. */
} PlaybackState;

/**
 * @brief Remember the newest song request and arrange to play it.
 *
 * You may pass a temporary filename. This call saves its own copy. If three
 * requests arrive while the old song is closing, only the latest will start.
 * Check mp3_state() on later turns for Playing or Error. A missing or
 * overlong name also cancels the old request.
 *
 * @param second Optional decoder offset in seconds. Queue and wake pass zero.
 * @param path Full PSP path or filename relative to the directory where main
 *        is running.
 */
void mp3_play(const char *path, unsigned int second);

/**
 * @brief Pause a playing song or continue a paused song at the same place.
 *
 * Call once for each new press. Calling this on every reading of a held
 * button would repeatedly pause and resume. A little sound already sent to
 * the speakers can finish after pressing Pause. The other playback states
 * ignore this request.
 */
void mp3_toggle_pause(void);

/**
 * @brief Stop the sound while remembering which track was selected.
 *
 * Use this for a deliberate Stop. The screen can switch to Ready as soon as
 * this returns. The sound thread may need a little longer to finish. The
 * selected song stays available for replay and the queue will not advance.
 */
void mp3_stop(void);

/**
 * @brief Check whether the current song has started or ended.
 *
 * Call this after reading buttons and before deciding to advance to the next
 * song. A Stop received on the last beat must take precedence over a message
 * that the song finished. Keep calling it after Stop so the old sound thread
 * can finish closing.
 */
void mp3_update(void);

/**
 * @brief Ask the worker to finish output and close its file for sleep.
 *
 * Main calls this once before acknowledging sleep. A native MP3 can
 * keep the decoder until wake. Other formats close normally. A slow
 * worker still owns its signals after the half-second wait. Always call
 * mp3_shutdown() on wake or exit, even for a paused song.
 */
void mp3_prepare_sleep(void);

/**
 * @brief Let the song close after system sleep or on application exit.
 *
 * A parked MP3 worker receives Stop and can finish cleanup. This call
 * clears the clock and waits up to half a second. After wake, keep calling
 * mp3_update() so a slow worker can finish before its replacement starts.
 * Use mp3_stop() for an ordinary button press so browsing stays responsive.
 */
void mp3_shutdown(void);

/**
 * @brief Read the playback status that the screens should use.
 *
 * Call mp3_update() first if you need to see the latest messages. For
 * example, a Play request can still be Loading. Use the returned state to
 * decide what Cross means on this screen.
 *
 * @return Latest state after screen commands and the last mp3_update().
 */
PlaybackState mp3_state(void);

/**
 * @brief Get the number of complete seconds to show on the clock.
 *
 * The clock adds sound sent to the PSP to the starting second. It can be slightly ahead
 * of what you hear. Pausing keeps the number still, and starting another
 * song uses its requested starting second during Loading.
 *
 * @return Whole seconds including the requested starting position.
 *         This can lead the sound at the speakers by the output queue delay.
 */
unsigned int mp3_seconds(void);

/**
 * @brief Find the filename at the end of the saved path.
 *
 * Use this for a filename such as First.mp3. The title stored inside the
 * song lives in TrackInfo. The returned text shares the player's path
 * buffer, so copy it if you need it after another Play request.
 *
 * @return A pointer into static storage. Empty initially and retained on Stop.
 *         The next Play request may overwrite it, even if the request fails.
 */
const char *mp3_name(void);
