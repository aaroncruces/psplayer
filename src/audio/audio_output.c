/**
 * @file
 * @brief Own the PSP sample rate conversion channel on the audio worker.
 *
 * The decoder owns the PCM storage. Submit its address directly and drain
 * the channel before allowing the player to release that storage.
 */
#include "audio_output.h"

#include <pspaudio.h>
#include <pspkernel.h>

/**
 * @brief Drain the final queued samples and release the output channel.
 * @param[in,out] output Current worker's channel and block size.
 * @return 0 on release or no reservation, -1 after the retry budget expires.
 */
int audio_output_close(AudioOutput *output) {
    /* An empty stream or a failed reservation has nothing to release.
     * Consume this reservation once, even if every release attempt fails. */
    if (!output->reserved) return 0;
    output->reserved = 0;
    /* Give queued samples 35 ms to drain, then try at most 43 releases. A
     * nonnegative SDK result ends the loop immediately. */
    sceKernelDelayThread(35000);
    for (int retry = 0; retry < 43; ++retry) {
        if (sceAudioSRCChRelease() >= 0) return 0;
        /* Wait 5 ms between attempts so a busy channel can make progress. */
        sceKernelDelayThread(5000);
    }
    /* The caller must treat an unreleased channel as a playback failure. */
    return -1;
}

/**
 * @brief Submit a borrowed block to the PSP at full channel gain.
 * @param[in,out] output Channel state retained between blocks of one track.
 * @param samples Interleaved left and right PCM from the decoder.
 * @param frames Number of stereo frames in this block.
 * @return 0 on successful submission, -1 on channel or output failure.
 */
int audio_output_write(AudioOutput *output, int16_t *samples, int frames) {
    /* The PSP fixes the submission size at reservation time. A changed
     * block length needs a fresh channel. The usual path reuses it. */
    if (frames != output->reserved) {
        /* Close is harmless on the first block. A failed release must
         * prevent another reservation on the same hardware channel. */
        if (audio_output_close(output) < 0) return -1;
        if (sceAudioSRCChReserve(frames, output->rate, 2) < 0) return -1;
        output->reserved = frames;
    }
    /* Blocking output paces the worker. The channel stays at 100% gain
     * (0x8000) and the listener controls volume with the PSP buttons. */
    if (sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, samples) < 0) return -1;
    return 0;
}
