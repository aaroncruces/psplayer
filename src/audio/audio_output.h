/**
 * @file
 * @brief Feed decoded stereo samples to the PSP audio output channel.
 *
 * One audio worker owns this small record for one track. Initialize the
 * rate from decoder_open and start with zero reserved frames.
 */
#pragma once

#include <stdint.h>

/** No sample data is stored here. The decoder lends each PCM block. */
typedef struct audio_output {
    int rate;       /**< Fixed stereo frames per second for this track. */
    int reserved;   /**< Frames per submission, or zero without a channel. */
} AudioOutput;

/**
 * @brief Reserve or resize the channel and submit one full-gain stereo block.
 * @param[in,out] output Worker-owned channel record for this track.
 * @param samples Borrowed interleaved PCM, kept valid by the decoder.
 * @param frames Number of left/right sample pairs, greater than zero.
 * @return 0 on acceptance, -1 on failure. Close the output on either exit path.
 */
int audio_output_write(AudioOutput *output, int16_t *samples, int frames);

/**
 * @brief Drain and release the current channel before closing the decoder.
 * @param[in,out] output Worker-owned record, possibly without a reservation.
 * @return 0 if released or unused, -1 if the bounded release attempts failed.
 */
int audio_output_close(AudioOutput *output);
