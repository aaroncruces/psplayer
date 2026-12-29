/**
 * @file matroska.h
 * @brief Play the music in a Matroska or WebM file while ignoring the picture.
 *
 * Browse calls matroska_header(file, NULL, NULL) and passes the result
 * to audio_badge_rate(). The label can be 44.1k even when the clock is 48 kHz.
 * Now Playing passes an AudioTags for the credits. For playback the
 * selected module supplies its own open file and MatroskaStream. Vorbis
 * begins with three setup packets. Opus reads its delay and gain here
 * and starts with music. Both then read one audio packet at a time.
 * Each caller closes its own file. Nothing here owns the speaker buffers
 * or keeps a reference to another thread's song.
 */
#pragma once

#include "audio_format.h"

/** A range of file bytes. next advances to end, the first excluded byte. */
typedef struct mkv_range {
    long next, end;
} MkvRange;

/** Keep one place in the song, independent of its duration.
 * @verbatim
 *   segment > cluster > block > up to 256 packets
 *   next block          [packet 0][packet 1] ... [packet count - 1]
 * @endverbatim
 * Count is stored as one less on disk, so byte 255 means 256.
 * For Vorbis the same array first describes the three startup packets. */
typedef struct matroska_stream {
    MkvRange segment, cluster, block; /**< Unread bytes at each level. */
    unsigned int track;              /**< Number identifying the chosen audio. */
    unsigned int lengths[256];       /**< Compressed bytes in each packet. */
    unsigned int index, count;       /**< Next packet and first excluded index. */
    unsigned int skip;  /**< Opus lead-in, measured in pairs at 48 kHz. */
    int gain;           /**< Signed Opus adjustment in 1/256 dB steps. */
    unsigned int trim;  /**< Silent pairs to discard at this block's end. */
} MatroskaStream;

/** Limit one compressed packet, including setup data, to 64 KiB.
 * A video frame may be larger because we never copy it. */
enum { MKV_PACKET_LIMIT = 65536 };

/**
 * @brief Decide whether to try the Matroska reader on a shared audio extension.
 *
 * Call before reading any bytes. This checks just the first byte and
 * puts it back. Only matroska_header can confirm which codec is inside.
 *
 * @param file Newly opened binary file borrowed from the caller.
 * @return One for a possible Matroska header, zero otherwise.
 */
int matroska_candidate(FILE *file);

/**
 * @brief Find the first supported Opus or Vorbis track before the music starts.
 *
 * On a movie with video track 1 and Vorbis track 2, the returned layout
 * remembers 2. A video-only WebM gives rate zero. Ignore both outputs
 * on failure. The caller can close the file immediately after a probe.
 *
 * @param file Private binary file positioned at byte zero.
 * @param tags Optional destination for the selected track's text.
 *        Initialize tags->credits to NULL or lend a cleared SongCredits for this call.
 * @param stream Optional playback cursor to keep with this open file.
 * @return Playback rate, estimated pairs, codec and Opus source Hz, or zeroes.
 */
AudioHeader matroska_header(FILE *file, AudioTags *tags, MatroskaStream *stream);

/**
 * @brief Read one complete audio packet into the decoder's scratch space.
 *
 * Use the same file and cursor that succeeded in matroska_header.
 * Finish decoding the current packet before asking for the next one.
 * A damaged size stops the song with an error instead of signaling Next.
 *
 * @param file Open recording borrowed from the decoder.
 * @param stream Private playback cursor advanced on each read.
 * @param data Writable MKV_PACKET_LIMIT bytes, reused for every packet.
 * @return Positive byte count, zero at the end or -1 on failure.
 */
int matroska_packet(FILE *file, MatroskaStream *stream, unsigned char *data);
