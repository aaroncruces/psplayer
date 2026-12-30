/**
 * @file m4a.h
 * @brief Read AAC or Apple Lossless labels or find the next packet in M4A or MP4.
 *
 * Browse asks m4a_header for the speed with both optional outputs NULL.
 * Now Playing also supplies a place for the credits. Only the audio worker
 * needs the packet positions. It opens the same song twice so that reading
 * the next size never moves the audio cursor. The caller owns both files
 * and closes them on Stop, failure or the end of the song.
 */
#pragma once

#include "audio_format.h"

/** Offsets count bytes from the start of the file. After positioning,
 * packets and bytes count down together with each successful read. */
typedef struct m4a_stream {
    unsigned int sizes;   /**< First entry in the packet length table. */
    unsigned int start;   /**< Byte position of the next packet. */
    unsigned int packets; /**< Number of entries still available. */
    unsigned int bytes;   /**< Bytes left before the media box ends. */
    unsigned int chunks;  /**< Remaining runs of packets, including this one. */
    unsigned int offsets; /**< Position of the next chunk offset in stco. */
    unsigned int until;   /**< Bytes before that next boundary or end. */
} M4aStream;

/**
 * @brief Check a single AAC or ALAC stream at 44.1 or 48 kHz.
 *
 * Pass either a .m4a or .mp4 opened in binary mode. The reader
 * requires exactly one sound track. It may contain Apple Lossless,
 * so the track name alone cannot choose the decoder. Only a verified
 * AAC-LC, Main or explicit HE-AAC description provides packet positions.
 * For ALAC, pass NULL for stream and send the path to FFmpeg.
 * The mono flag describes audible output. One-channel LC and mono
 * HE v1 set it. HE v2 uses one coded channel to restore two outputs.
 * Use the returned codec to choose 1,024 pairs for LC or Main and 2,048 for HE.
 * At 48 kHz a ten-second bookmark skips 468 LC packets or 234 HE packets.
 *
 * @param file Borrowed seekable input. Its position changes.
 * @param tags Optional text fields for the selected song.
 *        Initialize tags->credits to NULL or lend a cleared SongCredits for this call.
 * @param stream Optional packet layout for the audio worker.
 * @return Full rate, pair count and codec, or zeroes for unsupported input.
 */
AudioHeader m4a_header(FILE *file, AudioTags *tags, M4aStream *stream);

/**
 * @brief Position two independent cursors for the first or a saved packet.
 *
 * Use the original layout once. Skipping one packet consumes its length
 * from the table and jumps over that many compressed bytes without decoding.
 *
 * @param index Borrowed file that will supply four-byte packet lengths.
 * @param data Separate open file that will supply the audio itself.
 * @param stream Fresh layout from m4a_header, advanced on success.
 * @param skip Number of whole packets before the requested position.
 * @return One on success, zero for a bad position or file error.
 */
int m4a_position(FILE *index, FILE *data, M4aStream *stream, unsigned int skip);

/**
 * @brief Supply one complete compressed packet to the hardware decoder.
 *
 * Each length belongs to exactly one packet. On a short read discard
 * both cursors so no partial sound can escape to the speaker.
 *
 * @param index Borrowed length cursor from m4a_position.
 * @param data Borrowed audio cursor from m4a_position.
 * @param stream Counters owned by the worker for this song.
 * @param packet Writable decoder input with room for AAC_PACKET_BYTES.
 * @return Packet bytes, zero at the declared end, or -1 for damage.
 */
int m4a_packet(FILE *index, FILE *data, M4aStream *stream, unsigned char *packet);
