/**
 * @file audio_output.c
 * @brief Send the decoded sound to the PSP at the speed the song was
 *        recorded.
 *
 * The decoder might finish 1,152 pairs of samples in much less time than it
 * takes to hear them. The PSP audio channel keeps some sound ready to play.
 * When it is full, the next write waits for space. Only the audio thread
 * waits, so you can keep browsing.
 *
 * Follow audio_output_write() for the normal path. It asks for a channel on
 * the first block and reuses it for later blocks of the same length.
 * audio_output_close() gives that channel back after the last bit of sound
 * has had time to play.
 */
#include "audio_output.h"

#include <pspaudio.h>
#include <pspkernel.h>

/**
 * @brief Let the last bit of sound play and give back the PSP channel.
 *
 * A successful write means the PSP accepted the sound. The listener may
 * still be hearing it. Give it a short head start, then check whether the
 * channel is free. If the PSP is busy, sleep between attempts so we do not
 * spend that time repeatedly asking the same question.
 *
 * @param[in,out] output Current worker's channel and block size.
 * @return 0 when released or unused, -1 if the PSP still has not let go.
 */
int audio_output_close(AudioOutput *output) {
    /* An empty stream or a failed reservation has nothing to release.
     * Consume this reservation once, even if every release attempt fails. */
    if (!output->reserved) return 0;
    output->reserved = 0;
    /* At 44,100 frames per second, a typical block of 1,152 frames lasts
     * about 26 milliseconds. Allow 35 milliseconds before asking to
     * release it. The PSP delay call uses microseconds, so we write
     * 35000. */
    sceKernelDelayThread(35000);
    /* Start at attempt zero. Indices 0 through 42 give 43 attempts in
     * all. Even if each one needs a 5 ms delay, we spend about 35 + 43
     * times 5 = 250 ms waiting. The first success returns immediately. */
    for (int retry = 0; retry < 43; ++retry) {
        /* Success ends the wait immediately. Only a negative SDK result
         * reaches the delay below. */
        if (sceAudioSRCChRelease() >= 0) return 0;
        /* Wait 5 ms between attempts so a busy channel can make progress. */
        sceKernelDelayThread(5000);
    }
    /* The caller must treat an unreleased channel as a playback failure. */
    return -1;
}

/**
 * @brief Give the PSP the next block of left and right samples.
 *
 * The PSP asks us to choose a block length when we request a channel. If we
 * chose 1,152 frames but the last block has only 576, sending it under the
 * old agreement could make the PSP read past the music. We release the old
 * channel and request the right length first.
 *
 * @param[in,out] output Channel state retained between blocks of one track.
 * @param samples Left and right sample values in alternating order.
 * @param frames Number of stereo frames in this block.
 * @return 0 on successful submission, -1 on channel or output failure.
 */
int audio_output_write(AudioOutput *output, int16_t *samples, int frames) {
    /* The PSP expects the number of frames we originally requested. A changed
     * block length needs a fresh channel. The usual path reuses it. */
    if (frames != output->reserved) {
        /* Close is harmless on the first block. A failed release must
         * prevent another reservation on the same hardware channel. */
        if (audio_output_close(output) < 0) return -1;
        /* The 2 requests stereo. A failed request leaves reserved at
         * zero. Only save the block length after the PSP has agreed to
         * accept it. */
        if (sceAudioSRCChReserve(frames, output->rate, 2) < 0) return -1;
        output->reserved = frames;
    }
    /* The call waits for room when earlier sound is still playing.
     * PSP_AUDIO_VOLUME_MAX passes the samples at full strength. The volume buttons
     * still control how loud that sounds to the listener. */
    if (sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, samples) < 0) return -1;
    /* The block was accepted. The caller can now add its frames to the
     * elapsed time. */
    return 0;
}
