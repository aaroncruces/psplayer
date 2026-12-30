/**
 * @file m4a.h
 * @brief Read AAC or Apple Lossless labels or find the next packet in M4A or MP4.
 *
 * Browse asks m4a_header for the speed with all optional outputs NULL.
 * Now Playing also supplies a place for the credits. Only the audio worker
 * needs the packet positions. It opens the same song twice so that reading
 * the next size never moves the audio cursor. The caller owns both files
 * and closes them on Stop, failure or the end of the song.
 * The standalone ADTS reader shares one operation with M4A. When the
 * file only labels a low-rate core, both check the opening packet.
 */
#pragma once

#include "audio_format.h"
#include "codec.h"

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
 * AAC-LC, Main, LTP, SSR, independent Scalable, ER Scalable, ER LC, ER LTP, LD, ELD
 * or HE profile, including xHE, supplies packet positions. A bare half-rate core needs
 * confirmation from the first packet before the HE route can open.
 * For ALAC, pass NULL for stream and send the path to FFmpeg.
 * The mono flag describes audible output. One-channel LC and mono
 * HE v1 set it. HE v2 uses one coded channel to restore two outputs.
 * Use 480 pairs for the LD and ELD IDs ending in _480, 512 for ordinary
 * LD and ELD, 2,048 for HE v1 and v2, and 1,024 for xHE and other AAC.
 * At 48 kHz a ten-second bookmark skips 468 LC packets or 234 HE packets.
 *
 * @param file Borrowed seekable input. Its position changes.
 * @param tags Optional text fields for the selected song.
 *        Initialize tags->credits to NULL or lend a cleared SongCredits for this call.
 * @param stream Optional packet layout for the audio worker.
 * @param file_config Optional startup copy for ELD with SBR or xHE. Supply
 *        an empty slot and uses it only on a successful result.
 *        Pass NULL for browsing. No pointer into the file is retained.
 * @return Rate, pair count and codec. A zero rate with AUDIO_UNSUPPORTED flags an incompatible layer or AAC configuration.
 */
AudioHeader m4a_header(FILE *file, AudioTags *tags, M4aStream *stream, AacFileConfig *file_config);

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
 * @param warmup For xHE, receive the number of packets to decode
 *        silently from the start of the containing chunk. For example,
 *        packet 430 in a run starting at 420 needs ten earlier packets.
 *        Pass NULL for independent packets to seek directly to the target.
 * @return One on success, zero for a bad position or file error.
 */
int m4a_position(FILE *index, FILE *data, M4aStream *stream, unsigned int skip,
                 unsigned int *warmup);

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

/**
 * @brief Decide whether a bare LC description hides a high-efficiency song.
 *
 * Both the M4A and ADTS readers can encounter a 22,050 Hz mono core.
 * Give this function the first packet without any container bytes and
 * the prospective full clock of 44,100 Hz. Only a recognized silent
 * opening with treble instructions confirms HE. For HE2 the one stored
 * channel becomes stereo, so clear the output MONO flag. Reposition
 * your own file before playback because this probe reads its prefix.
 *
 * @param file Borrowed worker cursor at the first compressed byte.
 * @param bytes Compressed size of this packet only, in bytes.
 * @param rate Proposed full output clock, 44,100 or 48,000 Hz.
 * @param mono One for a mono core, zero for a stereo core.
 * @return AUDIO_HE1 or AUDIO_HE2, AUDIO_UNKNOWN on an I/O failure, otherwise AUDIO_UNSUPPORTED.
 */
AudioFormat aac_implicit(FILE *file, unsigned int bytes, unsigned int rate, unsigned int mono);
