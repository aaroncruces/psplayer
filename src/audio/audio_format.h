/**
 * @file audio_format.h
 * @brief Give each song its own format and speed badges.
 *
 * Browse can recognize Walk.flac by name before the file opens. Read its
 * header with audio_probe() to learn whether one second takes 44,100 or
 * 48,000 pairs of samples. Each caller owns its file and its small result,
 * so looking at another album cannot change the playing song's position.
 */
#pragma once

#include <stdio.h>

/** Zero also describes a newly cleared folder row with no song. */
typedef enum audio_format { AUDIO_UNKNOWN, AUDIO_MP3, AUDIO_FLAC, AUDIO_WAV } AudioFormat;

/** Numbers read from the file. A stereo frame is one left and one right sample. */
typedef struct audio_header {
    unsigned int rate;           /**< Frames per second, zero when unavailable. */
    unsigned long long frames;   /**< Total frames for WAV or FLAC, zero if unknown. */
} AudioHeader;

/**
 * @brief Choose a reader by the last extension of a filename.
 *
 * Pass a full path or one row name. Live.01.WAV and live.wav choose the
 * same reader. A match only identifies a candidate, so still check the data.
 *
 * @param path Borrowed, terminated filename.
 * @return Format to try, or AUDIO_UNKNOWN for another extension.
 */
AudioFormat audio_format(const char *path);

/**
 * @brief Inspect a newly opened song without decoding the sound.
 *
 * Start at byte zero. Close the file after reading, or rewind before
 * reading MP3 tags. For a supported WAV a successful call leaves the file
 * at the first sample so playback can start immediately.
 *
 * @param file Borrowed binary stream, private to this caller.
 * @param format Reader chosen from the filename.
 * @return Rate and available frame count. Zero rate means no usable header.
 */
AudioHeader audio_probe(FILE *file, AudioFormat format);

/**
 * @brief Turn four low-byte-first bytes into a size or sample rate.
 *
 * WAV sections and FLAC comments both store lengths this way. Read
 * four bytes first, even when the size you expect would fit in one.
 *
 * @param p Four readable bytes borrowed from a header.
 * @return Unsigned number represented by the bytes.
 */
unsigned int audio_little_word(const unsigned char *p);
