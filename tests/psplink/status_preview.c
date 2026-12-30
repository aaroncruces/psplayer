/**
 * @file status_preview.c
 * @brief Give the emulator predictable examples of the PSP's volume and
 *        switch readings.
 *
 * This special test build connects calls to psp_status_read() to the
 * function below. Instead of asking a real headphone jack or volume button,
 * it chooses an example from the song's current state. That makes it
 * possible to compare pictures from different runs at the same point in
 * playback.
 *
 * A passing picture shows that we drew the example correctly. To verify a
 * real button or jack we still need the physical PSP.
 */
#include "audio/mp3_player.h"
#include "lib/psp_status.h"

/**
 * @brief Choose the example indicators for the current playback screen.
 *
 * The three numbers in each PspStatus are the headphone reading, HOLD and
 * volume, in that order. A playing song gives us a partly filled bar. Pause to
 * see the full bar and HOLD while the song is still visible. Finishing
 * clears the queue and hides the meter. Ready checks the Muted label.
 *
 * @param hold Actual switch position, ignored for a repeatable preview.
 * @return Example readings chosen to match the current song status.
 */
PspStatus __wrap_psp_status_read(int hold) {
    /* Select each example by the state observed by the main thread. */
    (void)hold;
    PlaybackState state = mp3_state();
    /* The piano frame uses a partial bar with the headphones plugged in. */
    if (state == PLAYBACK_PLAYING) return (PspStatus){1, 0, 18};
    /* Pause leaves the meter visible long enough to check the full bar and padlock. */
    if (state == PLAYBACK_PAUSED) return (PspStatus){0, 1, PSP_VOLUME_STEPS};
    /* Ready and intermediate states show a muted speaker output. */
    return (PspStatus){0, 0, PSP_VOLUME_MUTED};
}
