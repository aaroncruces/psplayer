/**
 * @file song_badges.h
 * @brief Show how the player will read a song and where battery use may rise.
 *
 * Both screens pass the numbers collected by the file worker. Draw a
 * FLAC row with selected set while the highlight is over it. The renderer
 * already owns both sets of images, so moving the cursor needs no files.
 * When AC-3 or ALAC uses FFmpeg, leave space for its symbol next to the chip.
 * An unsupported AC-3 header leaves the entire strip blank.
 * For ATRAC3 pass the verified layout.format to show LP4, 105 or LP2.
 * The filename alone cannot distinguish these three recordings.
 */
#pragma once

#include "audio/audio_format.h"

/** The 12-pixel FFmpeg picture and two clear columns before the next badge. */
enum { FFMPEG_BADGE_SPACE = 14 };

/**
 * @brief Decide whether to leave space for a software decoder warning.
 *
 * A mono FLAC needs room for both the chip and MONO. Ask before
 * shortening a Browse title or placing the first Now Playing badge.
 *
 * @param format Codec chosen for the song, or an unverified file type.
 * @return One for a software decoder, zero for all other cases.
 */
int song_uses_cpu(AudioFormat format);

/**
 * @brief Draw the channel, rate, format and software decoder badges.
 *
 * Allow 22 pixels before x for mono and 14 for FFmpeg. Both tabs
 * use the same drawings. An Ogg or WebM row waits for the header
 * to distinguish Opus and Vorbis. The CPU warning describes the decoder chosen
 * for the song even before it starts, never an instantaneous load reading.
 *
 * @param format Recognized audio type or AUDIO_UNKNOWN while loading.
 *        AUDIO_UNSUPPORTED uses up to 91 pixels ending at x + 58.
 * @param rate Source Hz from audio_badge_rate(). Zero leaves the rate blank.
 * @param mono One for single-channel playback, zero for stereo or unknown.
 * @param selected Nonzero for the highlighted Browse row.
 * @param x Usual chip column. The chip moves left for MONO and FFmpeg.
 * @param y Vertical center in LCD pixels.
 */
void song_badges(AudioFormat format, unsigned int rate, int mono, int selected, int x, int y);
