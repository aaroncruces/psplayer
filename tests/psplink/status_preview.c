/**
 * @file
 * @brief Simulate PSP controls only in the PPSSPP indicator preview.
 *
 * The linker redirects the status query in this build. Playback and its
 * 100% channel gain stay real. The fixture never sets any system options.
 */
#include "audio/mp3_player.h"
#include "lib/psp_status.h"

/**
 * @brief Supply distinct, repeatable readings for the demo screenshots.
 * @param buttons Actual pad bits, ignored so the preview is reproducible.
 * @return A simulated snapshot for the current playback state.
 */
PspStatus __wrap_psp_status_read(unsigned int buttons) {
    /* Select each example by the state observed by the UI thread. */
    (void)buttons;
    PlaybackState state = mp3_state();
    /* The piano frame uses a partial bar with the headphones plugged in. */
    if (state == PLAYBACK_PLAYING) return (PspStatus){1, 0, 18};
    /* The last frame exercises the maximum width and a held switch. */
    if (state == PLAYBACK_FINISHED) return (PspStatus){0, 1, PSP_VOLUME_STEPS};
    /* Ready and intermediate states show a muted speaker output. */
    return (PspStatus){0, 0, PSP_VOLUME_MUTED};
}
