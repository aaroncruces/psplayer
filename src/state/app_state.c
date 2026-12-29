/**
 * @file app_state.c
 * @brief Set aside one place in memory for what the player is showing.
 *
 * The word extern in app_state.h tells the other files where to look. This
 * file creates the actual variable. Include the header from ten screens and
 * all ten still see this one copy.
 *
 * For example, when the queue changes position from 2 to 3, Now Playing can
 * read 3 straight from app_state.queue.position. Main updates the display
 * values after checking what the background threads have finished.
 * Main advances the idle timer here while a song plays. Pause leaves
 * the current list open for as long as you like. A return to the
 * player changes only the visible tab and the shade over it. The album,
 * playback clock and Browse cursor continue to belong to their owners.
 */
#include "app_state.h"
#include "settings.h"

/* Start on Now Playing with the default delay until settings load. C sets
 * the omitted fields to zero, so an absent bookmark leaves the queue
 * empty and the first picture says "No song selected". */
AppState app_state = {
    .active_screen = AUDIO_PLAYER,
    .startup = START_BEGINNING, /* Row one in C is the second visible choice. */
    .power_ms = DEFAULT_POWER_MS, /* Already valid if a power event arrives early. */
    .hold_volume = 1, /* Keep system sound controls available in a pocket. */
    .return_seconds = DEFAULT_RETURN_SECONDS
};

/**
 * @brief Darken the current tab and reveal Now Playing under the same shade.
 *
 * Use elapsed time so a slow frame never holds up input or pauses music.
 * The PSP clock counts a million microseconds per second. With the default delay, at 5.075 seconds
 * the black layer covers half the screen color. At 5.150 seconds it hides
 * the tab switch. By 5.300 seconds the player is fully visible.
 *
 * @verbatim
 *     elapsed ms      0          5000      5150      5300
 *     black opacity   0 ────────── 0 ────→ 255 ────→ 0
 *     screen          Browse or Playlist   | Now Playing
 * @endverbatim
 *
 * @param busy A key, lock or unfinished interaction needs the current tab.
 * @param now Low 32 bits of time in microseconds, supplied by main.
 * @return 1 if the next picture differs, including a final clear frame.
 */
int app_state_idle(int busy, unsigned int now) {
    /* One half takes about nine refreshes at 60 Hz. Neither the wait
     * nor the animation needs another thread or a second screen image. */
    enum { HALF_US = 150000 };
    /* Convert the whole seconds once per check. Even the longest
     * choice (60,000,000 microseconds) fits a 32-bit clock difference. */
    unsigned int wait_us = app_state.return_seconds * 1000000u;
    ActiveScreen before = app_state.active_screen;
    unsigned int previous = app_state.fade_alpha;
    /* Only these two destinations start a return. Once we switch,
     * finish revealing the player. Settings never starts a countdown. */
    int timed = before == FILE_BROWSER || before == PLAYLIST;
    int revealing = before == AUDIO_PLAYER && previous != 0;
    /* Only a playing song can bring the listener back. While paused,
     * opening, stopped, finished or in error, move the start time forward
     * on every poll. A minute spent paused therefore contributes nothing
     * to a five-second delay after Resume. A key or Off also clears any
     * partial shade before the current tab handles the button. */
    if (app_state.playback != PLAYBACK_PLAYING || !wait_us || busy || (!timed && !revealing)) {
        app_state.idle_since = now;
        app_state.fade_alpha = 0;
        return previous != 0;
    }
    /* Unsigned subtraction still measures the delay if the low
     * clock counter crosses zero. */
    unsigned int elapsed = now - app_state.idle_since;
    /* No extra picture is due while the listener reads the list. */
    if (elapsed < wait_us) return 0;

    /* Work in microseconds since the fade began. Clamp a late frame
     * before subtracting so the remaining duration cannot go negative. */
    unsigned int progress = elapsed - wait_us;
    /* At the midpoint the old screen is completely covered. */
    if (progress >= HALF_US) {
        /* Even a late turn that skips the whole fade must change tabs. */
        app_state.active_screen = AUDIO_PLAYER;
        progress = progress >= 2 * HALF_US ? 0 : 2 * HALF_US - progress;
    }
    /* 75,000 of 150,000 microseconds gives opacity 127. The largest
     * product is 38,250,000, which fits in a 32-bit unsigned integer. */
    app_state.fade_alpha = progress * 255u / HALF_US;
    /* Two frames equally far from the midpoint can share an opacity
     * but show different content. Compare both pieces of the picture. */
    return before != app_state.active_screen || previous != app_state.fade_alpha;
}
