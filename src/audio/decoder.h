/**
 * @file decoder.h
 * @brief Open one MP3, AAC, FLAC, WMA or WAV and read its sound a little at a time.
 *
 * Use these calls from the audio thread. First get the song's speed from
 * decoder_open(). A result of 44100 means 44,100 pairs of left and right
 * samples make one second of sound. Each decoder_read() returns a count of
 * those pairs and gives you their location in memory.
 *
 * Play the samples before asking for more. The decoder can write over the
 * same memory on its next call. Once output has finished with the last
 * samples, call decoder_close(), including when the listener stops early.
 * On sleep the audio worker may first close only the MP3 file with
 * decoder_prepare_sleep(). It still owes a final close after wake.
 */
#pragma once

#include <stdint.h>

/** A native MP3 call failed during setup or reported an end while bytes
 * were still missing. The audio worker may retry the same track once
 * after cleanup. A negative number can never be a playable pair count. */
enum { DECODER_RETRY = -2 };

/** Called on the audio thread before each batch of headers. Return zero
 * on Stop so a long scan can give the stream back to a pending request. */
typedef int (*DecoderRunning)(void);

/**
 * @brief Prepare one song for the audio thread and find its playback speed.
 *
 * Pass a full PSP filename. Keep a positive result to configure audio output
 * and time the song. A failed setup gives its resources back. Asking to open
 * a second song while one is in use fails without disturbing the first.
 *
 * MP3 restarts need a few silent packets before the first audible one.
 * WAV and FLAC seek to a sample pair. WMA seeks in milliseconds and AAC by packet.
 *
 * @param[in,out] second Whole seconds below 86,400, reset to zero on fallback.
 * @param running Audio worker permission check, false when stopped.
 * @param path Full path to the song. Needed only until this call returns.
 * @return Stereo pairs per second, DECODER_RETRY for a native startup error,
 *         or -1 on other failures. Both errors leave the failed open closed.
 */
int decoder_open(const char *path, unsigned int *second, DecoderRunning running);

/**
 * @brief Get the next piece of sound and tell the caller where it is.
 *
 * If your variable is int16_t *block, call decoder_read(&block). A positive
 * count lets you read that many pairs at block. Use them before the next
 * read or close. Never free the pointer. Zero and all negative results leave block empty.
 *
 * @verbatim
 *   block[0]  block[1]  block[2]  block[3]  ...
 *     left      right     left      right
 *   └── frame 0 ─────┘  └── frame 1 ─────┘
 *        4 bytes             4 bytes
 * @endverbatim
 *
 * A result of 1,152 means 2,304 samples or 4,608 bytes. Pass 1,152
 * to audio_output_write(), which also counts stereo frames.
 *
 * @param[out] samples Address of a pointer that will receive the start of
 *        the sound, or NULL if there is no sound.
 * @return Positive pair count, 0 at the end, DECODER_RETRY on a premature
 *         MP3 end, or -1 for another failure.
 */
int decoder_read(int16_t **samples);

/**
 * @brief Close an active MP3 file while keeping its decoder until wake.
 *
 * Call from the audio worker after releasing the speaker channel. If
 * this returns one, stop reading, wait for wake or exit, then call
 * decoder_close() before opening the next track. Other formats return
 * zero and need their ordinary close immediately.
 *
 * @return One for a parked MP3, zero for any other stream or failed close.
 */
int decoder_prepare_sleep(void);

/**
 * @brief Release the parts of the decoder that we managed to set up.
 *
 * Finish playing the last block before closing. Any sample address you saved
 * from decoder_read() stops being yours to use. Calling close again is
 * harmless because the first call resets stage to CLOSED.
 */
void decoder_close(void);
