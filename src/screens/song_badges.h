/**
 * @file song_badges.h
 * @brief Show how the player will read a song and where battery use may rise.
 *
 * Both screens pass the numbers collected by the file worker. Draw a
 * FLAC row with selected set while the highlight is over it. The renderer
 * already owns both sets of images, so moving the cursor needs no files.
 */
#pragma once

#include "audio/audio_format.h"

/**
 * @brief Draw rate, format and a chip warning for software decoding.
 *
 * Leave 56 pixels from x to the right edge of the group. An unknown speed
 * leaves its place blank. The CPU warning describes the decoder chosen
 * for the song even before it starts, never an instantaneous load reading.
 *
 * @param format Recognized audio type, or AUDIO_UNKNOWN while loading.
 * @param rate Sample pairs per second, zero when unavailable.
 * @param selected Nonzero for the highlighted Browse row.
 * @param x Left edge of the group in LCD pixels.
 * @param y Vertical center in LCD pixels.
 */
void song_badges(AudioFormat format, unsigned int rate, int selected, int x, int y);
