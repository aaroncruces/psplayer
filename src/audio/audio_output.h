/**
 * @file audio_output.h
 * @brief Describe how much sound the PSP should accept at a time.
 *
 * Create one AudioOutput for the current song. Set rate to the number
 * returned by decoder_open() and reserved to zero. As an example, a song can
 * run at 44,100 frames per second and arrive in blocks of 1,152 frames. The
 * first number describes speed. The second describes the amount sent in one
 * call.
 *
 * The actual left and right samples stay in decoder memory. Pass their
 * address to audio_output_write() and finish with audio_output_close()
 * before closing the decoder.
 */
#pragma once

#include <stdint.h>

/** No sample data is stored here. The decoder lends each PCM block. */
typedef struct audio_output {
    int rate;       /**< Fixed stereo frames per second for this track. */
    int reserved;   /**< Frames per submission, or zero without a channel. */
} AudioOutput;

/**
 * @brief Give the PSP the next block of left and right samples.
 *
 * Pass a count of stereo pairs. For 1,152 samples on the left and 1,152 on
 * the right, pass 1,152. Keep the sample memory available to the PSP. This
 * call can wait for earlier sound to play, so run it on the audio thread.
 *
 * @param[in,out] output The audio thread's saved channel details for the
 *        current song.
 * @param samples Sound values in left, right, left, right order. The decoder
 *        keeps the memory.
 * @param frames Number of left/right sample pairs, greater than zero.
 * @return 0 on acceptance, -1 on failure. Close the output on either exit
 *        path.
 */
int audio_output_write(AudioOutput *output, int16_t *samples, int frames);

/**
 * @brief Let the last bit of sound play and give back the PSP channel.
 *
 * Call after the last block or an early Stop, before releasing the decoder
 * memory. A song that failed before the first block has no channel and
 * returns immediately. A busy channel can keep the audio thread here for
 * about a quarter of a second.
 *
 * @param[in,out] output The channel details for this song. It is safe to pass
 *        an unused channel.
 * @return 0 if released or unused, -1 if the PSP still refused the final
 *        attempt.
 */
int audio_output_close(AudioOutput *output);
