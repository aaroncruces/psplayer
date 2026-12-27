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

/** Zero describes a cleared folder row. AUDIO_AAC reads an M4A table.
 * AUDIO_ADTS reads inline headers. Both call the same AAC decoder. */
typedef enum audio_format { AUDIO_UNKNOWN, AUDIO_MP3, AUDIO_FLAC, AUDIO_WAV, AUDIO_WMA, AUDIO_AAC, AUDIO_ADTS } AudioFormat;

/** Numbers read from the file. A stereo frame is one left and one right sample. */
typedef struct audio_header {
    unsigned int rate;           /**< Frames per second, zero when unavailable. */
    unsigned long long frames;   /**< Total frames for WAV, M4A, WMA or FLAC, zero if unknown. */
} AudioHeader;

/** The PSP reads up to 0x600 bytes of raw AAC from an aligned packet.
 * A length from the file must fit before any bytes are copied. */
enum { AAC_PACKET_BYTES = 1536 };

/**
 * @brief Get the next raw AAC packet from an open .aac file.
 *
 * First call audio_probe with AUDIO_ADTS. A successful probe positions
 * the file just before the first audio header, past any ID3 credits.
 * Pass that same rate on every read. A different speed halfway through a
 * song would make the speaker play the remaining notes at the wrong pitch.
 *
 * @param file Borrowed stream at the next seven-byte header.
 * @param rate Expected stereo pairs per second.
 * @param packet Writable AAC_PACKET_BYTES row, or NULL to skip one packet.
 * @return Positive payload size, zero between frames at end, -1 on damage.
 */
int adts_packet(FILE *file, unsigned int rate, unsigned char *packet);

/** Credits in a WMA or M4A file. All three rows keep at most 95 printable
 * characters and a final zero, matching the player's TrackInfo fields. */
typedef struct audio_tags {
    char title[96], artist[96], album[96];
} AudioTags;

/**
 * @brief Check a WMA Standard v2 recording and optionally read its credits.
 *
 * Browse needs only the speed. Pass NULL there so a folder scan can
 * skip all the strings. Now Playing supplies a private AudioTags record.
 * A file with no author leaves the artist empty for the usual fallback.
 *
 * @param file Borrowed file at byte zero. Close or rewind after the call.
 * @param tags Optional destination for text, usable only on success.
 * @return Stereo rate and approximate duration in pairs, or zeroes on failure.
 */
AudioHeader audio_wma(FILE *file, AudioTags *tags);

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
 * reading ID3 tags. A valid ADTS probe leaves the next header ready
 * to read. For a supported WAV a successful call leaves the file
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
